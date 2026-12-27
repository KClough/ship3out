/* Retail 80120ec0, 801210a0, 80120e04.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "asset.h"
#include "sound_state.h"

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

int32_t ship_sound_sample_upload(ShipSoundState *sound, uint8_t *left, uint8_t *right)
{
    if (!sound->reverb.enabled) {
        return -1;
    }
    uint32_t size = ship_asset_be32(left + 12);
    const ShipSoundDriver *driver = sound->driver;
    int32_t address = 0;
    if (driver) {
        sound->uploaded_bytes += size;
        address = driver->allocate(size);
        if (address == -1) return -2;
    }
    uint32_t rate = ship_asset_be32(left + 16);
    int32_t i = sample_register(sound, size, rate);
    if (i < 0) return i;
    ShipSoundSample *sample = &sound->samples[i];
    if (driver) {
        sample->spu_addr = (uint32_t)address;
        driver->transfer((uint32_t)address, left + 48, size);
    }
    if (right) {
        size = ship_asset_be32(right + 12);
        if (driver) {
            address = driver->allocate(size);
            if (address == -1) return -2;
        }
        if (ship_asset_be32(right + 16) != rate) {
            return -4;
        }
        if (driver) sample->spu_addr2 = (uint32_t)address;
        sample->size2 = size;
        if (driver) driver->transfer((uint32_t)address, right + 48, size);
    }
    return i;
}

int32_t ship_sound_sample_release(ShipSoundState *sound, unsigned index)
{
    if (!sound->reverb.enabled) {
        return -1;
    }
    ShipSoundSample *sample = &sound->samples[index];
    const ShipSoundDriver *driver = sound->driver;
    if (driver) {
        if (!sample->spu_addr) return -1;
        if (sample->spu_addr2) {
            driver->release(sample->spu_addr2);
            sample->size2 = 0;
            sample->base_pitch = 0;
        }
        driver->release(sample->spu_addr);
    } else sample->size2 = 0;
    sample->size = 0;
    sample->base_pitch = 0;
    return 1;
}

void ship_sound_voices_reset(ShipSoundState *sound)
{
    /* 80120e04: cursor store at tick 6, first SDK entry at tick 23.
     * SDK bodies own their ticks; this caller owns jal pairs and bookkeeping.
     * Publish each field in retail order before servicing the next deadline. */
    const ShipSoundDriver *driver = sound->driver;
    if (driver) driver->advance(6);
    sound->voice_cursor = 0;
    if (driver) {
        driver->advance(15);
        driver->atomic(2);
    }
    for (unsigned i = 0; i < 24; ++i) {
        if (driver) driver->key(false, 1u << i);
        sound->slots[i].lifetime = 0;
        if (driver) driver->advance(1);
        sound->slots[i].flags = 0;
        if (driver) driver->advance(1);
        sound->slots[i].channel0 = -1;
        if (driver) driver->advance(1);
        sound->slots[i].channel1 = -1;
        if (driver) driver->advance(3);
        sound->channels[i].dirty = 0;
        if (driver) driver->advance(1);
        sound->channels[i].voice_flags = 0;
        if (driver) driver->advance(1);
        sound->channels[i].key_on_delay = 0;
        if (!driver) continue;
        driver->advance(i == 23 ? 14 : 4);
        if (i != 23) {
            driver->atomic(2);
            driver->advance(1);
        }
        driver->atomic(2);
    }
}
