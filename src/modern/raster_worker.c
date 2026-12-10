/* All workers finish before M advances beyond the submitted row range. */
#define _GNU_SOURCE
#include "raster_worker.h"
#ifdef __ANDROID__
#include "../android/perf_hint.h"
#endif
#include "wipe/gpu.h"
#include <errno.h>
#include <limits.h>
#include <pthread.h>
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
typedef struct Worker { pthread_t thread; int index; } Worker;
static Worker *workers;
static int helpers, remaining;
static unsigned epoch;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_cond_t finished = PTHREAD_COND_INITIALIZER;
static GpuRows *render;
static const void *data;
static int first, end;
static bool stopping;

static void *work(void *arg)
{
    struct Worker *w = arg;
#ifdef __SWITCH__
    /* libnx starts every thread on the process's default core 0, where the
     * window runs; M has core 1. Helpers take core 2, then share core 0. */
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, (w->index + 1) % 3, 1u << ((w->index + 1) % 3));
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
        int i = w->index, n = helpers + 1, height = end - first;
        int y = first + height * i / n, limit = first + height * (i + 1) / n;
        pthread_mutex_unlock(&lock);
        render(data, y, limit);
        pthread_mutex_lock(&lock);
        if (!--remaining) pthread_cond_signal(&finished);
    }
    pthread_mutex_unlock(&lock);
#ifdef __ANDROID__
    ship_hint_leave();
#endif
    return NULL;
}

static void split(GpuRows *rows, const void *job, int y, int limit)
{
    pthread_mutex_lock(&lock);
    render = rows;
    data = job;
    first = y;
    end = limit;
    remaining = helpers;
    ++epoch;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    rows(job, y, y + (limit - y) / (helpers + 1));
    pthread_mutex_lock(&lock);
    while (remaining) pthread_cond_wait(&finished, &lock);
    pthread_mutex_unlock(&lock);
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
        fprintf(stderr, "[M] SHIP3OUT_RASTER_THREADS must be an integer from 1 to %d\n",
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
            fprintf(stderr, "[M] cannot allocate raster worker handles; rendering serially\n");
        return;
    }
    stopping = false;
    epoch = 0;
    for (helpers = 0; helpers < threads - 1; ++helpers) {
        workers[helpers].index = helpers + 1;
        if (pthread_create(&workers[helpers].thread, NULL, work, &workers[helpers])) break;
    }
    if (!helpers) {
        free(workers);
        workers = NULL;
        if (getenv("SHIP3OUT_RASTER_THREADS"))
            fprintf(stderr, "[M] cannot create raster workers; rendering serially\n");
        return;
    }
    if (helpers + 1 < threads)
        fprintf(stderr, "[M] started %d of %d requested raster threads\n", helpers + 1, threads);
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
    helpers = 0;
    stopping = false;
}
