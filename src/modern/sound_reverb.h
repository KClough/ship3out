#ifndef SHIP_SOUND_REVERB_H
#define SHIP_SOUND_REVERB_H
#include <stdint.h>

/* M-owned game flags: 80175e68..6a and depth at 801d6e54. Keep bytes rather
 * than bools: unchanged nonzero flag values and full-byte depth are observable. */
typedef struct {
    uint8_t enabled;
    uint8_t reserved;
    uint8_t active;
    uint8_t depth;
} ShipSoundReverb;

void ship_sound_reverb_enable(ShipSoundReverb *state);
void ship_sound_reverb_activate(ShipSoundReverb *state);
void ship_sound_reverb_depth(ShipSoundReverb *state, uint8_t depth);
#endif
