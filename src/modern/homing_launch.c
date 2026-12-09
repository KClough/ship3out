/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "record_models.h"
#include "ship_geometry.h"
#include "track_geometry.h"
#include "weapon_dispatch.h"

void ship_homing_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    static const int32_t speeds[4] = {256, 351, 500, 600};
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail reads past the 15 ship rows */
    const Ship *ship = &weapons->ships[owner];
    record->section = ship->section;
    SceneNodeEntry *first = &weapons->entries[0];
    if (first->reserved != 0) {
        record->active = 0;
        return;
    }
    record->scene_slot = 4;
    first->reserved = 1;
    const ShipHomingUpdate *homing = weapons->homing;
    const Circuit *circuit = homing->circuit;
    if (ship->section == NULL) abort(); /* retail reads its face at address 0x34 */
    int32_t index = ship->section->face;
    for (;; ++index) {
        if (index < 0 || index >= circuit->face_count) abort(); /* retail scans past the faces */
        if (circuit->faces[index].flags & 1) break;
    }
    const TrackFace *face = &circuit->faces[index];
    const VECTOR direction = {ship->dir[0], ship->dir[1], ship->dir[2], 0};
    ship_weapon_plane_projection(record->dir, direction, circuit, face, ship->pos, homing->gte);
    const uint32_t scale = (uint32_t)weapons->speed_scale * 77u;
    const unsigned shift = ((uint32_t)homing->steer.physics_shift + 6u) & 31u;
    const int8_t mode = homing->steer.speed_mode;
    if (mode < 0 || mode > 3) abort(); /* retail's speed is then a stale register */
    const uint32_t speed = (uint32_t)speeds[mode] * (weapons->speed_flag ? 3u : 1u);
    for (unsigned k = 0; k < 3; ++k) {
        const int32_t scaled = (int32_t)((uint32_t)record->dir[k] * scale) >> shift;
        record->dir[k] = (int32_t)((uint32_t)scaled * speed) >> 8;
    }
    record->vel_x = ship->vel.vx >> 6;
    record->vel_y = ship->vel.vy >> 6;
    record->vel_z = ship->vel.vz >> 6;
    record->floor_distance_or_wave_steps = 0;
    record->x = ship->pos.vx;
    record->y = ship->pos.vy;
    record->z = ship->pos.vz;
    record->angle_x = ship->angle[0];
    record->angle_y = ship->angle[1];
    record->callback = ship_homing_update;
    record->notify = ship_record_model_first_draw;
    const TrackPoint *a = &circuit->points[face->point[0]], *b = &circuit->points[face->point[1]];
    const int32_t edge_x = (int32_t)((uint32_t)a->vx - (uint32_t)b->vx) >> 1;
    const int32_t edge_z = (int32_t)((uint32_t)a->vz - (uint32_t)b->vz) >> 1;
    const int32_t rel_x = (int32_t)((uint32_t)record->x - (uint32_t)b->vx) >> 1;
    const int32_t rel_z = (int32_t)((uint32_t)record->z - (uint32_t)b->vz) >> 1;
    const int32_t side = (int32_t)((uint32_t)edge_x * (uint32_t)rel_z - (uint32_t)edge_z * (uint32_t)rel_x);
    record->kind_data[0] = side >= 0 ? 1 : 2;
}
