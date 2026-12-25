#ifndef SHIP_GAME_SOUND_STATE_H
#define SHIP_GAME_SOUND_STATE_H
#include <stdbool.h>
#include <stdint.h>
#include "countdown_state.h"
#include "sound_reverb.h"

/* CountdownState bytes halt (phase) and countdown_phase (value) as
 * retail sound code tests them: phase 1 (pause menu) with value 0 mutes. */
typedef enum { SHIP_COUNTDOWN_OTHER, SHIP_COUNTDOWN_COUNTING, SHIP_COUNTDOWN_MUTED } ShipCountdown;
static inline ShipCountdown ship_countdown(uint8_t phase, uint8_t value)
{
    return phase != 1 ? SHIP_COUNTDOWN_OTHER : value ? SHIP_COUNTDOWN_COUNTING : SHIP_COUNTDOWN_MUTED;
}

/* Addresses below are SPU RAM byte offsets, never host pointers. Runtime
 * records are host-endian; VAG headers are explicitly decoded in sound_state.c. */
typedef struct {
    uint32_t spu_addr, size, spu_addr2, size2;
    int32_t base_pitch;
} ShipSoundSample;
typedef struct {
    uint32_t dirty;
    uint32_t spu_addr;
    uint32_t voice_flags; /* 98%: Bit 0 marks use; bit 2 blocks the key-on countdown. */
    uint32_t key_on_delay; /* 98%: Value 1 requests key-on; otherwise this counts down to it. */
    int32_t vol_left, vol_right, pitch, owner;
} ShipSoundChannel;
typedef struct {
    uint32_t lifetime; /* 98%: Countdown used to age unprotected effects. */
    uint32_t base_pitch; /* 98%: Unscaled pitch from the sound sample. */
    uint32_t flags; /* 98%: Bit 0 marks use; bit 1 marks a protected slot. */
    uint32_t mode;
    uint32_t pitch_scale; /* 98%: Current pitch multiplier for the effect. */
    uint32_t linked_slot; /* 98%: Linked effect slot released with this effect. */
    int8_t channel0, channel1;
    uint8_t volume, pan, pan_second;
} ShipSoundSlot;

/* SpuCommonAttr ext fields. Retail never writes them, so the SDK commits
 * stack residue; G passes zero. Nonzero reverb/mix enable those inputs. */
typedef struct { int16_t left, right; int32_t reverb, mix; } ShipSoundExternal;

/* Synchronous: a device can service interrupts during any of these calls.
 * No device means no clock, no DMA, and no observations of key status. */
typedef struct {
    void (*initialize)(uint8_t mode, void *allocation_records);
    void (*common_volume)(uint32_t volume, ShipSoundExternal external);
    void (*cd_mix)(uint8_t mode, uint32_t volume);
    int32_t (*allocate)(uint32_t size);
    void (*transfer)(uint32_t address, uint8_t *payload, uint32_t size);
    void (*release)(uint32_t address);
    void (*advance)(uint32_t ticks);
    void (*atomic)(uint32_t ticks);
    void (*key)(bool on, uint32_t mask);
    void (*voice)(unsigned index, const ShipSoundChannel *channel, uint32_t dirty, bool muted);
    bool (*ended)(uint32_t mask);
    void (*reverb_depth)(uint8_t depth);
#ifndef SHIP_PSX
    void (*until)(uint64_t ticks);
#endif
} ShipSoundDriver;
extern const ShipSoundDriver ship_sound_spu;

typedef struct ShipSoundState {
    ShipSoundReverb reverb; /* The single enabled/reserved/active/depth owner. */
    uint32_t uploaded_bytes;
    ShipSoundSample samples[128];
    ShipSoundChannel channels[24];
    ShipSoundSlot slots[24];
    uint8_t voice_cursor, ready, output_mode, master_volume[2], cd_volume;
    uint8_t voice_callbacks_enabled;
    uint32_t release_mask;
    int32_t mute_ticks;
    void (*voice_complete)(void *context, int32_t slot);
    void *voice_complete_context;
    const ShipSoundDriver *driver;
} ShipSoundState;

/* Fixed-phase dual-voice paths preserve incoming secondary volumes (retail
 * t5/t6); neither playback entry nor its allocation/dispatch helpers assigns them.
 * Carry those two values explicitly, never through a native CPU register file. */
typedef struct { int32_t left, right; } ShipSoundPhase;

/* Retail 80120ec0. Without a device, register the same VAG metadata only.
 * For playback, 48-byte headers must be followed by readable payload and
 * padding: DMA rounds the SDK-clamped payload to 64 bytes; PIO reads
 * complete halfwords. Inputs may be unaligned. Like
 * the original, returns -1 disabled, -2 allocation failure, -3 table full,
 * -4 unequal stereo rates. Earlier allocations/writes survive later failure;
 * a mono upload does not clear stale second-channel fields. */
int32_t ship_sound_sample_upload(ShipSoundState *sound, uint8_t *left, uint8_t *right);
/* Retail 801210a0. Index is an existing table index. On a device addresses
 * are retained after free, and a zero second address leaves its size untouched. */
int32_t ship_sound_sample_release(ShipSoundState *sound, unsigned index);
/* Retail 80120e04. Resets allocation/slot activity, interleaving 24 key-offs
 * when attached; preserves samples, volumes, ownership and unrelated fields. */
void ship_sound_voices_reset(ShipSoundState *sound);

/* 80121f3c: round-robin channels 0..20, then first unprotected owner. */
int32_t ship_sound_channel_allocate(ShipSoundState *sound);
/* 801225f8: index of first slot whose active bit is clear, or -1. */
int32_t ship_sound_free_slot(const ShipSoundSlot slots[24]);
/* Existing slots use channel indices -1 or 0..23. Preserve the retail -1
 * alias into the final two sample records explicitly, without out-of-bounds
 * native pointers. Panning positions must be 0..30 when the table is used;
 * fixed-phase modes ignore that position. */
void ship_sound_mix_flat(ShipSoundState *sound, unsigned slot);
/* Return computed secondary gains so composed callers preserve live values
 * across subsequent fixed-phase voices, without a native CPU register file. */
ShipSoundPhase ship_sound_mix_panned(ShipSoundState *sound, unsigned slot, ShipSoundPhase phase);
ShipSoundPhase ship_sound_commit(ShipSoundState *sound, unsigned slot, ShipSoundPhase phase);
/* 80121534: sample is 0..127; requested <21 selects automatic allocation,
 * otherwise it selects channel 21..23. Secondary allocation can fail after
 * primary attachment; stale slot fields survive exactly as in retail. */
void ship_sound_play(ShipSoundState *sound, unsigned sample, int32_t volume,
                     int32_t pan, int32_t pan_second, int32_t scale,
                     uint32_t mode, int16_t requested, ShipSoundPhase phase);
/* 8012115c: dirty flags must be game-produced volume/pitch/address flags.
 * Enabled protected-slot completion requires a real native callback. */
void ship_sound_update(ShipSoundState *sound, ShipCountdown countdown);
/* Frame-end caller timing precedes the countdown read, even after a field wait. */
void ship_frame_audio(ShipSoundState *sound, const CountdownState *countdown);

#ifndef SHIP_PSX
/* One ordered batch per update. Release masks and dirty voices already
 * queue the commands; consume before the next update reuses those slots. */
typedef struct {
    uint64_t at;
    ShipCountdown countdown;
} ShipSoundEvent;
void ship_sound_dispatch(ShipSoundState *sound, ShipSoundEvent event);
#endif

/* 801217f4: automatic protected slot, duration zero. Returns its index,
 * -1 on slot/primary exhaustion (leaving initialized fields intact), or the
 * retail scalar 0x80170000 when disabled/not ready. No new bit-31 dirty flag.
 * Failed secondary allocation still returns the attached slot. */
int32_t ship_sound_play_protected(ShipSoundState *sound, unsigned sample, int32_t volume,
                                  int32_t pan, int32_t pan_second, int32_t scale,
                                  uint32_t mode, ShipSoundPhase phase);
/* 80121a58: incoming_mask is retail's incoming t2, used only when the primary
 * owner mismatches. Stop queues the actual release mask; update delivers it.
 * Channel0 may be -1 or 0..23; secondary negative values are ignored. Returns
 * the actual resulting mask (incoming_mask on guarded returns) for composed
 * stop callers; this is not SDK completion or a native register mirror. */
uint32_t ship_sound_stop(ShipSoundState *sound, uint32_t slot, uint32_t incoming_mask);
/* 80121b3c, 801223ec, 801224b4: invalid slots, disabled sound and unprotected
 * slots are unchanged. Pitch retains the nonzero secondary test and -1 alias;
 * pan/volume narrow to bytes and immediately run the real commit dispatcher.
 * A table-using narrowed pan must be 0..30. Fixed-phase values stay explicit. */
void ship_sound_pitch(ShipSoundState *sound, uint32_t slot, int32_t scale);
void ship_sound_pan(ShipSoundState *sound, uint32_t slot, int32_t pan, ShipSoundPhase phase);
ShipSoundPhase ship_sound_volume(ShipSoundState *sound, uint32_t slot, int32_t volume, ShipSoundPhase phase);
/* 80122450: the same guarded byte update for the second pan coordinate;
 * return actual secondary gains, or unchanged phase when guarded. */
ShipSoundPhase ship_sound_pan_second(ShipSoundState *sound, uint32_t slot, int32_t pan, ShipSoundPhase phase);
/* 801223c8: enables playback only when sound itself is enabled. */
void ship_sound_ready(ShipSoundState *sound);
#endif
