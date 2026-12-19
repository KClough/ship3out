/* Native 801222f4.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "sound_state.h"

void ship_sound_reverb_depth(ShipSoundState *sound, uint8_t depth)
{
    ShipSoundReverb *state = &sound->reverb;
    /* A failed hardware reservation inhibits depth changes. Generation
     * alone tracks the requested depth without claiming a work area. */
    if (!state->enabled || (sound->driver && !state->reserved)) return;
    state->depth = depth >= 0x80 ? 0x7f : depth;
    if (sound->driver && state->active) sound->driver->reverb_depth(state->depth);
}
