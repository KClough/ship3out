/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "expanding_burst.h"
#include "racer_effects.h"
#include "track_geometry.h"
#include "weapon_dispatch.h"
#include "weapon_projectile.h"

void ship_weapon_projectile_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    static const int32_t speeds[4] = {256, 351, 500, 600};
    const ShipProjectile *projectile = weapons->projectile;
    if (*projectile->type8)
        return;
    *projectile->type8 = 1;
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail's predicate reads past the 15 racers */
    if (!ship_racer_type_zero(weapons->racers, (int32_t)owner) && record->active >= 5) {
        record->active = (int16_t)((uint32_t)record->active - (uint16_t)weapons->speed_scale);
        return;
    }
    record->active = (int16_t)((uint32_t)weapons->durations[7] * 5u);
    const Ship *ship = &weapons->ships[owner];
    Section *section = ship->section;
    if (section == NULL) abort(); /* retail reads its face at address 0x34 */
    record->section = section;
    const Circuit *circuit = projectile->circuit;
    int32_t face = section->face;
    for (;; ++face) {
        if (face < 0 || face >= circuit->face_count) abort(); /* retail scans past the faces */
        if (circuit->faces[face].flags & 1) break;
    }
    const VECTOR direction = {ship->dir[0], ship->dir[1], ship->dir[2], 0};
    ship_weapon_plane_projection(record->dir, direction, circuit, &circuit->faces[face], ship->pos,
                                 projectile->gte);
    const int8_t control = projectile->damage->thrust_control;
    if (control < 0 || control > 3) abort(); /* retail's speed is then a stale register */
    const uint32_t speed = (uint32_t)speeds[control] * (weapons->speed_flag ? 3u : 1u);
    const uint32_t scale = (uint32_t)weapons->speed_scale * 77u;
    const unsigned shift = ((uint32_t)projectile->physics_shift + 6u) & 31u;
    for (unsigned k = 0; k < 3; ++k) {
        const int32_t fast = (int32_t)((uint32_t)record->dir[k] * speed) >> 8;
        record->dir[k] = (int32_t)((uint32_t)fast * scale) >> shift;
    }
    record->vel_x = ship->vel.vx >> 6;
    record->vel_y = ship->vel.vy >> 6;
    record->vel_z = ship->vel.vz >> 6;
    record->floor_distance_or_wave_steps = 0;
    record->x = ship->pos.vx;
    record->y = ship->pos.vy;
    record->z = ship->pos.vz;
    record->callback = ship_weapon_projectile_update;
    record->notify = ship_effect_expanding_burst;
    record->kind_data[0] = 0;
}
