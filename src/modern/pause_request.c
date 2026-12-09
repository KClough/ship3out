/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "race_rules.h"
#include "sound_effects.h"

static void pause_open(const ShipPauseRequest *in, Racer *racer, int32_t index)
{
    ship_sound_effect_play(in->sound, in->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
    racer->pressed_pad_buttons = 0;
    CountdownState *countdown = in->countdown;
    countdown->halt_changed = 1;
    countdown->halt = 1;
    countdown->pause_owner = (uint8_t)index;
    countdown->run_on = 1;
}

void ship_pause_request(const ShipPauseRequest *in, int32_t index)
{
    if (index < 0 || index >= 15) abort();
    Racer *racer = &in->racers[index];
    if ((racer->pressed_pad_buttons & 8) && in->clock >= 5 &&
        !ship_pause_blocked(in->racers, in->wrecks, in->countdown, in->mode, index)) {
        if (in->countdown->halt == 0) pause_open(in, racer, index);
        return;
    }
    /* ship_pause_blocked is false in mode 2. */
    if (in->mode == 2 && in->countdown->halt == 0 &&
        racer->destroyed == 0 && (racer->pressed_pad_buttons & 0x4000))
        pause_open(in, racer, index);
}
