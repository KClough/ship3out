/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "weather_simulation.h"
#include "effects.h"
#include "asset.h"
void ship_weather_point_respawn(LaneTable *table, uint32_t *random_state,
                                unsigned lane, unsigned row, unsigned column)
{
    LaneSlot *slot = &table->slots[lane][row];
    uint8_t *point = slot->particles + column * 24;
    int32_t r0 = ship_effect_random(random_state);
    ship_asset_put16(point, (r0 & 127) + 96);
    int32_t r1 = ship_effect_random(random_state);
    uint32_t x = (uint32_t)slot->section->pos[0] - 2048u + (r1 & 4095);
    int32_t r2 = ship_effect_random(random_state);
    int32_t r3 = ship_effect_random(random_state);
    uint32_t y = (uint32_t)slot->section->pos[1] - (r2 & 4095) - (r3 & 1023);
    int32_t r4 = ship_effect_random(random_state);
    uint32_t z = (uint32_t)slot->section->pos[2] - 2048u + (r4 & 4095);
    int32_t r5 = ship_effect_random(random_state);
    uint32_t scale = (r5 & 1) ? 2u : 1u;
    ship_asset_put32(point + 4, x - (uint32_t)slot->pos.vx * scale);
    ship_asset_put32(point + 8, y - (uint32_t)slot->pos.vy * scale);
    ship_asset_put32(point + 12, z - (uint32_t)slot->pos.vz * scale);
}
