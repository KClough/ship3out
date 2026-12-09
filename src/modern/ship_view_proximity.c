/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "race_rules.h"
#include "racer_effects.h"

void ship_view_proximity(const ShipViewProximity *state, Gte *gte)
{
    Ship *ships = state->ships;
    for (uint32_t i = 0; i < state->count; ++i) {
        const int32_t id = state->order[i];
        if (id < 0 || id >= 15) abort();
        ships[id].view_mask = 0;
    }
    for (uint32_t j = 0; j < state->viewers; ++j) {
        if (j >= 15) abort();
        const Racer *viewer = &state->racers[j];
        if (viewer->local_view_slot == 0) continue;
        const bool first = viewer->local_view_slot == 1;
        const uint32_t clear = first ? 2 : 1, set = first ? 1 : 2, shift = first ? 0 : 4;
        for (uint32_t i = 0; i < state->count; ++i) {
            const int32_t id = state->order[i];
            if (id < 0 || id >= 15) abort();
            Ship *ship = &ships[id];
            ship->flags &= ~0x8200u;
            ship->flags_ec &= ~0x80u;
            const ViewObject *object = viewer->camera->object;
            const int32_t dx = (int32_t)((uint32_t)ship->pos.vx + (uint32_t)object->x) >> 3;
            const int32_t dy = (int32_t)((uint32_t)ship->pos.vy + (uint32_t)object->y) >> 3;
            const int32_t dz = (int32_t)((uint32_t)ship->pos.vz + (uint32_t)object->z) >> 3;
            int32_t distance = 0x895440;
            /* Retail range bits: 1 dx negative, 2 dx in range, 4 dy negative, 8 dy in range. */
            uint32_t range = (dx < 0) | (abs(dx) < 3001) << 1;
            if (range & 2)
                range |= (dy < 0) << 2 | (abs(dy) < 3001) << 3;
            if (range & 8) {
                gte_write_data(gte, 9, (uint32_t)dx);
                gte_write_data(gte, 10, (uint32_t)dy);
                gte_write_data(gte, 11, (uint32_t)dz);
                gte_execute(gte, 0x4aa00428);
                distance = (int32_t)(gte_read_data(gte, 25) + gte_read_data(gte, 26) +
                                     gte_read_data(gte, 27));
            }
            ship->camera_distance_sq = distance;
            /* Stage: 0 mode 2, 1 flags not 4, 2 other ship, 3 own ship (skipped). */
            const uint32_t stage = state->mode == 2 ? 0 : (ship->flags & 0x10004) != 4 ? 1 : id == (int32_t)j ? 3 : 2;
            if (stage == 3) {
                continue;
            }
            if ((ship->flags_ec & 0x8000) && !ship_racer_type_zero(state->racers, id)) continue;
            if ((ship->section->visibility_stamp & ~clear) != (state->frame | set)) continue;
            if (distance > 0x80538f) continue;
            ship->flags |= 0x200;
            ship->flags_ec |= 0x80;
            ship->view_mask |= (uint8_t)(1u << shift);
            if (distance <= 0x15f8ff) {
                ship->view_mask |= (uint8_t)(2u << shift);
                ship->flags |= 0x8000;
            }
        }
    }
}
