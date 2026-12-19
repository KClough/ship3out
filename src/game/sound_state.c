/* Retail 80120ec0, 801210a0, 80120e04.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include <stddef.h>
#include <libspu.h>
#include "asset.h"
#include "sound_state.h"
#include "pal.h"

static int32_t sample_register(ShipSoundState *sound, uint32_t size, uint32_t rate)
{
    unsigned i = 0;
    while (sound->samples[i].size != 0) {
        if (++i == 128) return -3;
    }
    ShipSoundSample *sample = &sound->samples[i];
    sample->size = size;
    /* MIPS shifts keep the low 32 bits before signed division. */
    sample->base_pitch = (int32_t)(rate << 12) / 44100;
    return (int32_t)i;
}

int32_t ship_sound_sample_register(ShipSoundState *sound, uint8_t *vag)
{
    return sample_register(sound, ship_asset_be32(vag + 12), ship_asset_be32(vag + 16));
}

int32_t ship_sound_sample_upload(ShipSoundState *sound, uint8_t *left, uint8_t *right)
{
    if (!sound->reverb.enabled) {
        return -1;
    }
    uint32_t size = ship_asset_be32(left + 12);
    sound->uploaded_bytes += size;
    int32_t address = (int32_t)SpuMalloc((int32_t)size);
    if (address == -1) {
        return -2;
    }
    uint32_t rate = ship_asset_be32(left + 16);
    int32_t i = sample_register(sound, size, rate);
    if (i < 0) return i;
    ShipSoundSample *sample = &sound->samples[i];
    sample->spu_addr = (uint32_t)address;
    SpuSetTransferStartAddr((uint32_t)address);
    SpuWrite(left + 48, size);
    SpuIsTransferCompleted(1);
    if (right) {
        size = ship_asset_be32(right + 12);
        address = (int32_t)SpuMalloc((int32_t)size);
        if (address == -1) {
            return -2;
        }
        if (ship_asset_be32(right + 16) != rate) {
            return -4;
        }
        sample->spu_addr2 = (uint32_t)address;
        sample->size2 = size;
        SpuSetTransferStartAddr((uint32_t)address);
        SpuWrite(right + 48, size);
        SpuIsTransferCompleted(1);
    }
    return i;
}

int32_t ship_sound_sample_forget(ShipSoundState *sound, unsigned index)
{
    ShipSoundSample *sample = &sound->samples[index];
    sample->size = 0;
    sample->base_pitch = 0;
    return 1;
}

int32_t ship_sound_sample_release(ShipSoundState *sound, unsigned index)
{
    if (!sound->reverb.enabled) {
        return -1;
    }
    ShipSoundSample *sample = &sound->samples[index];
    if (!sample->spu_addr)
        return -1;
    if (sample->spu_addr2) {
        SpuFree(sample->spu_addr2);
        sample->size2 = 0;
        sample->base_pitch = 0;
    }
    SpuFree(sample->spu_addr);
    return ship_sound_sample_forget(sound, index);
}

void ship_sound_voices_reset(ShipSoundState *sound)
{
    /* 80120e04: cursor store at tick 6, first SDK entry at tick 23.
     * SDK bodies own their ticks; this caller owns jal pairs and bookkeeping.
     * Publish each field in retail order before servicing the next deadline. */
    ship_psyz_advance_by(6);
    sound->voice_cursor = 0;
    ship_psyz_advance_by(15);
    ship_psyz_advance_atomic(2);
    for (unsigned i = 0; i < 24; ++i) {
        SpuSetKey(0, 1u << i);
        sound->slots[i].lifetime = 0;
        ship_psyz_advance_by(1);
        sound->slots[i].flags = 0;
        ship_psyz_advance_by(1);
        sound->slots[i].channel0 = -1;
        ship_psyz_advance_by(1);
        sound->slots[i].channel1 = -1;
        ship_psyz_advance_by(3);
        sound->channels[i].dirty = 0;
        ship_psyz_advance_by(1);
        sound->channels[i].voice_flags = 0;
        ship_psyz_advance_by(1);
        sound->channels[i].key_on_delay = 0;
        ship_psyz_advance_by(i == 23 ? 14 : 4);
        if (i != 23) {
            ship_psyz_advance_atomic(2);
            ship_psyz_advance_by(1);
        }
        ship_psyz_advance_atomic(2);
    }
}
