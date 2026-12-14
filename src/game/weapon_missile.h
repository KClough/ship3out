/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_WEAPON_MISSILE_H
#define SHIP_GAME_WEAPON_MISSILE_H
#include <stdint.h>
#include "callback.h"
#include "birds.h"
#include "debris.h"
#include "effects.h"
#include "motion_step.h"
#include "racer_damage.h"
#include "scene.h"
#include "track.h"
#include "view.h"
#include "wipe/gte.h"

/* The missiles' inputs besides the record, reached through
 * `ShipWeapons.missile` (weapon_dispatch.h); the weapon records, scene
 * entries, speed_scale, speed flag and pickup durations (8017839c[11],
 * 801783c8, the untargeted reflect life; [12], 801783cc, the targeted one)
 * are `ShipWeapons`'. Racers, ships, energies, wrecks, the racer count,
 * phase, walk mode (801d1b80) and sound come from damage, and
 * damage->thrust_control is the signed setup byte 8 (DAT_801d1b7c[8]). */
typedef struct {
    const ShipDamage *damage;       /* 801562b8 */
    uint32_t *scores;               /* 8017c484, for 80104750 */
    uint8_t *tallies, *league;      /* 8018ad64, 8018ad88 */
    const Circuit *circuit;         /* DAT_801985d4 */
    ShipBirds *birds;             /* 800fa490 */
    DebrisRing *debris;             /* DAT_801e1b10, filled by 80140f9c */
    uint32_t *random;               /* cosmetic_random (80173a94), drawn by 80104aa0 */
    ShipEventStorage *events;       /* 801e1f14, for 80140438 */
    Gte *gte;                       /* SquareRoot0 and the plane distances */
    /* racers[8019be44].camera, and racers[8018ae98].camera while 8018ae94
     * is set (otherwise NULL). */
    const ViewCamera *first, *second;
    int32_t random_a, random_b;     /* 80173a8c / 80173aec */
    int32_t physics_shift;          /* 80173afc */
} ShipMissile;

/* The missiles' id-4 smoke colour, retail (32, 24, 24) once per update. PAL
 * 2X-8X puffs every substep, so the trail stays unbroken behind the missile,
 * each channel c at (c - 1) / N + 1, rounded: the puffs blend additively and
 * the GTE fade floors a channel, half a unit lost per puff on average, so N
 * puffs carry PAL's mean (c - 1) / 2 in R. The 5-bit renderers instead
 * draw the phase-zero samples at full strength (ship_effect_events). */
static inline uint32_t ship_missile_smoke(ShipMotionStep step)
{
    if (step.count <= 1)
        return SHIP_SMOKE_RGB;
    const uint32_t n = step.count, red = (31u + n / 2) / n + 1, green = (23u + n / 2) / n + 1;
    return red | green << 8 | green << 16;
}

/* 80158fa4: the untargeted missile, the callback the launchers
 * 801587a8/801589c0/80158cbc install through 80158388 and the targeted
 * missile 8015a45c falls back to. Life is `active`, with floor distance
 * in floor_distance_or_wave_steps, slot scene_slot, direction dir[0..2],
 * velocity vel_x/vel_y/vel_z, position x/y/z (pos_pad is the unread pad),
 * owner ship_index, victim target_ship and weapon kind.
 *
 * - The section walks to the position (8012ed50, damage's walk mode). The
 *   slot's scene entry list pulses at life (801516ec, mode 0). The flagged
 *   face is the section's first face with flag bit 0.
 * - Per axis velocity becomes v - (v >> 6) for v = velocity + direction,
 *   and the position moves by it. dist is the plane distance (800ed8ac) of
 *   the position from the flagged face's point[0] along its normal.
 * - Unless height is -1, the position moves by ((200 - dist) * normal) >>
 *   13 per axis and height takes dist's low halfword. Retail first stores
 *   -1 when height is nonzero, |height - dist| > 500 (8014b3d4) and life <
 *   durations[11] * 5 - 16, but overwrites it with dist at once, so that pure
 *   test is omitted.
 * - Life drops by speed_scale (halfwords, wrapping).
 * - The first ship i (0..14) without flags_ec 0x8000, other than the owner,
 *   whose quartered offset has ship_vector_magnitude below 200:
 *   - with flags_ec 0x20000 reflects the missile: owner i, life
 *     durations[11] * 5 (halfword), direction and velocity -(v >> 1),
 *     angle_x negated; nothing else happens this call;
 *   - otherwise, unless shielded (flags 0x4000 or flags_ec 0x10000), a
 *     racer that is not type zero (8013491c) gains twice the normal of the
 *     face after its section's flagged face in velocity, its unsigned speed
 *     >> 5, roll rate r % 250 (80104a1c) and yaw bias (r' - 0x4000) >> 1
 *     (80104a48); a type-zero racer loses (v * 3) >> 2 of its velocity with
 *     roll 80104a74 % 250 and yaw from 80104a1c. Damage 1 follows (801562b8)
 *     and the kill credit when its energy is 100. Life -1, target_ship = i,
 *     the slot's unknown_04 clears, and sample 1 (gain 6400) plays at the
 *     position for both cameras unless the racer is type zero (re-tested
 *     after the damage), which plays effect 1 (volume 75, pans 15, pitch
 *     256, 80137dfc) instead.
 * - Otherwise, unless the section has flags 2, the first unflagged section
 *   face the missile is on or behind (plane distance <= 0) ends it: 16
 *   debris records (8011fe6c to 80140f9c) at the position with velocity
 *   (normal * 15) >> 9, life -2, the slot's unknown_04 clears, sample 4
 *   (gain 8160) plays and nearby birds wake (800fa490). Retail guards that
 *   clear with slot >= 0; the pulse has already required 0..91.
 * - Otherwise an id-4 event (80140438) spawns at the position with zero
 *   velocity and acceleration, colour (32, 24, 24), progress rate 511 and
 *   size 40; retail leaves the colour's code byte as stack residue and every
 *   event renderer discards it, so it is zero here. The mine hit (801542a0)
 *   then runs with the 30 records.
 *
 * Arithmetic wraps; shifts are arithmetic on words. Aborts where retail
 * reads undefined data: a slot outside 0..91 (at the pulse, after the
 * section walk has stored), a NULL hit ship section, and face or point indices
 * (including the flagged-face scans and the successor face) outside the
 * circuit. */
void ship_missile_update(CallbackRecord *, const ShipWeapons *);

/* 8015a45c: the targeted missile, the callback launcher 80159aec installs.
 * Target is target_ship interpreted as signed; the other fields are as above.
 *
 * - The slot's scene entry list pulses at life (801516ec, mode 0). Target
 *   -1, or a target ship with flags_ec 0x8000, sets the height to 0 and
 *   runs the untargeted missile instead.
 * - Otherwise d = (target - position) >> 3 per axis; yaw error
 *   -ratan2(dx, dz) - angle_x and pitch error -ratan2(dy, SquareRoot0(dx^2 +
 *   dz^2)) - angle_y fold into -0x800..0x800 on the full word. The section
 *   walks to the position (8012ed50). angle_x and angle_y gain error >> 1
 *   for a type-zero owner (8013491c) and >> 3 otherwise, then fold
 *   (8014b6c0). Direction is (-sin x cos y >> 16, -sin y >> 4, cos x cos y
 *   >> 16) times speed_scale * 77, >> (physics_shift + 6) & 31, times
 *   256/351/500/600 for thrust control 0..3 (tripled while the speed flag
 *   is set) >> 8.
 * - Per axis velocity becomes v - (v >> 2) for v = velocity + direction,
 *   and the position moves by it. Below plane distance 2000 from the
 *   section's flagged face the position rises by ((200 - dist) * normal) >>
 *   13. Life drops by speed_scale (halfword).
 * - A target that is not the owner within eighth-scale distance 100
 *   (8014b614) reflects the missile when it has flags_ec 0x20000: target and
 *   owner swap, life durations[12] * 5 (halfword), direction and velocity
 *   -(v >> 1), angle_x negated. Otherwise, unless shielded (flags 0x4000 or
 *   flags_ec 0x10000), a target that is not type zero gains twice the normal
 *   of the face after its section's flagged face in velocity, its unsigned
 *   speed >> 5, roll +5000 and yaw bias (r' - 0x4000) >> 1 (80104a48); a
 *   type-zero target loses (v * 3) >> 2 of its velocity with roll 80104a74 %
 *   250 and yaw from 80104a1c. Damage 2 (801562b8) and the kill credit at
 *   energy 100 follow; life -1, the slot's unknown_04 clears and sample 1
 *   (gain 6400) plays at the position for both cameras.
 * - Otherwise the first unflagged section face the missile is on or behind
 *   (plane distance <= 0) ends it: life -2, the slot's unknown_04 clears,
 *   sample 4 (gain 8160) plays and nearby birds wake (800fa490).
 * - Otherwise, while life < durations[11] * 5 - 8, an id-4 event spawns
 *   at the position as for the untargeted trail, and while life <
 *   durations[11] * 5 - 32 a second one (vel >> 1) behind it. The mine
 *   hit (801542a0) then runs.
 *
 * Retail scans all fifteen ships, but only the target passes its index
 * test, and the fallback has already excluded a target with flags_ec 0x8000;
 * the native tests the target alone. The hit's target store rewrites the
 * same value and is dropped, as is the dead NULL test of the direction
 * pointer. The dispatcher's slot array (8015b2b8's second argument), which
 * the wall clear uses, is DAT_801d7344, the entries the hit clear uses.
 *
 * Arithmetic wraps. Aborts where retail reads undefined data: a slot
 * outside 0..91 (at the pulse), a target outside -1..14, a thrust control
 * outside 0..3 (retail's speed is then a stale register), a knocked target
 * without a section, and face or point indices outside the circuit. It
 * inherits the damage, kill-credit, bird-wake and mine-hit aborts, and the
 * fallback the untargeted missile's. */
void ship_targeted_missile_update(CallbackRecord *, const ShipWeapons *);
/* 80158388: aims a launched missile; the three launchers below call it once
 * the record holds the owner's section (as does 80159aec).
 * - The flagged face is the record section's first face with flag bit 0.
 *   801540d4 projects the owner's dir from its position onto it into
 *   dir. Retail's dir pad, the owner's word at +0x34, only reaches
 *   800ed8ac's unread origin pad, so it is 0 here.
 * - vel_x/vel_y/vel_z take the owner's velocity >> 6.
 * - Each direction axis is multiplied by speed_scale * 77 (the full word) >>
 *   ((physics_shift + 6) & 31), then by the speed 256, 426, 724 or 768 for
 *   thrust control 0..3 (tripled while the speed flag is set) >> 8.
 * - angle_x/y/z take the owner's angle[0..2].
 * - The hooks become 80158fa4 (ship_missile_update) and 801599c4, whose
 *   instructions match 8015b188's (ship_record_model_draw).
 * - A type-zero owner (8013491c) sets launch_heading[0..2] to its dir >> 6;
 *   otherwise they clear.
 * Retail's NULL test of the direction pointer (record + 0x0c) always passes
 * and is omitted. Arithmetic wraps. Aborts: an owner outside 0..14 (retail
 * reads past the 15 ship rows), a record without a section (retail reads its
 * face at address 0x34), a face scan leaving the circuit, and a thrust
 * control outside 0..3 (retail's speed is then a stale register). */
void ship_missile_aim(CallbackRecord *record, const ShipWeapons *weapons);
/* The slot claim each launcher inlines: scene_slot starts at first and
 * claims the first of the count scene entries from there whose unknown_04
 * halfword is not 1, setting it to 1. With all taken it ends at first +
 * count. The untargeted launchers claim 17..31 (ending at 32), 80159aec
 * 32..44 (ending at 45). */
void ship_missile_claim_slot(CallbackRecord *record, SceneNodeEntry *entries, int16_t first, unsigned count);
/* 801587a8, 801589c0 and 80158cbc: the missile launchers, a record's first
 * callback. Life drops by speed_scale as halfwords; while it stays positive
 * nothing else happens. Otherwise:
 * 1. 801587a8 alone clears the floor distance. Life becomes durations[11] * 5
 *    (halfword) and the record takes the owner's section.
 * 2. ship_missile_claim_slot(17, 15); a slot of 32 becomes -1 in 801587a8 and
 *    801589c0, while 80158cbc keeps it.
 * 3. ship_missile_aim.
 * 4. The position is the owner's plus dir >> 4 per axis. 801589c0 subtracts
 *    and 80158cbc adds (s >> 5) + (s >> 6) of the owner's unknown_38/3c/40
 *    vector s, and their velocity vel_x/vel_y/vel_z loses or gains s >> 7.
 * Arithmetic wraps. An owner outside 0..14 aborts (retail reads past the 15
 * ship rows); ship_missile_aim's aborts apply. */
void ship_missile_launch(CallbackRecord *record, const ShipWeapons *weapons);
void ship_missile_launch_minus(CallbackRecord *record, const ShipWeapons *weapons);
void ship_missile_launch_plus(CallbackRecord *record, const ShipWeapons *weapons);
/* 80159aec: the targeted-missile launcher, a record's first callback. While
 * life is 5 or more it drops by speed_scale (halfwords) and nothing else
 * happens. Otherwise:
 * 1. Life becomes durations[12] * 5 (halfword). A type-zero owner
 *    (8013491c) plays effect 10 (volume 150, pans 15, pitch 256, 80137dfc).
 * 2. The record takes the owner's section; ship_missile_claim_slot(32, 13).
 * 3. target_ship is the first of the owner's target[0..1] that is
 *    not -1, else -1.
 * 4. ship_missile_aim.
 * 5. The position is the owner's plus dir >> 4 per axis. For kind_data[0]
 *    0 it also gains (s >> 5) - (s >> 6) of the owner's unknown_38/3c/40
 *    vector s and the velocity vel_x/vel_y/vel_z gains s >> 6; for 1 it
 *    loses (s >> 5) + (s >> 6) and the velocity loses s >> 6.
 * 6. The hooks become 8015a45c (ship_targeted_missile_update) and 8015b188
 *    (ship_record_model_draw), and the target found in step 3 is consumed:
 *    that target byte becomes -1.
 * Before the aim retail projects the direction, scales it by speed_scale *
 * 77 >> (physics_shift + 6) and stores velocity >> 6; the aim recomputes
 * all of it from the same inputs (and the same GTE sequence), so that pass
 * is omitted. Arithmetic wraps. An owner outside 0..14 aborts (retail reads
 * past the 15 ship rows); ship_missile_aim's aborts apply. */
void ship_targeted_missile_launch(CallbackRecord *record, const ShipWeapons *weapons);
#endif
