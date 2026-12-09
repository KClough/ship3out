#ifndef SHIP_MODERN_SOUND_EFFECTS_H
#define SHIP_MODERN_SOUND_EFFECTS_H
#include "sound_spatial.h"

/* 80137dfc: id is -1 (no access) or a resident mapping index 0..63.
 * Entry values narrow to signed halfwords, then volume is capped only above
 * 230; actual playback consumes their low bytes. IDs 28/29/37 select reserved
 * voices 21/23/22, and ID 7 retains mode 0x12 (not a new dirty bit). */
void ship_sound_effect_play(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                            int32_t id, int16_t volume, int16_t pan,
                            int16_t pan_second, int32_t pitch, ShipSoundPhase phase);
/* 800e8cb8: four readable little-endian event bytes, alignment unrestricted.
 * Kinds 0..3 select IDs 46..43 through real mapped playback; all others skip.
 * The original owner/object operands are unused, not native pointer scalars. */
void ship_sound_event_play(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                           const void *record, ShipSoundPhase phase);
#endif
