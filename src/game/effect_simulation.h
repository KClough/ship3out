/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_EFFECT_SIMULATION_H
#define SHIP_GAME_EFFECT_SIMULATION_H
#include <libgte.h>
#include "effects.h"
#include "debris.h"
#include "lane_table.h"
#include "racer.h"
#include "ship.h"
#include <stdbool.h>
#include "motion_step.h"
#include <stdint.h>

typedef struct {
    int32_t tile, dot, quad;
} ShipEffectBanks;

/* A one-PAL-update pit spark rises beneath its ship. Keep its footprint
 * in ship-relative world axes; debris records and both renderers use XYZ
 * in world space. A zero step count is the retail, unstepped burst. */
typedef struct {
    int16_t x, z;
    uint8_t ship, phase, steps;
} ShipPitSpark;

/* PAL 2X-8X: the step each record counts its update in (effect_substep.c),
 * keyed by the pools' generation counters; spawns by their life. */
enum { SHIP_EFFECT_PHASE = 0x3f };
typedef struct ShipEffectBirths {
    uint16_t particle_seen[31], event_seen[SHIP_EVENT_CAPACITY], debris_seen[128], trail_seen[32];
    uint8_t particle[31], event[SHIP_EVENT_CAPACITY], debris[128], trail[32], spawn[4];
    uint8_t spawn_alive;
    ShipPitSpark pit[128];
} ShipEffectBirths;

typedef struct {
    ShipDebrisEffects *debris;
    ShipParticleStorage *particles;
    ShipEventStorage *events;
    LaneTable *weather;
    BackdropState *backdrop;
    struct ShipBackdropLifetimes *backdrop_lifetimes;
    const Ship *primary, *viewed;
    int32_t previous[3], progress;
    int32_t suppressed, debris_enabled, race_state;
    int32_t lightning, lightning_remaining;
    int16_t camera_changed;
    const ViewCamera *streak_camera;
    void (*streak_handler)(ViewCamera *, Racer *);
    int16_t streak_mode;
    int32_t streak_eye[8][3]; /* same substep of the preceding PAL exposure */
    unsigned streak_steps;
    uint8_t mode;
    /* PAL 2X-8X: count > 1 runs the update as this step of the PAL update
     * (ship_effect_update_step); the draw then leaves spawns alone. */
    ShipMotionStep step;
    ShipSpawnEffects *spawns;
#ifdef SHIP_PSX
    /* Only the 1X simulation runs here. Pit bursts finish writing their
     * anchors before the view borrows the substep storage. */
    union {
        ShipEffectBirths births;
        ShipPoolSample pool_sample;
    };
    _Static_assert(sizeof(ShipPoolSample) <= sizeof(ShipEffectBirths), "PSX pool sample must fit");
#else
    ShipEffectBirths births;
#endif
} ShipEffectUpdate;
/* 801382b4. One original update: when unsuppressed, clear far color, update
 * mode-4 weather or mode-6 backdrop, then (if enabled) camera debris, section
 * debris and mode-7 lightning. Always finish with debris/trails, events and
 * particles, in that order. All draws use debris->random_state. Camera/view,
 * primary ship flags, viewed ship section, live native pools and the changed
 * sound-source halfword are explicit inputs. No PAL scheduler or stack-residue
 * emulation; the kind-1 retain/ kind-2 zero CODE contracts apply unchanged. */
void ship_effect_update(Gte *, const ViewCamera *, ShipEffectUpdate *);

/* PAL 2X-8X: one step of the update above, every pool advanced by its share
 * on the same curves (effect_substep.c). Phase 0 also runs the per-update
 * rules: section debris and lightning. */
void ship_effect_update_step(Gte *, const ViewCamera *, ShipEffectUpdate *);
/* PAL 2X-8X: give every record not yet stepped this phase as its birth,
 * DEFERRED to its next update if spawned after the step's PAL counterpart
 * ran the effects (weapons, kill zones, views). */
void ship_effect_update_births(ShipEffectUpdate *, unsigned phase, bool deferred);

/* 801381d8. Disabled/unrecognized modes leave all offsets untouched.
 * Mode 4 needs lanes; mode 6 needs backdrop. Signed display index and wrapped
 * products are retained. Backdrop's dot stride is its retained unknown_08,
 * NOT its sprite count. Offsets index typed native packet arrays. */
void ship_effect_banks(ShipEffectBanks *, int32_t suppressed, uint8_t mode,
                       int16_t display_index, const LaneTable *, const BackdropState *);
/* 80140f9c. Ring backing has mask+1 records, mask >=0. Advance-before-write;
 * three RNG draws per positive count. All unspecified bytes survive. */
void ship_effect_debris_spawn(DebrisRing *, uint32_t *random_state, int32_t count,
                              const VECTOR *position, const VECTOR *velocity, const struct ShipDebrisWall *wall);
/* 8013ce10. Actual Section next/prev links, skip flag-1 sections and revisit
 * each section twice before moving: ship_flags bit 8 selects next, else prev.
 * Backing must cover the requested walk
 * (progress>>5). height is the original view-object y input. Progress advances
 * by one only while (progress>>5)<16; no scheduling or synthetic PAL ticks. */
void ship_effect_section_debris(DebrisRing *, uint32_t *random_state,
                                Section *first, uint32_t ship_flags, int32_t height,
                                int32_t *progress);
/* 8013c668. previous holds the actual prior view xyz. Nonzero changed resets
 * it before deriving wrapped camera motion/brightness; history updates even
 * for nonpositive mask. Visit [0,mask), not the spare mask-th row. Only active
 * kind-1 rows receive camera velocity, +350 y, byte-life decrement and RGB.
 * Approved G-only exception: retain unknown_27 instead of persisting the
 * unwritten fourth entry-stack color byte. No RNG/GTE or PAL scheduling. */
void ship_effect_debris_camera(DebrisRing *, int32_t previous[3],
                               const ViewObject *, int16_t changed);
/* 80140e00. Exact low-side-bit masking/equality against the caller's state;
 * only racer.local_view_slot ==1 chooses the alternate side. Other bits count. */
bool ship_effect_eligible(const Racer *, uint32_t word, uint32_t state);

/* Only bypass the stamp and range tests of ship_view_proximity. A missing
 * cockpit, inactive viewer or eliminated AI is not a distance omission. */
static inline bool ship_full_effect_view(const Ship *ship, const Racer *racers,
                                         int32_t source, int32_t viewer, int32_t mode)
{
    return (unsigned)viewer < 15 && racers[viewer].local_view_slot &&
           (mode == 2 || source != viewer || (ship->flags & 0x10004) != 4) &&
           (!(ship->flags_ec & 0x8000) || !racers[source].control_type);
}

typedef struct {
    const Ship *ships;
    const Racer *racers;
    int32_t primary_index, secondary_index, alternate_mode;
    uint8_t mode;
    ShipMotionStep step;
    ShipPitSpark *pit; /* native anchors, indexed by the debris ring slot */
    struct ShipFullEffects *full;
    int32_t visibility_mode;
} ShipDebrisBurst;
/* 8013ca90. source_index names a readable Ship and Racer; side lookups use
 * ship_racer_effect_bit's -1/readable-index contract. Exact original admission,
 * mode-2 flag guard and 32+64 or 8+16 particle phases. Ring backing has mask+1
 * rows, mask >=0. Disabled emission changes neither ring nor RNG. Positive
 * emission retains unrelated bytes and produces kind 0/life 1 records.
 * At PAL 2X-8X each phase emits its share of both rings about the live ship. */
void ship_effect_debris_burst(DebrisRing *, uint32_t *random_state,
                              const ShipDebrisBurst *, int32_t source_index);
/* 8013c830. choices is ship_index's first slot model; order/spans are
 * span_count-entry 8013b5a4 tables: the viewed craft's, as in retail, or,
 * when choices has more entries (retail reads past those tables), the
 * racer's own (approved G-only correction, game_race.c). Draws a first entry
 * and a span-masked second until their order values differ, then writes two
 * trail records at index (write, then advance by & 2*mask-1) with five draws
 * each; bytes 0x23/0x27 survive. Retail's division traps on a zero count; a
 * count above span_count aborts. Like retail, it spins when
 * the draws never pick differing entries; the RNG's bit correlations make
 * that data dependent (count 8 with only spans[1] == 1 never ends). */
void ship_effect_trail_burst(DebrisTrailRing *, uint32_t *random_state,
                             const ObjectHeader *choices, const int16_t *order,
                             const uint8_t *spans, unsigned span_count, int32_t ship_index);
typedef struct {
    const Ship *ships;
    const Racer *racers, *viewed;      /* 801910e0, 801a5840 */
    ShipParticleStorage *particles;
    ShipEventStorage *events;
    DebrisTrailRing *trails;           /* 801e1f08 */
    const ObjectHeader *trail_choices; /* index's first slot model */
    const int16_t *trail_order;
    const uint8_t *trail_spans;
    unsigned trail_count;
    bool trails_enabled;               /* 80176280 */
    int32_t random_a, random_b;        /* 80173a8c, 80173aec */
    uint32_t *random_state;            /* 80173a94 */
    struct ShipFullEffects *full;
    int32_t visibility_mode;
} ShipWreckSmoke;
/* Bounded selection for the private ring; viewed-model order entries may
 * lie outside the smaller wreck model. */
void ship_full_trail_burst(const ShipWreckSmoke *, int32_t index);
/* 80139148. index names a readable Ship and Racer. Pure RNG peeks gate and
 * jitter the point (only native births narrow to retail's SVECTOR); the
 * viewed racer's effect bit admits it. Flag 0x8000 emits one smoke particle;
 * otherwise the trail burst (when enabled), then unless the racer's ship has
 * flag 4: a glow event, an optional short glow sequence, a smoke particle and
 * a long smoke sequence. Approved G-only correction: the colour words' code
 * byte, unwritten stack in retail, is zero. */
void ship_effect_wreck_smoke(const ShipWreckSmoke *, int32_t index);
#endif
