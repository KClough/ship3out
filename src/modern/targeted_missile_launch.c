/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "racer_effects.h"
#include "record_models.h"
#include "sound_effects.h"
#include "track_geometry.h"
#include "weapon_dispatch.h"
#include "weapon_missile.h"

void ship_targeted_missile_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (record->active >= 5) {
        record->active = (int16_t)((uint16_t)record->active - (uint16_t)weapons->speed_scale);
        return;
    }
    record->active = (int16_t)((uint32_t)weapons->durations[12] * 5u);
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail reads past the 15 ship rows */
    Ship *ship = &weapons->ships[owner];
    const bool type_zero = ship_racer_type_zero(weapons->racers, (int32_t)owner);
    if (type_zero)
        ship_sound_effect_play(weapons->sound, weapons->spatial, 10, 150, 15, 15, 256, (ShipSoundPhase){0, 0});
    record->section = ship->section;
    ship_missile_claim_slot(record, weapons->entries, 32, 13);
    int found = -1;
    for (int k = 0; k < 2; ++k)
        if (ship->target[k] != -1) { found = k; break; }
    record->target_ship = found < 0 ? 0xff : (uint8_t)ship->target[found];
    /* Retail projects once itself before 80158388 projects again. */
    const Circuit *circuit = weapons->missile->circuit;
    int32_t floor = record->section->face;
    for (;; ++floor) {
        if (floor < 0 || floor >= circuit->face_count) abort(); /* retail scans past the faces */
        if (circuit->faces[floor].flags & 1) break;
    }
    ship_weapon_plane_projection(record->dir, (VECTOR){ship->dir[0], ship->dir[1], ship->dir[2], 0},
                                 circuit, &circuit->faces[floor], ship->pos, weapons->missile->gte);
    ship_missile_aim(record, weapons);
    const int32_t side[3] = {ship->lateral_x, ship->lateral_y, ship->lateral_z};
    int32_t *const position[3] = {&record->x, &record->y, &record->z};
    int32_t *const velocity[3] = {&record->vel_x, &record->vel_y, &record->vel_z};
    const int32_t origin[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
    const uint8_t mode = record->kind_data[0];
    for (unsigned k = 0; k < 3; ++k) {
        uint32_t p = (uint32_t)origin[k];
        if (mode == 0) {
            p = p + (uint32_t)(side[k] >> 5) - (uint32_t)(side[k] >> 6);
            *velocity[k] = (int32_t)((uint32_t)*velocity[k] + (uint32_t)(side[k] >> 6));
        } else if (mode == 1) {
            p = p - (uint32_t)(side[k] >> 5) - (uint32_t)(side[k] >> 6);
            *velocity[k] = (int32_t)((uint32_t)*velocity[k] - (uint32_t)(side[k] >> 6));
        }
        *position[k] = (int32_t)(p + (uint32_t)(ship->dir[k] >> 4));
    }
    record->callback = ship_targeted_missile_update;
    record->notify = ship_record_model_draw;
    if (found >= 0) ship->target[found] = -1;
}
