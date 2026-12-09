/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "racer_effects.h"
#include "record_models.h"
#include "sound_effects.h"
#include "weapon_dispatch.h"
#include "weapon_mine.h"

void ship_mine_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    if ((uint32_t)(uint16_t)record->active - 1u >= 4u) {
        if (record->active > 0)
            record->active = (int16_t)((uint32_t)record->active - (uint16_t)weapons->speed_scale);
        return;
    }
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail reads past the 15 ships */
    const Ship *ship = &weapons->ships[owner];
    record->section = ship->section;
    record->scene_slot = 2;
    for (unsigned i = 0; i < 15; ++i) {
        SceneNodeEntry *entry = &weapons->entries[record->scene_slot];
        if (entry->reserved != 1) {
            entry->reserved = 1;
            break;
        }
        ++record->scene_slot;
    }
    if (record->scene_slot == 17) {
        record->scene_slot = -1;
        record->active = 0;
        return;
    }
    record->x = (int32_t)((uint32_t)ship->pos.vx - (uint32_t)(ship->dir[0] >> 4));
    record->y = (int32_t)((uint32_t)ship->pos.vy - (uint32_t)(ship->dir[1] >> 4));
    record->z = (int32_t)((uint32_t)ship->pos.vz - (uint32_t)(ship->dir[2] >> 4));
    record->angle_x = 0;
    const bool heard = ship_racer_type_zero(weapons->racers, (int32_t)owner);
    if (heard)
        ship_sound_effect_play(weapons->sound, weapons->spatial, 9, 255, 15, 15, 0x100, (ShipSoundPhase){0, 0});
    record->callback = ship_mine_update;
    record->notify = ship_record_model_pitch_draw;
    record->active = 350;
}
