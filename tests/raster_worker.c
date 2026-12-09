#define _GNU_SOURCE
#include "raster_worker.h"
#include "wipe/gpu.h"

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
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

static void rows(const void *job, int y, int end)
{
    (void)job;
    (void)y;
    (void)end;
    pthread_t self = pthread_self();
    pthread_mutex_lock(&lock);
    int i = 0;
    while (i < seen_count && !pthread_equal(seen[i], self)) ++i;
    if (i == seen_count) seen[seen_count++] = self;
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

int main(int argc, char **argv)
{
    assert(argc == 2);
    int expected = !strcmp(argv[1], "auto") ? available_threads() : atoi(argv[1]);
    assert(expected >= 1);
    seen = calloc((size_t)expected, sizeof *seen);
    assert(seen != NULL);
    for (int pass = 0; pass < 3; ++pass) {
        seen_count = 0;
        raster_worker_start();
        if (expected == 1) {
            assert(gpu_parallel_rows == NULL);
            raster_worker_stop();
            continue;
        }
        assert(gpu_parallel_rows != NULL);
        gpu_parallel_rows(rows, NULL, 0, 64);
        assert(seen_count == expected);
        raster_worker_stop();
    }
    printf("raster worker %s: exact thread count; three start/stop cycles\n", argv[1]);
    free(seen);
    return 0;
}
