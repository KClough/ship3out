/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "weather_simulation.h"
#include "asset.h"
void ship_weather_update(LaneTable *table, uint32_t *random_state, const ViewObject *view)
{
    for (int32_t lane = 0; lane < table->lane_count; ++lane) {
        for (unsigned row = 0; row < 30; ++row) {
            LaneSlot *slot = &table->slots[lane][row];
            int32_t x = (int32_t)((uint32_t)slot->section->pos[0] + (uint32_t)view->x);
            int32_t y = (int32_t)((uint32_t)slot->section->pos[1] + (uint32_t)view->y);
            int32_t z = (int32_t)((uint32_t)slot->section->pos[2] + (uint32_t)view->z);
            slot->in_view_range = (uint32_t)((x >> 14) + 1) < 2 &&
                                (uint32_t)((y >> 14) + 1) < 2 &&
                                (uint32_t)((z >> 14) + 1) < 2;
            if (!slot->in_view_range) continue;
            for (unsigned column = 0; column < 12; ++column) {
                uint8_t *point = slot->particles + column * 24;
                int32_t py = (int32_t)ship_asset_u32(point + 8);
                if (py < slot->height) {
                    ship_asset_put32(point + 4, ship_asset_u32(point + 4) + (uint32_t)slot->scaled[0]);
                    ship_asset_put32(point + 8, (uint32_t)py + (uint32_t)slot->scaled[1]);
                    ship_asset_put32(point + 12, ship_asset_u32(point + 12) + (uint32_t)slot->scaled[2]);
                }
                uint16_t life = ship_asset_u16(point) - 1;
                ship_asset_put16(point, life);
                if (life == 0) ship_weather_point_respawn(table, random_state, (unsigned)lane, row, column);
            }
        }
    }
}
