/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "racer_effects.h"
#include "track_wave.h"
#include "weapon_dispatch.h"

static const Section *linked(const Section *section)
{
    if (section == NULL) abort(); /* retail reads through address 0 */
    return section;
}

void ship_track_wave_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail's predicate reads past the 15 racers */
    const bool type_zero = ship_racer_type_zero(weapons->racers, (int32_t)owner);
    if (!type_zero && record->active >= 5) {
        record->active = (int16_t)((uint32_t)record->active - (uint16_t)weapons->speed_scale);
        return;
    }
    record->active = (int16_t)((uint32_t)weapons->durations[8] * 5u);
    const Ship *ship = &weapons->ships[owner];
    Section *section = ship->section;
    linked(section);
    record->section = section;
    const Circuit *circuit = weapons->wave->circuit;
    int32_t face = section->face;
    for (;; ++face) {
        if (face < 0 || face >= circuit->face_count) abort(); /* retail scans past the faces */
        if (circuit->faces[face].flags & 1) break;
    }
    record->callback = ship_track_wave_update;
    record->floor_distance_or_wave_steps = 0;
    record->notify = ship_weapon_idle;
    const Section *next = linked(section->next);
    uint32_t dot = 0;
    for (unsigned axis = 0; axis < 3; ++axis)
        dot += ((uint32_t)next->pos[axis] - (uint32_t)section->pos[axis]) * (uint32_t)ship->dir[axis];
    const Section *far;
    if ((int32_t)dot >= 0) {
        record->kind_data[0] = 0x40;
        far = linked(next->next);
    } else {
        record->kind_data[0] = 0;
        far = linked(linked(section->prev)->prev);
    }
    record->x = far->pos[0];
    record->y = far->pos[1];
    record->z = far->pos[2];
    *weapons->wave->distance = 0;
}
