/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "sound_game.h"
#include "racer_effects.h"
#include "ship_neighbor.h"
#include <stdbool.h>
#include "ship_abort.h"

bool ship_missile_lock_on_refresh(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                                  Ship ships[15], const ShipListEntry *order, int16_t count,
                                  const Racer *racers, const LapSlot *lap_slots, int16_t lap_length,
                                  ShipLockOn locks[15], int32_t index)
{
    if (index < 0 || index >= 15)
        abort(); /* past the fifteen ships and lock-on states */
    Ship *self = &ships[index];
    ShipLockOn *lock = locks ? &locks[index] : NULL;
    const bool following = (self->flags & 8) != 0;
    const int32_t own = lap_slots[self->lap_slot].pos;

    for (unsigned slot = 0; slot < 2; ++slot) {
        const int32_t target = self->target[slot];
        if (target == -1)
            continue;
        if (target < 0 || target >= 15)
            abort(); /* retail reads past the fifteen ships */
        const Ship *other = &ships[target];
        int32_t gap = lap_slots[other->lap_slot].pos - own;
        if (!following)
            gap = -gap;
        if (gap < 0)
            gap += lap_length;
        const bool wrong_side = (self->section->flags & 0x10) != (other->section->flags & 0x10);
        const bool out_of_range = following ? (uint32_t)(gap + 3) >= 0x3b : gap >= 48;
        if (wrong_side || (other->flags_ec & 0x10000) || out_of_range)
            self->target[slot] = -1;
    }

    int32_t found = -1;
    int32_t current = index;
    int32_t fallback_weight = 12;
    bool assigned = false;
    for (unsigned slot = 0; slot < 2; ++slot) {
        int32_t target = self->target[slot];
        if (target == -1) {
            const int32_t candidate = following
                ? ship_neighbor_active(ships, order, count, current)
                : ship_neighbor_forward(ships, order, count, current);
            bool follows = false;
            if (candidate != -1) {
                if (candidate < 0 || candidate >= 15)
                    abort(); /* past the fifteen ships */
                const Ship *other = &ships[candidate];
                int32_t gap = lap_slots[other->lap_slot].pos - own;
                if (!following)
                    gap = -gap;
                if (gap < 0)
                    gap += lap_length;
                follows = candidate != index &&
                    (self->section->flags & 0x10) == (other->section->flags & 0x10) &&
                    (!following || !(other->flags_ec & 0x10000)) && (uint32_t)(gap + 3) < 0x33;
                if (follows) {
                    current = candidate;
                    found = candidate;
                    target = candidate;
                    if (lock) lock->weight[slot] = 12 + (int32_t)slot * 3;
                }
            }
            if (!follows && found != -1) {
                target = found;
                if (lock) lock->weight[slot] = fallback_weight;
            }
            if (target != -1) {
                self->target[slot] = (int8_t)target;
                assigned = true;
                if (sound && ship_racer_type_zero_mode_one(racers, index))
                    ship_sound_effect_play(sound, spatial, 16, 100, 15, 15, 256,
                                           (ShipSoundPhase){0, 0});
            }
        } else {
            found = target;
        }
        fallback_weight += 12;
    }
    return assigned;
}
