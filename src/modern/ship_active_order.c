/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "gte_math.h"
#include <libgte.h>
void ship_active_order(const Ship *ships, const LapSlot *slots, ShipListEntry *order,
                        int16_t *count, Gte *gte)
{
    int32_t kept = 0, bound = *count;
    for (int32_t i = 0; i < bound; ++i) {
        int16_t id = order[i].ship_index;
        const Ship *ship = &ships[id];
        if (!(ship->flags_ec & 0x8000)) {
            order[kept].lap_position = slots[ship->lap_slot].pos;
            order[kept].ship_index = id;
            ++kept;
        }
    }
    *count = (int16_t)kept;
    if (kept < 2) return;
    int changed;
    do {
        changed = 0;
        for (int32_t i = 0; i < kept - 1; ++i) {
            int swap = order[i].lap_position < order[i + 1].lap_position;
            if (swap) {
                changed = 1;
            } else if (order[i].lap_position == order[i + 1].lap_position) {
                const Ship *ship = &ships[order[i].ship_index];
                const Section *section = ship->section;
                VECTOR point = {
                    (int32_t)((uint32_t)ship->pos.vx - (uint32_t)section->pos[0]),
                    (int32_t)((uint32_t)ship->pos.vy - (uint32_t)section->pos[1]),
                    (int32_t)((uint32_t)ship->pos.vz - (uint32_t)section->pos[2]),0};
                VECTOR direction = {
                    (int32_t)((uint32_t)section->next->pos[0] - (uint32_t)section->pos[0]),
                    (int32_t)((uint32_t)section->next->pos[1] - (uint32_t)section->pos[1]),
                    (int32_t)((uint32_t)section->next->pos[2] - (uint32_t)section->pos[2]),0};
                /* Retail uses the LEFT ship twice, including both complete
                 * angle and length calls. Equal results still have GTE effects. */
                int32_t a = ship_vector_angle(point,direction,gte);
                int32_t b = ship_vector_angle(point,direction,gte);
                int32_t cosine_a = rcos(a >> 3);
                int32_t length_a = ship_square_root0(gte,(int32_t)((uint32_t)point.vx*(uint32_t)point.vx +
                    (uint32_t)point.vy*(uint32_t)point.vy + (uint32_t)point.vz*(uint32_t)point.vz));
                int32_t projection_a = (int32_t)((uint32_t)cosine_a*(uint32_t)length_a) >> 12;
                int32_t cosine_b = rcos(b >> 3);
                int32_t length_b = ship_square_root0(gte,(int32_t)((uint32_t)point.vx*(uint32_t)point.vx +
                    (uint32_t)point.vy*(uint32_t)point.vy + (uint32_t)point.vz*(uint32_t)point.vz));
                int32_t projection_b = (int32_t)((uint32_t)cosine_b*(uint32_t)length_b) >> 12;
                swap = projection_a < projection_b;
            }
            if (swap) {
                ShipListEntry first = order[i];
                order[i] = order[i + 1];
                order[i + 1] = first;
            }
        }
    } while (changed);
}
