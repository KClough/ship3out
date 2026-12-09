/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_game.h"

void ship_pickup_sound(ShipSoundState *sound, const ShipSoundSpatial *spatial, uint32_t pickup)
{
    int32_t id;
    switch (pickup & 0xff) {
    case 1: id = 0x1c; break;
    case 2: id = 0x2a; break;
    case 3: id = 0x26; break;
    case 4: id = 0x1f; break;
    case 5: id = 0x27; break;
    case 6: id = 0x20; break;
    case 7: id = 0x21; break;
    case 8: id = 0x24; break;
    case 10: id = 0x22; break;
    case 11: id = 0x28; break;
    case 13: id = 0x23; break;
    default: return;
    }
    ship_sound_effect_play(sound, spatial, id, 0xff, 0xf, 0xf, 0x100, (ShipSoundPhase){0, 0});
}
