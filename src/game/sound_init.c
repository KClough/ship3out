/* Native 80120c44, 801220ac, 80122378, 80122518, 80122548, 80122650.
 * Game-code notice: src/game/UPSTREAM_NOTICE.
 * Explicit common-attribute inputs are the user-approved G-only correction;
 * external attributes are a caller input (zero in G). */
#include "sound_init.h"

void ship_sound_initialize(ShipSoundState *sound, uint8_t mode,
                           const ShipSoundDriver *driver, void *allocation_records)
{
    sound->driver = driver;
    if (driver) driver->initialize(mode, allocation_records);
    for (unsigned i=0;i<128;++i) {
        sound->samples[i].spu_addr=0;sound->samples[i].size=0;
        sound->samples[i].spu_addr2=0;sound->samples[i].size2=0;
    }
    for (unsigned i=0;i<24;++i) {
        sound->channels[i].dirty=0;
        sound->channels[i].voice_flags=0;sound->channels[i].key_on_delay=0;
        sound->slots[i].lifetime=0;sound->slots[i].flags=0;
        sound->slots[i].channel0=-1;sound->slots[i].channel1=-1;
    }
    sound->voice_cursor=0;
    sound->reverb.enabled=1;
    sound->output_mode=mode;
    sound->reverb.reserved=0;
    sound->ready=0;
    sound->release_mask=0;
}

void ship_sound_common_volume(ShipSoundState *sound, int32_t left, int32_t right,
                              int32_t level, int32_t scale, ShipSoundExternal external)
{
    sound->cd_volume=(uint8_t)level;
    sound->master_volume[0]=(uint8_t)left;sound->master_volume[1]=(uint8_t)right;
    const ShipSoundDriver *driver = sound->driver;
    if (driver) {
        uint32_t volume=(((uint32_t)level&255u)*((uint32_t)scale&255u))>>8;
        driver->common_volume(volume, external);
        /* Read the mode after any interrupt serviced by the common write. */
        driver->cd_mix(sound->output_mode, volume);
    }
}

void ship_sound_output_mode(ShipSoundState *sound, uint8_t mode, ShipSoundExternal external)
{
    if (!sound->reverb.enabled) return;
    sound->output_mode=mode;
    ship_sound_common_volume(sound,sound->master_volume[0],sound->master_volume[1],sound->cd_volume,255,external);
}
void ship_sound_master_volume(ShipSoundState *sound, uint8_t left, uint8_t right)
{
    ship_sound_common_volume(sound,left,right,sound->cd_volume,255,(ShipSoundExternal){0});
}
void ship_sound_cd_volume(ShipSoundState *sound, uint8_t level)
{
    ship_sound_common_volume(sound,sound->master_volume[0],sound->master_volume[1],level,255,(ShipSoundExternal){0});
}
void ship_sound_scale(ShipSoundState *sound, uint8_t scale)
{
    ship_sound_common_volume(sound,sound->master_volume[0],sound->master_volume[1],sound->cd_volume,scale,(ShipSoundExternal){0});
}
