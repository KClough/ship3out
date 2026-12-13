/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "race_rules.h"
#include "racer_effects.h"
#include "sound_effects.h"

void ship_challenge_checkpoint(const ShipChallengeCheckpoint *in, const FaceSlot bonuses[3],
                               int32_t index)
{
    if (index < 0 || index >= 15) abort();
    Racer *racer = &in->racers[index];
    Ship *ship = &in->ships[index];
    if (racer->destroyed != 0) return;
    if (in->route_option == 0 && in->phase != 8) return;
    if (in->phase == 7) return;
    if (in->countdown->halt != 0 && in->countdown->run_on == 0) return;
    if (in->countdown->countdown_phase != 0) return;

    if (!in->bonus_only && ship->lap_number >= 0 && ship->lap_number < in->laps + 1) {
        const int16_t time = racer->checkpoint_time_remaining;
        if (time > 0) {
            if (time <= 500 && time % 100 == 0 && in->wrecks[index] == -1 &&
                ship_racer_type_zero_mode_one(in->racers, index))
                ship_sound_effect_play(in->sound, in->spatial, 19, 200, 15, 15,
                                       (500 - time) / 25 * 8 + 260, (ShipSoundPhase){0, 0});
        } else {
            ship->flags_ec |= 8;
            if (ship->autopilot_time_left > 0) {
                ship->autopilot_time_left = 0;
                ship->handler = in->player;
                ship->rate[0] = 0;
            }
        }
    }
    /* Retail also scans the section's faces for flag 1 and discards the result. */
    for (unsigned i = 0; i < 3; ++i) {
        if (bonuses[i].face != ship->section->route) continue;
        if (racer->checkpoint_bonus_last_laps[i] < ship->lap_number) {
            if (ship_racer_type_zero_mode_one(in->racers, index))
                ship_sound_effect_play(in->sound, in->spatial, 41, 255, 15, 15, 256,
                                       (ShipSoundPhase){0, 0});
            racer->checkpoint_time_remaining = (int16_t)((uint32_t)(uint16_t)racer->checkpoint_time_remaining +
                                           (uint32_t)bonuses[i].count * 100u);
            in->flashes[index] = 50;
            ship->flags_ec &= ~8u;
            racer->checkpoint_bonus_last_laps[i] = ship->lap_number;
        }
        return;
    }
}
