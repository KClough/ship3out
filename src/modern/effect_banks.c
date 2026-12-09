/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
void ship_effect_banks(ShipEffectBanks *banks, int32_t suppressed, uint8_t mode,
                       int16_t display_index, const LaneTable *lanes, const BackdropState *backdrop)
{
    if (suppressed) return;
    uint32_t index = (uint32_t)(int32_t)display_index;
    if (mode == 4) {
        banks->tile = (int32_t)(index * (uint32_t)lanes->params[1]);
        banks->dot = (int32_t)(index * (uint32_t)lanes->params[2]);
    } else if (mode == 6) {
        banks->tile = (int32_t)(index * (uint32_t)backdrop->tile_count);
        banks->dot = (int32_t)(index * (uint32_t)backdrop->dot_bank_stride);
        banks->quad = (int32_t)(index * (uint32_t)backdrop->poly_count);
    }
}
