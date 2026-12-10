#define _GNU_SOURCE
#include "perf_hint.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>

/* The NDK declares these from API 33; the APK runs from 28. */
typedef struct APerformanceHintManager APerformanceHintManager;
typedef struct APerformanceHintSession APerformanceHintSession;

enum { HINT_THREADS = 64 };
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pid_t joined[HINT_THREADS];
static int joined_count;
static atomic_uint generation;

/* The reporting thread's view. */
static unsigned session_generation;
static APerformanceHintSession *session;
static int64_t session_target;
static bool unavailable;
static APerformanceHintManager *manager;
static APerformanceHintSession *(*create_session)(APerformanceHintManager *, const int32_t *, size_t, int64_t);
static int (*update_target)(APerformanceHintSession *, int64_t);
static int (*report_actual)(APerformanceHintSession *, int64_t);
static void (*close_session)(APerformanceHintSession *);
static int (*set_threads)(APerformanceHintSession *, const pid_t *, size_t); /* API 34 */

void ship_hint_join(void)
{
    pthread_mutex_lock(&lock);
    if (joined_count < HINT_THREADS) {
        joined[joined_count++] = gettid();
        atomic_fetch_add(&generation, 1);
    }
    pthread_mutex_unlock(&lock);
}

void ship_hint_leave(void)
{
    const pid_t self = gettid();
    pthread_mutex_lock(&lock);
    for (int i = 0; i < joined_count; i++) {
        if (joined[i] != self) continue;
        joined[i] = joined[--joined_count];
        atomic_fetch_add(&generation, 1);
        break;
    }
    pthread_mutex_unlock(&lock);
}

static bool load(void)
{
    void *android = dlopen("libandroid.so", RTLD_NOW | RTLD_NOLOAD);
    if (!android) android = dlopen("libandroid.so", RTLD_NOW);
    APerformanceHintManager *(*get_manager)(void) = android ? dlsym(android, "APerformanceHint_getManager") : NULL;
    create_session = android ? dlsym(android, "APerformanceHint_createSession") : NULL;
    update_target = android ? dlsym(android, "APerformanceHint_updateTargetWorkDuration") : NULL;
    report_actual = android ? dlsym(android, "APerformanceHint_reportActualWorkDuration") : NULL;
    close_session = android ? dlsym(android, "APerformanceHint_closeSession") : NULL;
    set_threads = android ? dlsym(android, "APerformanceHint_setThreads") : NULL;
    manager = get_manager && create_session && update_target && report_actual && close_session ? get_manager() : NULL;
    return manager != NULL;
}

void ship_hint_report(uint64_t target_ns, uint64_t actual_ns)
{
    if (unavailable || !target_ns || !actual_ns) return;
    if (!manager && !load()) {
        unavailable = true;
        return;
    }
    const unsigned current = atomic_load(&generation);
    if (current != session_generation) {
        pid_t tids[HINT_THREADS];
        pthread_mutex_lock(&lock);
        const int count = joined_count;
        memcpy(tids, joined, (size_t)count * sizeof *tids);
        pthread_mutex_unlock(&lock);
        session_generation = current;
        if (session && (!set_threads || !count || set_threads(session, tids, (size_t)count))) {
            close_session(session);
            session = NULL;
        }
        if (!session && count) {
            session = create_session(manager, tids, (size_t)count, (int64_t)target_ns);
            session_target = (int64_t)target_ns;
        }
    }
    if (!session) return;
    if ((int64_t)target_ns != session_target && !update_target(session, (int64_t)target_ns))
        session_target = (int64_t)target_ns;
    report_actual(session, (int64_t)actual_ns);
}
