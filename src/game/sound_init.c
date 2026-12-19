/* Native 80120c44, 801220ac, 80122378, 80122518, 80122548, 80122650.
 * Game-code notice: src/game/UPSTREAM_NOTICE.
 * Explicit common-attribute inputs are the user-approved G-only correction;
 * external attributes are a caller input (zero in G). */
#include <libcd.h>
#include <libspu.h>
#include "sound_init.h"

static void common_attributes(short cd_volume, ShipSoundExternal external)
{
    SpuCommonAttr attr={
        .mask=0,
        .mvol={0x3fc0,0x3fc0},
        .mvolmode={SPU_VOICE_DIRECT,SPU_VOICE_DIRECT},
        .cd={.volume={cd_volume,cd_volume},.reverb=0,.mix=1},
        .ext={.volume={external.left,external.right},.reverb=external.reverb,.mix=external.mix}
    };
    SpuSetCommonAttr(&attr);
}

void ship_sound_initialize(ShipSoundState *sound, uint8_t mode, void *allocation_records)
{
    SpuInit();
    SpuInitMalloc(128,allocation_records);
    common_attributes(0x3fc0,(ShipSoundExternal){0});
    uint8_t diagonal=(uint8_t)(((mode==1 ? 0x7f : 0xff)*25u)>>6);
    uint8_t cross=mode==1 ? diagonal : 0;
    CdlATV mix={diagonal,cross,diagonal,cross};
    CdMix(&mix);
    SpuSetTransferMode(0);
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
#ifdef SHIP_NO_SPU
    (void)scale;
    (void)external;
#else
    uint32_t volume=(((uint32_t)level&255u)*((uint32_t)scale&255u))>>8;
    common_attributes((short)(volume<<6),external);
    uint32_t diagonal=sound->output_mode==1 ? volume>>1 : volume;
    uint32_t cross=sound->output_mode==1 ? volume>>1 : 0;
    CdlATV mix={(uint8_t)((diagonal*25u)>>6),(uint8_t)((cross*25u)>>6),
               (uint8_t)((diagonal*25u)>>6),(uint8_t)((cross*25u)>>6)};
    CdMix(&mix);
#endif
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
