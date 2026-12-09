/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "weapon_dispatch.h"
#include "weapon_missile.h"

void ship_missile_claim_slot(CallbackRecord *record, SceneNodeEntry *entries, int16_t first, unsigned count)
{
    record->scene_slot = first;
    for (unsigned k = 0; k < count; ++k) {
        SceneNodeEntry *entry = &entries[record->scene_slot];
        if ((int16_t)entry->reserved != 1) {
            entry->reserved = 1;
            return;
        }
        ++record->scene_slot;
    }
}

void ship_missile_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    record->active = (int16_t)((uint16_t)record->active - (uint16_t)weapons->speed_scale);
    if (record->active > 0) return;
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail reads past the 15 ship rows */
    const Ship *ship = &weapons->ships[owner];
    record->floor_distance_or_wave_steps = 0;
    record->active = (int16_t)((uint32_t)weapons->durations[11] * 5u);
    record->section = ship->section;
    ship_missile_claim_slot(record, weapons->entries, 17, 15);
    if (record->scene_slot == 32)
        record->scene_slot = -1;
    ship_missile_aim(record, weapons);
    record->x = (int32_t)((uint32_t)ship->pos.vx + (uint32_t)(ship->dir[0] >> 4));
    record->y = (int32_t)((uint32_t)ship->pos.vy + (uint32_t)(ship->dir[1] >> 4));
    record->z = (int32_t)((uint32_t)ship->pos.vz + (uint32_t)(ship->dir[2] >> 4));
}
