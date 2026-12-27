/* Retail 80121f3c, 80121c6c, 80121d4c, 80121534, 8012115c,
 * 801217f4, 80121a58, 80121b3c, 801223c8, 801223ec, 80122450 and 801224b4.
 * ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74;
 * src/game/UPSTREAM_NOTICE, not the SDK license.
 * Native ownership with optional synchronous device playback.
 * Selection/commit helpers: 801225f8 and 8012257c. See sound_state.h for the
 * two fixed-phase inputs which the retail entry leaves in incoming t5/t6. */
#include <stdint.h>
#include "sound_state.h"

extern const uint8_t panning_gain_table[32];

int32_t ship_sound_channel_allocate(ShipSoundState *sound)
{
    int32_t channel = sound->voice_cursor;
    int32_t start = channel;
    while (sound->channels[channel].voice_flags & 1u) {
        channel = (channel + 1) % 21;
        if (channel == start) {
            sound->voice_cursor = (sound->voice_cursor + 1) % 21;
            for (channel = 0; channel < 21; ++channel) {
                ShipSoundSlot *slot = &sound->slots[sound->channels[channel].owner];
                if (!(slot->flags & 2u)) {
                    slot->lifetime = 0;
                    slot->flags = 0;
                    break;
                }
            }
            if (channel == 21) channel = -1;
            break;
        }
    }
    sound->voice_cursor = (channel + 1) % 21;
    return channel;
}

static void channel_volumes(ShipSoundState *sound, int32_t channel,
                            unsigned slot, int32_t left, int32_t right)
{
    if (channel == -1) {
        /* The retail arrays are adjacent. Its flat mixer tests channel1 != 0,
         * not >= 0; a -1 owner aliases sample[127].size2. Failed secondary
         * allocation can reach the same alias in the panned mixer. Preserve
         * those exact field effects without negative indexing or type punning. */
        if (sound->samples[127].size2 != slot) return;
        sound->samples[126].size |= 3u;
        sound->samples[127].spu_addr = (uint32_t)left;
        sound->samples[127].size = (uint32_t)right;
        return;
    }
    ShipSoundChannel *voice = &sound->channels[channel];
    if (voice->owner != (int32_t)slot) return;
    voice->dirty |= 3u;
    voice->vol_left = left;
    voice->vol_right = right;
}

void ship_sound_mix_flat(ShipSoundState *sound, unsigned slot_index)
{
    ShipSoundSlot *slot = &sound->slots[slot_index];
    int32_t left = slot->volume * sound->master_volume[0] >> 2;
    int32_t right = slot->volume * sound->master_volume[1] >> 2;
    channel_volumes(sound, slot->channel0, slot_index, left, left);
    if (slot->channel1 != 0)
        channel_volumes(sound, slot->channel1, slot_index, right, right);
}

ShipSoundPhase ship_sound_mix_panned(ShipSoundState *sound, unsigned slot_index, ShipSoundPhase phase)
{
    ShipSoundSlot *slot = &sound->slots[slot_index];
    int32_t left = slot->volume * sound->master_volume[0] >> 2;
    int32_t right = slot->volume * sound->master_volume[1] >> 2;
    int32_t opposite;
    if (slot->mode & 2u) {
        right = left;
        opposite = left;
    } else if (slot->mode & 4u) {
        right = left;
        opposite = -left;
    } else {
        if (slot->mode & 8u) {
            if (slot->pan_second < 15)
                left = left * slot->pan_second / 15;
            else if (slot->pan_second >= 16)
                right = right * (30 - slot->pan_second) / 15;
            phase.left = right;
            phase.right = -right;
        }
        right = left * panning_gain_table[slot->pan] >> 8;
        opposite = left * panning_gain_table[30 - slot->pan] >> 8;
    }
    channel_volumes(sound, slot->channel0, slot_index, right, opposite);
    if (slot->mode & 8u)
        channel_volumes(sound, slot->channel1, slot_index, phase.left, phase.right);
    return phase;
}

ShipSoundPhase ship_sound_commit(ShipSoundState *sound, unsigned slot, ShipSoundPhase phase)
{
    if (sound->output_mode == 1) ship_sound_mix_flat(sound, slot);
    else if (sound->output_mode == 2) return ship_sound_mix_panned(sound, slot, phase);
    return phase;
}

static int32_t play_slot(ShipSoundState *sound, unsigned sample_index, int32_t volume,
                         int32_t pan, int32_t pan_second, int32_t scale,
                         uint32_t mode, int16_t requested, ShipSoundPhase phase,
                         int protected_slot)
{
    unsigned slot_index;
    for (slot_index = 0; slot_index < 24; ++slot_index)
        if (!(sound->slots[slot_index].flags & 1u)) break;
    if (slot_index == 24) {
        return -1;
    }
    ShipSoundSlot *slot = &sound->slots[slot_index];
    ShipSoundSample *sample = &sound->samples[sample_index];
    slot->flags = protected_slot ? 3 : 1;
    slot->lifetime = protected_slot ? 0 : 900;
    slot->mode = mode;
    slot->volume = (uint8_t)volume;
    slot->pan = (uint8_t)pan;
    slot->pan_second = (uint8_t)pan_second;
    slot->pitch_scale = (uint32_t)scale;
    slot->base_pitch = (uint32_t)sample->base_pitch;
    int32_t channel = requested < 21 ? ship_sound_channel_allocate(sound) : requested;
    if (channel == -1) {
        return -1;
    }
    slot->channel0 = (int8_t)channel;
    ShipSoundChannel *voice = &sound->channels[channel];
    voice->voice_flags = 1;
    voice->key_on_delay = 1;
    voice->owner = (int32_t)slot_index;
    uint32_t product = (uint32_t)scale * (uint32_t)sample->base_pitch;
    const uint32_t negative = product >> 31;
    if (negative) product += 255u;
    /* Retail sll 8; sra 16 retains and sign-extends product bits 8..23. */
    int32_t pitch = (int16_t)(uint16_t)(product >> 8);
    voice->pitch = pitch;
    voice->spu_addr = sample->spu_addr;
    voice->dirty |= 0x90u;
    if (!protected_slot && (mode & 0x10u)) voice->dirty |= 0x80000000u;
    if (mode & 8u) {
        voice->key_on_delay = 2;
        channel = ship_sound_channel_allocate(sound);
        if (channel != -1) {
            slot->channel1 = (int8_t)channel;
            voice = &sound->channels[channel];
            voice->voice_flags = 1;
            voice->key_on_delay = 1;
            voice->owner = (int32_t)slot_index;
            voice->pitch = pitch;
            /* Retail intentionally selects the primary address for both. */
            voice->spu_addr = sample->spu_addr;
            voice->dirty |= 0x90u;
        }
    } else slot->channel1 = -1;
    ship_sound_commit(sound, slot_index, phase);
    return (int32_t)slot_index;
}

void ship_sound_play(ShipSoundState *sound, unsigned sample, int32_t volume,
                     int32_t pan, int32_t pan_second, int32_t scale,
                     uint32_t mode, int16_t requested, ShipSoundPhase phase)
{
    if (!sound->reverb.enabled || !sound->ready) {
        return;
    }
    play_slot(sound, sample, volume, pan, pan_second, scale, mode, requested, phase, 0);
}

int32_t ship_sound_play_protected(ShipSoundState *sound, unsigned sample, int32_t volume,
                                  int32_t pan, int32_t pan_second, int32_t scale,
                                  uint32_t mode, ShipSoundPhase phase)
{
    /* Both disabled branches return the actual LUI result, not -1. This is
     * a scalar retail return artifact, never a guest/native pointer. */
    if (!sound->reverb.enabled || !sound->ready) {
        return 0x80170000u;
    }
    return play_slot(sound, sample, volume, pan, pan_second, scale, mode, -1, phase, 1);
}

uint32_t ship_sound_stop(ShipSoundState *sound, uint32_t slot_index, uint32_t incoming_mask)
{
    if (!sound->reverb.enabled || slot_index >= 24) {
        return incoming_mask;
    }
    ShipSoundSlot *slot = &sound->slots[slot_index];
    int32_t channel = slot->channel0;
    if (channel == -1) {
        if (sound->samples[127].size2 == slot_index) {
            incoming_mask = 1u << 31; /* MIPS variable shifts mask to five bits. */
            sound->samples[126].size = 0;
            sound->samples[126].size2 = 0;
        }
    } else if (sound->channels[channel].owner == (int32_t)slot_index) {
        incoming_mask = 1u << channel;
        sound->channels[channel].dirty = 0;
        sound->channels[channel].voice_flags = 0;
    }
    channel = slot->channel1;
    if (channel >= 0 && sound->channels[channel].owner == (int32_t)slot_index) {
        incoming_mask |= 1u << channel;
        sound->channels[channel].dirty = 0;
        sound->channels[channel].voice_flags = 0;
    }
    sound->release_mask |= incoming_mask;
    slot->flags = 0;
    return incoming_mask;
}

#define SLOT_LIVE(sound, slot) ((sound)->reverb.enabled && (slot) < 24 && ((sound)->slots[slot].flags & 2u))

void ship_sound_pitch(ShipSoundState *sound, uint32_t slot_index, int32_t scale)
{
    if (!SLOT_LIVE(sound, slot_index)) {
        return;
    }
    ShipSoundSlot *slot = &sound->slots[slot_index];
    slot->pitch_scale = (uint32_t)scale;
    uint32_t product = (uint32_t)scale * slot->base_pitch;
    const uint32_t negative = product >> 31;
    if (negative) product += 255u;
    int32_t pitch = (int16_t)(uint16_t)(product >> 8);
    int32_t channels[] = {slot->channel0, slot->channel1};
    for (unsigned i = 0; i < 2; ++i) {
        int32_t channel = channels[i];
        if (i == 1 && channel == 0) continue;
        if (channel == -1) {
            /* Channel[-1].pitch lies at sample[127].spu_addr2. */
            if (sound->samples[127].size2 == slot_index) {
                sound->samples[126].size |= 0x10u;
                sound->samples[127].spu_addr2 = (uint32_t)pitch;
            }
        } else if (sound->channels[channel].owner == (int32_t)slot_index) {
            sound->channels[channel].dirty |= 0x10u;
            sound->channels[channel].pitch = pitch;
        }
    }
}

void ship_sound_pan(ShipSoundState *sound, uint32_t slot, int32_t pan, ShipSoundPhase phase)
{
    if (!SLOT_LIVE(sound, slot)) return;
    sound->slots[slot].pan = (uint8_t)pan;
    ship_sound_commit(sound, slot, phase);
}

ShipSoundPhase ship_sound_volume(ShipSoundState *sound, uint32_t slot, int32_t volume, ShipSoundPhase phase)
{
    if (!SLOT_LIVE(sound, slot)) return phase;
    sound->slots[slot].volume = (uint8_t)volume;
    return ship_sound_commit(sound, slot, phase);
}

ShipSoundPhase ship_sound_pan_second(ShipSoundState *sound, uint32_t slot, int32_t pan, ShipSoundPhase phase)
{
    if (!SLOT_LIVE(sound, slot)) return phase;
    sound->slots[slot].pan_second = (uint8_t)pan;
    return ship_sound_commit(sound, slot, phase);
}

void ship_sound_ready(ShipSoundState *sound)
{
    if (sound->reverb.enabled) sound->ready = 1;
}

void ship_sound_update(ShipSoundState *sound, ShipCountdown countdown)
{
    if (!sound->reverb.enabled) {
        return;
    }
    const uint32_t decremented = sound->mute_ticks > 0;
    if (decremented) --sound->mute_ticks;
    if (countdown == SHIP_COUNTDOWN_MUTED) sound->mute_ticks = 4;
    uint32_t key_on = 0;
    const ShipSoundDriver *driver = sound->driver;
    if (driver) driver->key(false, sound->release_mask);
    sound->release_mask = 0;
    for (unsigned i = 0; i < 24; ++i) {
        ShipSoundChannel *voice = &sound->channels[i];
        if (voice->key_on_delay == 1) key_on |= 1u << i;
        uint32_t dirty = voice->dirty;
        if (dirty) {
            const uint32_t window = (uint32_t)sound->mute_ticks - 1u < 3u;
            bool muted = window && !(dirty & 0x80000000u);
            voice->dirty = muted ? 3 : 0;
            if (driver) driver->voice(i, voice, dirty, muted);
        }
        if ((voice->voice_flags & 1u) && voice->key_on_delay == 0) {
            /* Only real device feedback or the authored lifetime can end a voice. */
            bool ended = driver && driver->ended(1u << i);
            int32_t owner = voice->owner;
            ShipSoundSlot *slot = &sound->slots[owner];
            if (slot->lifetime) {
                if (slot->lifetime == 1) {
                    ended = true;
                    if (driver) driver->key(false, 1u << i);
                }
                --slot->lifetime;
            }
            if (ended) {
                owner = voice->owner;
                slot = &sound->slots[owner];
                if (sound->voice_callbacks_enabled) {
                    if (slot->flags & 2u) {
                        sound->voice_complete(sound->voice_complete_context, owner);
                    }
                }
                voice->dirty = 0;
                voice->voice_flags = 0;
                uint32_t flags = slot->flags;
                if (!(flags & 2u)) {
                    slot->lifetime = 0;
                    slot->flags = 0;
                } else if (flags & 4u) {
                    ShipSoundSlot *linked = &sound->slots[slot->linked_slot];
                    sound->channels[linked->channel0].voice_flags &= ~4u;
                    if (linked->channel1 >= 0)
                        sound->channels[linked->channel1].voice_flags &= ~4u;
                }
            }
        }
        if (voice->key_on_delay) {
            if (!(voice->voice_flags & 4u)) --voice->key_on_delay;
        }
    }
    if (driver && key_on) driver->key(true, key_on);
}

void ship_frame_audio(ShipSoundState *sound, const CountdownState *countdown)
{
    const ShipSoundDriver *driver = sound->driver;
    if (driver) {
        driver->advance(2);
        driver->atomic(2);
    }
    ship_sound_update(sound, ship_countdown(countdown->halt, countdown->countdown_phase));
}

#ifndef SHIP_PSX
void ship_sound_dispatch(ShipSoundState *sound, ShipSoundEvent event)
{
    const ShipSoundDriver *driver = sound->driver;
    if (driver) {
        driver->until(event.at);
        driver->advance(2);
        driver->atomic(2);
    }
    ship_sound_update(sound, event.countdown);
}
#endif
