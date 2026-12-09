/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACER_RECORDING_H
#define SHIP_MODERN_RACER_RECORDING_H
#include <stdint.h>
#include <stdbool.h>
#include "control_map.h"
#include "countdown_state.h"
#include "racer.h"
#include "ship.h"

/* Replay recording bitstreams are arrays of 16-bit words, filled
 * least-significant bit first. Positions are bit indices 0..0xfffff: in
 * that range retail's signed (position >> 4) and 16-bit masked word
 * indices agree. Writers only OR bits in; callers supply a zeroed stream.
 * A changed value is one marker bit followed by the value; an unchanged
 * value is a single zero bit (skipped, not written). */
static inline uint32_t ship_recording_bit(const uint16_t *bits, int32_t position)
{
    return (uint32_t)(bits[(position >> 4) & 0xffff] >> (position & 15)) & 1u;
}

static inline uint32_t ship_recording_value(const uint16_t *bits, int32_t position, unsigned width)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < width; ++i)
        value |= ship_recording_bit(bits, position + (int32_t)i) << i;
    return value;
}

static inline int32_t ship_recording_put(uint16_t *bits, int32_t position, uint32_t value, unsigned width)
{
    bits[(position >> 4) & 0xffff] |= (uint16_t)(1u << (position & 15));
    for (unsigned i = 0; i < width; ++i) {
        int32_t at = position + 1 + (int32_t)i;
        bits[(at >> 4) & 0xffff] |= (uint16_t)(((value >> i) & 1u) << (at & 15));
    }
    return position + 1 + (int32_t)width;
}

/* Changed byte: marker and eight bits. The history byte always becomes value. */
static inline int32_t ship_recording_put_byte(uint16_t *bits, int32_t position, uint8_t value, uint8_t *history)
{
    position = value != *history ? ship_recording_put(bits, position, value, 8) : position + 1;
    *history = value;
    return position;
}

/* A recorded byte replaces history; otherwise history is replayed. */
static inline int32_t ship_recording_take_byte(const uint16_t *bits, int32_t position, uint8_t *value,
                                               uint8_t *history)
{
    if (!ship_recording_bit(bits, position)) {
        *value = *history;
        return position + 1;
    }
    *value = *history = (uint8_t)ship_recording_value(bits, position + 1, 8);
    return position + 9;
}

/* 80102d9c: control flags (flags_0c & ~recording_suppressed_actions) packed into recorded
 * buttons, with (speed_scale & 0x1f) << 10. */
int32_t ship_recording_buttons(const Racer *racer, uint16_t speed_scale);
/* 80102e70: replaces flags_0c with the flags of the low 10 recorded button
 * bits and returns the recorded speed_scale, (buttons & 0xffff) >> 10. */
uint32_t ship_recording_buttons_apply(Racer *racer, int32_t buttons);
/* 80102fb8: buttons recorded for racer, or its recording.previous_button_word;
 * the returned speed_scale is stored as a full word. */
int32_t ship_recording_read_buttons(Racer *racer, int32_t position, const uint16_t *bits, int32_t *speed_scale);
/* 80103104: second recording. History is source->remote.previous_button_word; flags go to
 * the selected target racer (retail DAT_80194b28). */
int32_t ship_recording_read_remote_buttons(Racer *source, Racer *target, int32_t position, const uint16_t *bits,
                                           int32_t *speed_scale);

/* 8010325c, 80103358, 80103454: pitch_axis, target_1a, target_19 against
 * the recording's previous_{pitch,steer,action_5}_axis histories. */
int32_t ship_recording_write_1b(Racer *racer, int32_t position, uint16_t *bits);
int32_t ship_recording_write_1a(Racer *racer, int32_t position, uint16_t *bits);
int32_t ship_recording_write_19(Racer *racer, int32_t position, uint16_t *bits);
/* 80103550, 80103824, 80103af8: restore those bytes from the same histories
 * and set flags_0c bit 0x100, 4 or 2 respectively. */
int32_t ship_recording_read_1b(Racer *racer, int32_t position, const uint16_t *bits);
int32_t ship_recording_read_1a(Racer *racer, int32_t position, const uint16_t *bits);
int32_t ship_recording_read_19(Racer *racer, int32_t position, const uint16_t *bits);
/* 8010368c, 80103960, 80103c34: use the remote recording's axis histories;
 * the byte and flag bit go to the selected target racer. */
int32_t ship_recording_read_remote_1b(Racer *source, Racer *target, int32_t position, const uint16_t *bits);
int32_t ship_recording_read_remote_1a(Racer *source, Racer *target, int32_t position, const uint16_t *bits);
int32_t ship_recording_read_remote_19(Racer *source, Racer *target, int32_t position, const uint16_t *bits);

/* 80103dcc: records one frame of racer (racers[index]) for ship
 * (ships[index]). gate_limit is retail DAT_801ce98c[DAT_801910cc];
 * speed_scale and clock are retail 0x80173af8 and 0x80173aec.
 * A control_kind mode change opens the next mode slot at the current
 * cursor; slot 31 stops recording. Buttons, then for modes 2/3 target_1a and
 * pitch_axis (mode 3) or target_19 (mode 2 with extra set), are
 * written while recording is live, the cursor is at most 0x17fff and
 * ship->lap_number <= gate_limit. A cursor past 0x18000 - 12 stops it.
 * Once mode slot 31 is reached, the native writer leaves the full table
 * intact and only publishes the final cursor and live race clock. */
void ship_recording_write(Racer *racer, const Ship *ship, uint8_t gate_limit, uint16_t speed_scale, int32_t clock);

/* Preview-only context: unlike ShipRecordingPlayback, retains the guest
 * disable gate and caller-owned end callback.
 * 801044cc/8010427c: the native replay callers use the existing decoded
 * Racer streams, never a guest address or the original callback table.
 * phase1/phase4 are countdown_state.halt/run_on; disabled is
 * DAT_80175fa8. The caller owns current speed_scale and actual player/AI
 * handler identities. on_end is the real 800e5480 callback and is required
 * if that branch executes. Streams must contain all visited bit positions;
 * a reached offset slot >=32 aborts instead of reading adjacent host fields. */
typedef struct {
    uint8_t phase1, phase4;
    int32_t disabled;
    int32_t *speed_scale;
    void (*player)();
    void (*ai)();
    void (*on_end)(Ship *ships, int32_t index);
} ShipRecordingPreviewPlayback;
void ship_recording_playback(Racer *racer, Ship *ships, int32_t index,
                             const ShipRecordingPreviewPlayback *in);
void ship_recording_playback_remote(Racer *source, Racer *target, Ship *ships,
                                    int32_t selected, const ShipRecordingPreviewPlayback *in);

/* Playback inputs of 801044cc/8010427c. countdown is the 801d1b3c gate
 * (halt == 0 or run_on != 0 runs playback); speed_scale
 * receives the recorded scale (80173af8); player_handler/ai_handler are the
 * retail identities 80119d50/800e2d00. Retail additionally requires the word
 * 80175fa8 to be zero; no shipped file stores to it or takes its address and
 * its data initializer is 0, so it is not an input. */
typedef struct {
    const CountdownState *countdown;
    int32_t *speed_scale;
    void (*player_handler)(), (*ai_handler)();
    bool retail_remote;
} ShipRecordingPlayback;
/* 801044cc: replays racers[index]'s own recording (slot 0x118) while the
 * cursor is below its end and it is not stopped. A nonzero cursor equal to
 * the current mode slot's offset loads that slot's mode and advances the
 * slot. Modes 2/3 read buttons and target_1a, then target_19 (mode 2 with
 * extra set) or pitch_axis (mode 3); others read buttons only.
 * Otherwise it stops, and a player-handled ships[index] becomes AI-handled,
 * gets ship_boost_speed and boost 0. */
void ship_recording_play(const ShipRecordingPlayback *, Racer *racers, Ship *ships, int32_t index);
/* 8010427c: the same for racers[index]'s second recording (slot 0x204),
 * whose bytes and flags land on racers[target] (retail DAT_80194b28); there
 * is no stopped check. Past the end, a player-handled ships[target] gets
 * boost 0 and the AI handler, then ship_boost_speed when the cursor is
 * positive. Neither routine marks the remote recording stopped. In both, a
 * mode slot past the 32-entry offset table aborts: the recorder always
 * zero-terminates at slot <= 31, so only foreign data reaches it. */
void ship_recording_play_remote(const ShipRecordingPlayback *, Racer *racers, Ship *ships, int32_t index,
                                int32_t target);

/* Inputs of 80102c44. */
typedef struct {
    uint32_t seed, random;          /* 80173a90 master seed, 80173a98 RNG */
    int32_t phase;                  /* 80194b90 */
    const uint8_t *setup;           /* 801d1b7c: bytes 5, 8 and 0x85 */
    const uint8_t *classes, *ships; /* racer_class_by_slot, racer_ship_by_slot (15 each) */
    const ShipControlMap *map;
    int32_t viewed;                 /* 8019be44 */
} ShipRecordingSetup;
/* 80102c44: starts recording (either Racer view) for racers[index], seen as
 * racer: seeds, mode slot 0 = racer->control_kind at offset 0, cleared
 * cursors/histories/flags, clock 999999, setup bytes, slot tables and a
 * zeroed 0x3000-byte stream. extra is 1 when the NeGcon action-5 row of
 * player (index != viewed) names an axis (> 0x8fef). */
void ship_recording_begin(Recording *, const Racer *racer, int32_t index, const ShipRecordingSetup *);
#endif
