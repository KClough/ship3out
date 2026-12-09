/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "random_records.h"
#include "effects.h"

int32_t ship_random_signed(uint32_t *state)
{
    return (int16_t)(ship_effect_random(state) % 255 - 128);
}
