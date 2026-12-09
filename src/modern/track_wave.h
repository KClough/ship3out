/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_TRACK_WAVE_H
#define SHIP_MODERN_TRACK_WAVE_H
#include "callback.h"
#include "birds.h"
#include "effects.h"
#include "racer_damage.h"
#include "scene.h"
#include "track.h"
#include "view.h"
#include <stdbool.h>
#include <stdint.h>

/* 8014fa4c with its wrapper 8011ff10: the sparks a track wave throws off the
 * section it passes. A NULL section does nothing. Otherwise the first face at
 * or after section->face with flag bit 1 is found (one must exist, and the
 * face after it is read too). Four rounds i = 0..3 each draw (from random,
 * the 80104aa0 state) velocity x and z as (r & 4) - 2 with y 12, then spawn
 * two id-2 events (80140438) with a halfword fraction 2i + (r & 8) - 4 drawn
 * before each. ahead (the wave's flags bit 0x40) picks the edge: point 2
 * toward 1, then 1 toward 2; otherwise 3 toward 0, then 0 toward 3. Each
 * event's acceleration is (base - toward) >> 7 per axis on the flagged face
 * (+2 on y before the shift), its position base + fraction * (toward - base)
 * / 10 on the flagged face for the first event and the next face for the
 * second, all wrapped 32-bit with a truncating divide. Four more draws follow
 * per event: red (r & 0x40) + 0x40, green r & 8, blue r & 8 and size
 * (r & 3) + 4; the progress rate is 0x400. Retail passes the colour through
 * a three-byte stack array read as a word, so its top byte is uninitialised
 * stack; the native passes 0 there, as the id-2 consumers overwrite it with
 * the packet code before use. */
void ship_wave_spray(ShipEventStorage *events, uint32_t *random, const Circuit *circuit,
                     const Section *section, bool ahead);

/* Inputs of 801508cc besides the record, reached through `ShipWeapons.wave`
 * (weapon_dispatch.h). Racers, ships, energies, wrecks,
 * the racer count, walk mode, phase, setup byte 8 (thrust_control) and sound
 * come from damage. birds->random must be random: both are 80173a94. */
typedef struct {
    const ShipDamage *damage;       /* 801562b8 */
    uint32_t *scores;               /* 8017c484, for 80104750 */
    uint8_t *tallies, *league;      /* 8018ad64, 8018ad88 */
    Circuit *circuit;               /* DAT_801985d4: points and marks change */
    ShipBirds *birds;             /* 800fa490 */
    ShipParticleStorage *particles; /* 80140e70 */
    ShipEventStorage *events;       /* 801e1f14, for the spray */
    uint32_t *random;               /* 80173a94 */
    int32_t random_a, random_b;     /* 80173a8c / 80173aec: 80104a1c/74 */
    /* racers[8019be44].camera, and racers[8018ae98].camera while 8018ae94
     * is set (otherwise NULL). */
    const ViewCamera *first, *second;
    CallbackRecord *weapons;        /* the 30 weapon records */
    SceneNodeEntry *entries;        /* DAT_801d7344, 92 entries */
    uint8_t *reservation;           /* pickup_four_reservation */
    uint8_t *distance;              /* DAT_801ea840, the step accumulator */
    uint8_t speed_flag;             /* 801973a4: nonzero adds 4 to the index */
    int32_t speed_scale;            /* 80173af8 */
} ShipTrackWave;

/* 801508cc: the track wave's callback (installed by 80150578), with record
 * life `active`, wave rise steps, flags kind_data[0] (0x40 ahead, low two
 * bits a phase), section, position x/y/z and owner ship_index.
 * - distance (a byte) gains speed_increments[thrust_control + (speed_flag
 *   ? 4 : 0)] * speed_scale; the wave takes distance >> 4 steps, and
 *   distance keeps its low nibble at the end.
 * - Each step walks the section to the position (8012ed50, damage's walk
 *   mode), wakes birds there and keeps its next and prev. Every ship other
 *   than the owner on that section without flags_ec 0x8000 is hit: a racer
 *   that is not type zero (8013491c) gets speed, then each velocity axis,
 *   >> 2; a type-zero one gets angle[0] += peek & 0xff, angle[2] = wide &
 *   0xff, rate[0]/rate[2] = (peek/wide - 0x4000) >> 5 (80104a1c/80104a74)
 *   and velocity += unknown_48, wrapped. Then sample 1/6400 (24/8000 with
 *   flags 0x4000, 25/6400 with flags_ec 0x20000) at the ship for the first
 *   and second camera, a particle burst at the ship and its section,
 *   damage 12 (801562b8) and a kill credit for the owner at energy 100.
 * - Every live (life > 0) weapon record on the section of type 6 (life -1,
 *   its scene_slot freed) or type 4 (reservation cleared, life
 *   -1, entry 0 freed) plays 1/6400 at its position. Type-10 records are
 *   counted on the first step.
 * - The section is raised height times (8014f704) and sprays. Marks within
 *   80 sections ahead, with 20 sections of each flags-8 branch while the
 *   main section is marked, step down (8014f814); past 40 sections each
 *   marked one steps down twice. The same follows behind with flags-4
 *   branches. Type-zero racers below racer_count whose ship's section is
 *   marked flatten it, its next and its prev (8014f920).
 * - The phase becomes (flags + 1) & 3, keeping 0x40 (retail's 0xbf mask
 *   before % 4 is dropped: only the low two bits reach the result). Ahead, the
 *   position becomes the kept next's, or next->next's when the owner is on
 *   next, its prev or that one's prev; then, from the kept next, while the
 *   walked section is marked the position becomes its next's and the walk
 *   moves to its next. Behind mirrors that with prev, except that the marked
 *   walk still moves to next (retail), taking each walked section's prev
 *   position.
 * - Height rises to 8 while life >= 9 and falls to 0 below.
 * Life then drops by speed_scale (halfword wrap). At or below 0 it is 0, 80
 * sections behind (30 of each flags-4 branch) and then ahead (flags-8) are
 * flattened, and with exactly one type-10 record counted every circuit
 * section is too. With no steps nothing is counted.
 * Retail's searches for the flagged faces of the section and its next, and
 * the next position it computes, are never used. "No branch" is NULL
 * (retail -1); next and prev links are always set in loaded circuits.
 * Aborts: a speed index outside the 12-byte table, the owner or a racer's
 * ship_index outside 0..14 where read, a racer index past 14, a racer ship
 * without a section, a freed scene entry outside 0..91, a marked walk that
 * examines more sections than section_count (retail never ends), and the
 * damage, kill-credit and bird-wake aborts. */
void ship_track_wave_update(CallbackRecord *record, const ShipWeapons *weapons);
/* 80150578: the track wave's launcher (8014ea88 installs it for pickup 10).
 * - An owner that is not a type-zero racer (8013491c) with a signed life of
 *   at least 5 only counts down by the low halfword of speed_scale (halfword
 *   wrap).
 * - Otherwise life becomes the wave duration (8017839c[8]) * 5, the record
 *   takes the owner's section, its rise steps become 0 and its hooks
 *   80150578's wave (ship_track_wave_update) and the empty notify 8015b444
 *   (ship_weapon_idle). With the section-to-next offset dotted with the
 *   ship's dir (wrapped 32-bit) non-negative, flags kind_data[0] become 0x40
 *   and the position next->next's; otherwise 0 and prev->prev's. The step
 *   accumulator (DAT_801ea840) clears.
 * Retail also scans from the section's face to its first face with flag bit
 * 1 and discards the result; the native keeps the scan as a bound check.
 * Aborts: an owner outside 0..14 (retail's predicate reads past the 15
 * racers), and on the launch path an owner without a section, a scan leaving
 * the circuit's faces, and a NULL next, next->next, prev or prev->prev where
 * read. */
void ship_track_wave_launch(CallbackRecord *record, const ShipWeapons *weapons);
#endif
