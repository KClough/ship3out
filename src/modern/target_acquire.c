/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_game.h"
#include "racer_effects.h"
#include "ship_neighbor.h"
#include <stdbool.h>
#include "ship_abort.h"

bool ship_target_acquire(ShipSoundState *sound, const ShipSoundSpatial *spatial, Ship ships[15],
                         const ShipListEntry *order, int16_t count, const Racer *racers,
                         const LapSlot *lap_slots, int16_t lap_length,
                         const uint8_t targeted[15], int32_t index)
{
    if (index < 0 || index >= 15)
        abort(); /* past the fifteen ships */
    Ship *self = &ships[index];
    const int32_t own = lap_slots[self->lap_slot].pos;
    const int32_t other = ship_neighbor_active(ships, order, count, index);
    bool follows = false;
    if (other != -1) {
        if (other < 0 || other >= 15)
            abort(); /* past the fifteen ships */
        const Ship *ahead = &ships[other];
        if ((self->section->flags & 0x10) == (ahead->section->flags & 0x10)) {
            int32_t gap = lap_slots[ahead->lap_slot].pos - own;
            if (gap < 0)
                gap += lap_length;
            follows = (uint32_t)(gap + 3) < 0x33;
        }
    }
    if (!follows) {
        self->target[0] = -1;
        return false;
    }
    if (targeted[other] || self->target[0] == other)
        return false;
    self->target[0] = (int8_t)other;
    if (sound && ship_racer_type_zero_mode_one(racers, index))
        ship_sound_effect_play(sound, spatial, 16, 100, 15, 15, 256, (ShipSoundPhase){0, 0});
    return true;
}
