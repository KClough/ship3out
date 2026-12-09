/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "weapon_mine.h"
#include "weapon_dispatch.h"
#include "collision_vectors.h"
#include "model_instances.h"
#include "racer_effects.h"
#include "sound_geometry.h"

static SceneNodeEntry *entry_at(const ShipMine *in, int32_t index)
{
    if (index < 0 || index >= 92) abort();
    return &in->entries[index];
}

static int32_t sub(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }

void ship_mine_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipMine *in = weapons->mine;
    const ShipDamage *damage = in->damage;
    record->active = (int16_t)((uint32_t)record->active - (uint16_t)in->speed_scale);
    const bool spent = record->active < 0;
    if (spent) record->active = 0;
    if (record->active == 0) {
        entry_at(in, record->scene_slot)->reserved = 0;
        return;
    }
    record->angle_x = (int16_t)(record->angle_x + 0x80);
    SceneNodeEntry *entry = entry_at(in, record->scene_slot);
    ship_model_shade_pulse(&entry->node->list, record->active, 0);
    if (weapons->step.count > 1)
        ship_model_shade_pulse_note(&entry->node->list,
            (int16_t)((uint32_t)record->active - (uint16_t)in->speed_scale));
    for (int32_t i = 0; i < 15; ++i) {
        Ship *ship = &damage->ships[i];
        if ((ship->flags_ec & 0x8000) || i == record->ship_index) {
            continue;
        }
        const VECTOR distance = {sub(ship->pos.vx, record->x) >> 2, sub(ship->pos.vy, record->y) >> 2,
                                 sub(ship->pos.vz, record->z) >> 2, 0};
        if (ship_vector_magnitude(distance, in->gte) >= 100) {
            continue;
        }
        if (!(ship->flags & 0x4000) && !(ship->flags_ec & 0x10000)) {
            record->target_ship = (uint8_t)i;
            if (!ship_racer_type_zero(damage->racers, i)) {
                ship->speed >>= 3;
            } else {
                ship->vel.vx -= ship->vel.vx >> 1;
                ship->vel.vy -= ship->vel.vy >> 1;
                ship->vel.vz -= ship->vel.vz >> 1;
            }
        }
        ship_damage(damage, 3, i, 0);
        if (damage->energies[i] == 100)
            ship_kill_credit(damage->racers, damage->wrecks, damage->racer_count, i, record->ship_index,
                             damage->phase, in->scores, in->tallies, in->league);
        record->active = -1;
        entry->reserved = 0;
        const int16_t sample = ship->flags & 0x4000 ? 24 : 1;
        const int16_t gain = ship->flags & 0x4000 ? 8000 : 6400;
        const VECTOR position = {record->x, record->y, record->z, 0};
        ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->first, gain);
        if (in->second)
            ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->second, gain);
        return;
    }
}
