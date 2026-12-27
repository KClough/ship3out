#define _GNU_SOURCE
#include "raster_worker.h"
#include "wipe/gpu.h"

#include <assert.h>
#include <stdatomic.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#ifdef __linux__
#include <sched.h>
#endif
#endif
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t *seen;
static int seen_count;

static pthread_cond_t joined = PTHREAD_COND_INITIALIZER;
static int expected, *drawn;

/* Rows are claimed as threads arrive, so each thread holds its first rows
 * until every thread has some: a thread that never runs fails the count. */
static void rows(const void *job, int y, int end)
{
    (void)job;
    pthread_t self = pthread_self();
    pthread_mutex_lock(&lock);
    for (int row = y; row < end; ++row) ++drawn[row];
    int i = 0;
    while (i < seen_count && !pthread_equal(seen[i], self)) ++i;
    if (i == seen_count) {
        seen[seen_count++] = self;
        pthread_cond_broadcast(&joined);
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec += 10;
        while (seen_count < expected &&
               pthread_cond_timedwait(&joined, &lock, &deadline) == 0) {}
    }
    pthread_mutex_unlock(&lock);
}

static int available_threads(void)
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
#elif defined(__linux__)
    cpu_set_t allowed;
    if (sched_getaffinity(0, sizeof allowed, &allowed) == 0) {
        int count = CPU_COUNT(&allowed);
        if (count) return count;
    }
#endif
#if !defined(_WIN32)
    long count = sysconf(_SC_NPROCESSORS_ONLN);
#ifdef __EMSCRIPTEN__
    if (count > 2) count = 2;
#endif
    return count > 0 && count <= INT_MAX ? (int)count : 1;
#else
    return 1;
#endif
}

/* The window splits on a pool G starts and stops: it reads the dispatcher
 * once and may call it after the stop, when it must still draw every row. */
enum { CHURN_ROWS = 96, CHURN_CYCLES = 200 };
static atomic_int churn_drawn[CHURN_ROWS], churn_g_drawn[CHURN_ROWS];
static atomic_bool churn_done;

static void churn_rows(const void *job, int y, int end)
{
    atomic_int *drawn = (atomic_int *)job;
    for (int row = y; row < end; ++row) atomic_fetch_add(&drawn[row], 1);
}

static void *churn_window(void *arg)
{
    unsigned *splits = arg;
    while (!atomic_load(&churn_done)) {
        GpuSplit *split = atomic_load(&gpu_parallel_rows);
        if (!split) continue;
        for (int row = 0; row < CHURN_ROWS; ++row) atomic_store(&churn_drawn[row], 0);
        split(churn_rows, churn_drawn, 0, CHURN_ROWS);
        for (int row = 0; row < CHURN_ROWS; ++row) assert(atomic_load(&churn_drawn[row]) == 1);
        ++*splits;
    }
    return NULL;
}

static int churn(void)
{
    pthread_t window;
    unsigned splits = 0;
    assert(pthread_create(&window, NULL, churn_window, &splits) == 0);
    for (int cycle = 0; cycle < CHURN_CYCLES; ++cycle) {
        raster_worker_start();
        assert(gpu_parallel_rows != NULL);
        for (int row = 0; row < CHURN_ROWS; ++row) atomic_store(&churn_g_drawn[row], 0);
        gpu_parallel_rows(churn_rows, churn_g_drawn, 0, CHURN_ROWS);
        for (int row = 0; row < CHURN_ROWS; ++row) assert(atomic_load(&churn_g_drawn[row]) == 1);
        raster_worker_stop();
    }
    atomic_store(&churn_done, true);
    assert(pthread_join(window, NULL) == 0);
    printf("raster worker churn: %d start/stop cycles beside %u window splits\n", CHURN_CYCLES, splits);
    return 0;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    if (!strcmp(argv[1], "churn")) return churn();
    expected = !strcmp(argv[1], "auto") ? available_threads() : atoi(argv[1]);
    assert(expected >= 1);
    /* Each thread must be able to claim a row before the barrier opens. */
    const int height = expected > 64 ? expected : 64;
    drawn = malloc((size_t)height * sizeof *drawn);
    seen = calloc((size_t)expected, sizeof *seen);
    assert(drawn && seen);
    for (int pass = 0; pass < 3; ++pass) {
        seen_count = 0;
        raster_worker_start();
        if (expected == 1) {
            assert(gpu_parallel_rows == NULL);
            raster_worker_stop();
            continue;
        }
        assert(gpu_parallel_rows != NULL);
        memset(drawn, 0, (size_t)height * sizeof *drawn);
        gpu_parallel_rows(rows, NULL, 0, height);
        assert(seen_count == expected);
        for (int row = 0; row < height; ++row) assert(drawn[row] == 1);
        raster_worker_stop();
    }
    printf("raster worker %s: exact thread count; three start/stop cycles\n", argv[1]);
    free(seen);
    free(drawn);
    return 0;
}
