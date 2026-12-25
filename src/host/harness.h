#ifndef SHIP_HOST_HARNESS_H
#define SHIP_HOST_HARNESS_H

#include "harness_types.h"
#include "../r/r_gpu.h"
#include "wipe/semantic.h"

void dev_turn(Dev *dev, Machine *machines, int count, Demo *recording, Semantic **semantic, const ViewList *view,
              const Machine *classic_picture, bool *semantic_any, const char *shot_dir, RGpu *r_gpu,
              uint32_t r_drawn_frame, const uint32_t *different, bool *requested_r, bool *paused, bool *step,
              bool *running);
uint32_t dev_live_pad(Dev *dev, const Machine *ref);
void dev_received(Dev *dev, Machine *machines, int count);
void dev_close(Dev *dev);

#endif
