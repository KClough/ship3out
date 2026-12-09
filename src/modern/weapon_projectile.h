/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_WEAPON_PROJECTILE_H
#define SHIP_MODERN_WEAPON_PROJECTILE_H
#include <stdint.h>
#include "callback.h"
#include "birds.h"
#include "racer_damage.h"
#include "track.h"
#include "view.h"
#include "wipe/gte.h"

/* Inputs of 80154e34 besides the record, reached through
 * `ShipWeapons.projectile` (weapon_dispatch.h). Racers, ships, energies, wrecks,
 * the racer count, phase, walk mode (801d1b80) and sound come from damage. */
typedef struct {
    const ShipDamage *damage;       /* 801562b8 */
    uint32_t *scores;               /* 8017c484, for 80104750 */
    uint8_t *tallies, *league;      /* 8018ad64, 8018ad88 */
    const Circuit *circuit;         /* DAT_801985d4 */
    ShipBirds *birds;             /* 800fa490 */
    Gte *gte;                       /* SquareRoot0 and the plane distances */
    /* racers[8019be44].camera, and racers[8018ae98].camera while 8018ae94
     * is set (otherwise NULL). */
    const ViewCamera *first, *second;
    int32_t random_a, random_b;     /* 80173a8c / 80173aec */
    int32_t speed_scale;            /* 80173af8 */
    int32_t physics_shift;          /* 80173afc */
    int32_t start, length;          /* 8017839c[10] / [7] (retail 10 / 15) */
    uint8_t *type8;                 /* pickup_type8_flag 80176328 */
} ShipProjectile;

/* 80154e34: the callback 801549f8 installs for the type-8 pickup's
 * track-following projectile. Life drops by speed_scale (halfword wrap).
 *
 * - While life > start * 5 (signed) and the owner is a type-zero racer, it
 *   sits at the owner's position plus dir >> 4, minus unknown_48 * f >> 12
 *   with f = ((life - start * 5) << 8) / ((length - start) * 5).
 * - Otherwise the first call takes the owner's section and its first flagged
 *   face, projects the launch (801540d4), scales it by speed_scale * 77 >>
 *   (physics_shift + 6) (shift taken mod 32) and starts from the owner's
 *   position with its velocity >> 6.
 * - Each step walks the section (8012ed50), damps velocity by 1/32, moves in
 *   x/z and rides the track: the height along the flagged faces of the
 *   section and the next one, less 300, then across the flagged face to its
 *   successor, less half that rise. angle_y becomes 0; life <= 0 clears the
 *   type-8 byte.
 * - The first other ship without flags_ec 0x8000 within ship_vector_magnitude
 *   300 of the quartered offset is hit: unless shielded (flags 0x4000 or
 *   flags_ec 0x10000) a type-zero racer loses 3/4 of its velocity and other
 *   racers their speed >> 5, with random roll and yaw. Damage 13 follows,
 *   and the kill credit when its energy is 100. Life -1, the type-8 byte
 *   clears, target_ship names the ship and sample 1/24/25 plays.
 * - Otherwise, unless the section has flags 2, the first unflagged section
 *   face the projectile is on or behind (plane distance <= 0) ends it: life
 *   -2, the type-8 byte clears, sample 4 plays and nearby birds wake.
 *
 * Retail also takes ratan2 of the first rise; its result is unused, its
 * SquareRoot0 repeats the length root (identical LZCS/LZCR) and it cannot
 * trap, so it is omitted. So is the 8011edf8 guard, which traps only for a
 * zero count and is passed 8.
 *
 * Aborts where retail traps or reads undefined data: a zero f divisor (or -1
 * with an INT32_MIN numerator), a zero edge length, an owner index outside
 * 0..14 where it is read, a section without next, and face or point indices
 * (including the flagged-face scans and the successor face) outside the
 * circuit. */
void ship_weapon_projectile_update(CallbackRecord *, const ShipWeapons *);
/* 801549f8: the type-8 projectile's launcher (8014ea88 installs it for
 * pickup 8 while the type-8 byte is clear).
 * - With the type-8 byte set nothing happens; otherwise it is set first, so
 *   later calls return here until the projectile clears it.
 * - An owner that is not a type-zero racer (8013491c) with a signed life of
 *   at least 5 counts down once by the low halfword of speed_scale.
 * - Otherwise life becomes the projectile duration (8017839c[7]) * 5, the
 *   record takes the owner's section, and the launch is projected (801540d4)
 *   from the ship's dir and position onto the section's first face with flag
 *   bit 1. Each axis is multiplied by the thrust-control speed (256, 351, 500,
 *   600; tripled with speed_flag) >> 8, then by speed_scale * 77 >>
 *   (physics_shift + 6) (shift mod 32), all wrapped 32-bit. vel_x/vel_y/vel_z
 *   take the ship's velocity >> 6, the floor distance and flags kind_data[0]
 *   become 0, the position is the ship's, and the hooks become 80154e34
 *   (ship_weapon_projectile_update) and the burst 80155e40
 *   (ship_effect_expanding_burst).
 * The thrust control comes from projectile->damage, the circuit, GTE, type-8
 * byte and physics_shift from the projectile; speed_scale, speed_flag and the
 * durations from `ShipWeapons`. The direction's pad word is 0: 801540d4 only
 * forwards it as 800ed8ac's unread origin pad. Retail's NULL test of the velocity pointer always passes.
 * Aborts: an owner outside 0..14 (retail's predicate reads past the 15
 * racers), and on the launch path an owner without a section, a scan leaving
 * the circuit's faces and a thrust control outside 0..3 (retail's speed is
 * then a stale register). */
void ship_weapon_projectile_launch(CallbackRecord *record, const ShipWeapons *weapons);
#endif
