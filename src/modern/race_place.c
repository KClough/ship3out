/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "gte_math.h"
#include <libgte.h>
int32_t ship_race_place(const Ship *ships, const Racer *racers, const int16_t *order,
                       uint8_t count, int32_t self, Gte *gte)
{
    const Ship *current = &ships[self];
    if (current->flags_ec & 0x8000) return count;
    const Section *section = current->section;
    VECTOR position = {(int32_t)((uint32_t)current->pos.vx - (uint32_t)section->pos[0]),
        (int32_t)((uint32_t)current->pos.vy - (uint32_t)section->pos[1]),
        (int32_t)((uint32_t)current->pos.vz - (uint32_t)section->pos[2]), 0};
    VECTOR direction = {(int32_t)((uint32_t)section->next->pos[0] - (uint32_t)section->pos[0]),
        (int32_t)((uint32_t)section->next->pos[1] - (uint32_t)section->pos[1]),
        (int32_t)((uint32_t)section->next->pos[2] - (uint32_t)section->pos[2]), 0};
    int16_t place = 1;
    for (unsigned i = 0; i < count; ++i) {
        int16_t index = order[i];
        if (index == self || racers[index].destroyed != 0) continue;
        const Ship *other = &ships[index];
        if ((other->flags_ec & 0x8000) || (current->lap_number >= 2 && other->lap_number < current->lap_number)) continue;
        if (current->race_progress == other->race_progress) {
            const Section *other_section = other->section;
            VECTOR offset = {(int32_t)((uint32_t)other->pos.vx - (uint32_t)other_section->pos[0]),
                (int32_t)((uint32_t)other->pos.vy - (uint32_t)other_section->pos[1]),
                (int32_t)((uint32_t)other->pos.vz - (uint32_t)other_section->pos[2]), 0};
            int32_t self_angle = ship_vector_angle(position, direction, gte);
            int32_t other_angle = ship_vector_angle(offset, direction, gte);
            int32_t first_cosine = rcos(self_angle >> 3);
            int32_t first_length = ship_square_root0(gte, (int32_t)((uint32_t)position.vx * (uint32_t)position.vx +
                (uint32_t)position.vy * (uint32_t)position.vy + (uint32_t)position.vz * (uint32_t)position.vz));
            int32_t first = (int32_t)((uint32_t)first_cosine * (uint32_t)first_length) >> 12;
            int32_t second_cosine = rcos(other_angle >> 3);
            int32_t second_length = ship_square_root0(gte, (int32_t)((uint32_t)offset.vx * (uint32_t)offset.vx +
                (uint32_t)offset.vy * (uint32_t)offset.vy + (uint32_t)offset.vz * (uint32_t)offset.vz));
            int32_t second = (int32_t)((uint32_t)second_cosine * (uint32_t)second_length) >> 12;
            if (second >= first) ++place;
        } else if (current->race_progress < other->race_progress) ++place;
    }
    for (unsigned i = 0; i < count; ++i) {
        int16_t index = order[i];
        if (index != self && (racers[index].destroyed == 1 || racers[index].destroyed == 5)) ++place;
    }
    return place;
}
