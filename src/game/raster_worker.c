/* All workers finish before the caller advances beyond the submitted row
 * range. */
#define _GNU_SOURCE
#include "raster_worker.h"
#ifdef __ANDROID__
#include "../android/perf_hint.h"
#endif
#include "wipe/gpu.h"
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__SWITCH__)
#include <switch/types.h>
#include <switch/kernel/svc.h>
#else
#include <unistd.h>
#ifdef __linux__
#include <sched.h>
#endif
#endif

enum { MAX_RASTER_THREADS = 256 };
#ifdef __EMSCRIPTEN__
enum { WEB_RASTER_THREADS = 2 };
#endif
/* Rows are claimed in chunks of about an eighth of an even share, so a
 * thread the system delays leaves its rows to the others. */
enum { CHUNKS_PER_THREAD = 8 };
typedef struct Worker { pthread_t thread; int index; } Worker;
static Worker *workers;
static int helpers;
static unsigned epoch;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
/* G and the window can both split rows; a second caller renders alone. */
static pthread_mutex_t calling = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_cond_t finished = PTHREAD_COND_INITIALIZER;
static GpuRows *render;
static const void *data;
static int first, end, chunk;
static bool stopping;
/* The next unclaimed row, counted from `first`, under the epoch it belongs
 * to in the high half: a helper that wakes late claims nothing from a later
 * job. Each row is claimed once and drawn by one thread, in draw order. */
static _Atomic uint64_t next;
/* Rows claimed but not yet drawn, or not yet claimed. */
static atomic_int unfinished;
#ifdef __SWITCH__
static int caller_core = -1;

/* Cores 0 to 2 are the application's. Helpers take the ones the caller is
 * not on, so none waits for the caller to block: G splits from core 1 and the
 * window, for high-rate Classic, from core 0. */
static int helper_core(int index, int caller)
{
    if (caller < 0 || caller > 2) return (index + 1) % 3;
    int core = (index - 1) % 2;
    return core >= caller ? core + 1 : core;
}
#endif

/* Draws chunks of the job of `job_epoch` until none is left to claim. */
static void claim(unsigned job_epoch, GpuRows *rows, const void *job, int y, int height, int step)
{
    uint64_t at = atomic_load_explicit(&next, memory_order_relaxed);
    for (;;) {
        if ((unsigned)(at >> 32) != job_epoch) return;
        int offset = (int)(uint32_t)at;
        if (offset >= height) return;
        int take = height - offset < step ? height - offset : step;
        if (!atomic_compare_exchange_weak_explicit(&next, &at, at + (uint64_t)take,
                                                   memory_order_relaxed, memory_order_relaxed))
            continue;
        rows(job, y + offset, y + offset + take);
        /* Releases the rows to the caller; the last one wakes it. */
        if (atomic_fetch_sub_explicit(&unfinished, take, memory_order_acq_rel) == take) {
            pthread_mutex_lock(&lock);
            pthread_cond_signal(&finished);
            pthread_mutex_unlock(&lock);
        }
        at = atomic_load_explicit(&next, memory_order_relaxed);
    }
}

static void *work(void *arg)
{
#ifdef __SWITCH__
    /* libnx starts every thread on the process's default core 0. Each job
     * moves the helper off its caller's core if it is not already. */
    const int index = ((const Worker *)arg)->index;
    int core = helper_core(index, -1);
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core);
#else
    (void)arg;
#endif
#ifdef __ANDROID__
    ship_hint_join();
#endif
    unsigned seen = 0;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (seen == epoch && !stopping) pthread_cond_wait(&changed, &lock);
        if (stopping) break;
        seen = epoch;
        GpuRows *rows = render;
        const void *job = data;
        int y = first, height = end - first, step = chunk;
#ifdef __SWITCH__
        int want = helper_core(index, caller_core);
#endif
        pthread_mutex_unlock(&lock);
#ifdef __SWITCH__
        if (want != core) {
            core = want;
            svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core);
        }
#endif
        claim(seen, rows, job, y, height, step);
        pthread_mutex_lock(&lock);
    }
    pthread_mutex_unlock(&lock);
#ifdef __ANDROID__
    ship_hint_leave();
#endif
    return NULL;
}

static void split(GpuRows *rows, const void *job, int y, int limit)
{
    const int height = limit - y;
    if (height < 1 || pthread_mutex_trylock(&calling)) {
        rows(job, y, limit);
        return;
    }
    pthread_mutex_lock(&lock);
    int step = height / ((helpers + 1) * CHUNKS_PER_THREAD);
    if (step < 1) step = 1;
    render = rows;
    data = job;
    first = y;
    end = limit;
    chunk = step;
    const unsigned job_epoch = ++epoch;
    atomic_store_explicit(&unfinished, height, memory_order_relaxed);
    atomic_store_explicit(&next, (uint64_t)job_epoch << 32, memory_order_relaxed);
#ifdef __SWITCH__
    caller_core = (int)svcGetCurrentProcessorNumber();
#endif
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    claim(job_epoch, rows, job, y, height, step);
    if (atomic_load_explicit(&unfinished, memory_order_acquire)) {
        pthread_mutex_lock(&lock);
        while (atomic_load_explicit(&unfinished, memory_order_acquire)) pthread_cond_wait(&finished, &lock);
        pthread_mutex_unlock(&lock);
    }
    pthread_mutex_unlock(&calling);
}

static int logical_cpus(void)
{
#ifdef _WIN32
    DWORD_PTR process_mask, system_mask;
    if (GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask)) {
        int count = 0;
        while (process_mask) { process_mask &= process_mask - 1; ++count; }
        if (count) return count;
    }
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return info.dwNumberOfProcessors ? (int)info.dwNumberOfProcessors : 1;
#elif defined(__SWITCH__)
    return 3; /* the fourth core belongs to the system */
#else
#ifdef __linux__
    cpu_set_t allowed;
    if (sched_getaffinity(0, sizeof allowed, &allowed) == 0) {
        int count = CPU_COUNT(&allowed);
        if (count) return count;
    }
#endif
    long count = sysconf(_SC_NPROCESSORS_ONLN);
    return count > 0 && count <= INT_MAX ? (int)count : 1;
#endif
}

static int requested_threads(void)
{
    int threads = logical_cpus();
#ifdef __EMSCRIPTEN__
    if (threads > WEB_RASTER_THREADS) threads = WEB_RASTER_THREADS;
#endif
    const char *value = getenv("SHIP3OUT_RASTER_THREADS");
    if (!value) return threads;

    errno = 0;
    char *end;
    long requested = strtol(value, &end, 10);
    if (errno || end == value || *end || requested < 1 ||
        requested > MAX_RASTER_THREADS) {
        fprintf(stderr, "[G] SHIP3OUT_RASTER_THREADS must be an integer from 1 to %d\n",
                MAX_RASTER_THREADS);
        abort();
    }
#ifdef __EMSCRIPTEN__
    if (requested > WEB_RASTER_THREADS) requested = WEB_RASTER_THREADS;
#endif
    return (int)requested;
}

void raster_worker_start(void)
{
    if (workers) return;
    int threads = requested_threads();
    if (threads < 2) return;
    workers = calloc((size_t)(threads - 1), sizeof *workers);
    if (!workers) {
        if (getenv("SHIP3OUT_RASTER_THREADS"))
            fprintf(stderr, "[G] cannot allocate raster worker handles; rendering serially\n");
        return;
    }
    /* The window may be splitting alone on the stopped pool. */
    pthread_mutex_lock(&lock);
    stopping = false;
    epoch = 0;
    pthread_mutex_unlock(&lock);
    int started = 0;
    for (; started < threads - 1; ++started) {
        workers[started].index = started + 1;
        if (pthread_create(&workers[started].thread, NULL, work, &workers[started])) break;
    }
    pthread_mutex_lock(&lock);
    helpers = started;
    pthread_mutex_unlock(&lock);
    if (!helpers) {
        free(workers);
        workers = NULL;
        if (getenv("SHIP3OUT_RASTER_THREADS"))
            fprintf(stderr, "[G] cannot create raster workers; rendering serially\n");
        return;
    }
    if (helpers + 1 < threads)
        fprintf(stderr, "[G] started %d of %d requested raster threads\n", helpers + 1, threads);
    gpu_parallel_rows = split;
}

void raster_worker_stop(void)
{
    if (!workers) return;
    gpu_parallel_rows = NULL;
    pthread_mutex_lock(&lock);
    stopping = true;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < helpers; ++i) pthread_join(workers[i].thread, NULL);
    free(workers);
    workers = NULL;
    pthread_mutex_lock(&lock);
    helpers = 0;
    stopping = false;
    pthread_mutex_unlock(&lock);
}
