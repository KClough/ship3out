/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_reset.h"
#include "progression.h"
#include "ship_abort.h"

void ship_race_progress_reset(uint8_t state[SHIP_RACE_PROGRESS_BYTES], const uint8_t *setup)
{
    for (unsigned i = 0; i < 15; ++i) {
        state[i] = 0;
        state[i + 30] = 0;
    }
    const uint8_t index = state[0xa5];
    const int8_t class_id = (int8_t)setup[0x8a];
    if (class_id == 1 && index >= 8)
        abort();
    state[0xa7] = (uint8_t)ship_challenge_track(index, class_id);
}
