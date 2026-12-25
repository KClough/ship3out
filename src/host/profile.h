#ifndef SHIP_HOST_PROFILE_H
#define SHIP_HOST_PROFILE_H

#include "machine.h"
#include "profile_types.h"
#include "../osd.h"

void rate_push(RateRing *r, uint64_t now);
double rate_hz(const RateRing *r, uint64_t now);
void host_profile_init(void);
void phase_begin(void);
void phase_split(int phase);
void phase_report(void);
bool perf_capture_sample(PerfCapture *capture, const Osd *osd, uint64_t now, uint64_t budget, const LinkFrame *f,
                         uint64_t replies, unsigned steps, bool turbo, bool vsync, const RProfile *r);
bool perf_capture_close(PerfCapture *capture);

#endif
