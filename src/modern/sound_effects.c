/* Retail 80137dfc and 800e8cb8. Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_effects.h"
#include "asset.h"

void ship_sound_effect_play(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                            int32_t id, int16_t volume, int16_t pan,
                            int16_t pan_second, int32_t pitch, ShipSoundPhase phase)
{
    if (id == -1) return;
    if (volume > 230) volume = 230;
    int16_t voice = 0;
    if (id == 29) voice = 23;
    if (id == 37) voice = 22;
    if (id == 28) voice = 21;
    ship_sound_play(sound,(unsigned)spatial->samples[id],(uint8_t)volume,
                     (uint8_t)pan,(uint8_t)pan_second,pitch,id == 7 ? 0x12u : 2u,voice,phase);
}

void ship_sound_event_play(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                           const void *record, ShipSoundPhase phase)
{
    uint32_t kind = ship_asset_u32(record);
    if (kind < 4)
        ship_sound_effect_play(sound,spatial,46-(int32_t)kind,200,15,15,256,phase);
}
