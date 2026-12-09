/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "weapon_dispatch.h"
#include "weapon_missile.h"

void ship_missile_launch_minus(CallbackRecord *record, const ShipWeapons *weapons)
{
    record->active = (int16_t)((uint16_t)record->active - (uint16_t)weapons->speed_scale);
    if (record->active > 0) return;
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail reads past the 15 ship rows */
    const Ship *ship = &weapons->ships[owner];
    record->active = (int16_t)((uint32_t)weapons->durations[11] * 5u);
    record->section = ship->section;
    ship_missile_claim_slot(record, weapons->entries, 17, 15);
    if (record->scene_slot == 32)
        record->scene_slot = -1;
    ship_missile_aim(record, weapons);
    const int32_t side[3] = {ship->lateral_x, ship->lateral_y, ship->lateral_z};
    const int32_t position[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
    int32_t *const out[3] = {&record->x, &record->y, &record->z};
    int32_t *const velocity[3] = {&record->vel_x, &record->vel_y, &record->vel_z};
    for (unsigned k = 0; k < 3; ++k) {
        const uint32_t offset = (uint32_t)(side[k] >> 5) + (uint32_t)(side[k] >> 6);
        *out[k] = (int32_t)((uint32_t)position[k] - offset + (uint32_t)(ship->dir[k] >> 4));
        *velocity[k] = (int32_t)((uint32_t)*velocity[k] - (uint32_t)(side[k] >> 7));
    }
}
