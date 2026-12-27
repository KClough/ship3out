/* Native-width observations of actual game owners; no guest RAM image. */
#ifndef SHIP_GAME_SEMANTIC_NATIVE_H
#define SHIP_GAME_SEMANTIC_NATIVE_H
#include "game_main.h"
#include "wipe/semantic.h"

#include <stdbool.h>
#include <stdio.h>

/* Called at the original session/start/update/exit boundaries. Observation
 * never advances a device, dispatches callbacks or changes game state. */
void semantic_native_sample(const ShipGame *game, SemBoundary boundary);
void semantic_native_sample_at(const ShipGame *, SemBoundary, uint32_t field);
/* Borrow the encoded samples since the preceding field, then reset the queue.
 * The returned bytes remain valid until the next sample is written. */
size_t semantic_native_take(const uint8_t **bytes);
/* Sim-invariance check (tools/sim_invariance.sh): after each sample, write its
 * lifecycle key and a hash of its encoding to `out`; with `detail`, also one
 * line per observation. NULL stops. */
void semantic_native_hash_to(FILE *out, bool detail);
#endif
