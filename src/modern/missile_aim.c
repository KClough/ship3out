/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "racer_effects.h"
#include "record_models.h"
#include "track_geometry.h"
#include "weapon_dispatch.h"
#include "weapon_missile.h"

void ship_missile_aim(CallbackRecord *record, const ShipWeapons *weapons)
{
    static const int32_t speeds[4] = {256, 426, 724, 768};
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail reads past the 15 ship rows */
    const ShipMissile *missile = weapons->missile;
    const Circuit *circuit = missile->circuit;
    if (record->section == NULL) abort(); /* retail reads its face at address 0x34 */
    int32_t index = record->section->face;
    for (;; ++index) {
        if (index < 0 || index >= circuit->face_count) abort(); /* retail scans past the faces */
        if (circuit->faces[index].flags & 1) break;
    }
    const Ship *ship = &weapons->ships[owner];
    const VECTOR direction = {ship->dir[0], ship->dir[1], ship->dir[2], 0};
    ship_weapon_plane_projection(record->dir, direction, circuit, &circuit->faces[index], ship->pos,
                                 missile->gte);
    record->vel_x = ship->vel.vx >> 6;
    record->vel_y = ship->vel.vy >> 6;
    record->vel_z = ship->vel.vz >> 6;
    const uint32_t scale = (uint32_t)weapons->speed_scale * 77u;
    const unsigned shift = ((uint32_t)missile->physics_shift + 6u) & 31u;
    const int8_t mode = missile->damage->thrust_control;
    if (mode < 0 || mode > 3) abort(); /* retail's speed is then a stale register */
    const uint32_t speed = (uint32_t)speeds[mode] * (weapons->speed_flag ? 3u : 1u);
    for (unsigned k = 0; k < 3; ++k) {
        const int32_t scaled = (int32_t)((uint32_t)record->dir[k] * scale) >> shift;
        record->dir[k] = (int32_t)((uint32_t)scaled * speed) >> 8;
    }
    record->angle_x = ship->angle[0];
    record->angle_y = ship->angle[1];
    record->angle_z = ship->angle[2];
    record->callback = ship_missile_update;
    record->notify = ship_record_model_draw;
    const bool type_zero = ship_racer_type_zero(weapons->racers, (int32_t)owner);
    for (unsigned k = 0; k < 3; ++k)
        record->launch_heading[k] = type_zero ? ship->dir[k] >> 6 : 0;
}
