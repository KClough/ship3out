#ifndef SHIP_ANDROID_PERF_HINT_H
#define SHIP_ANDROID_PERF_HINT_H

#include <stdint.h>

/* Android's performance hint session (API 33+): the threads that must finish
 * each field in time, and how long that work took. Without it the scheduler
 * sees short bursts, keeps clocks low and leaves them on little cores. */
void ship_hint_join(void);  /* the calling thread does field work */
void ship_hint_leave(void); /* ... until now; call before it exits */
void ship_hint_report(uint64_t target_ns, uint64_t actual_ns);

#endif
