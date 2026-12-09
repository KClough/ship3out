/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_WEAPON_MINE_H
#define SHIP_MODERN_WEAPON_MINE_H
#include <stdint.h>
#include "callback.h"
#include "racer_damage.h"
#include "scene.h"
#include "view.h"
#include "wipe/gte.h"

/* Inputs of 80151c64 besides the record, reached through `ShipWeapons.mine`
 * (weapon_dispatch.h). Racers, ships, energies, wrecks,
 * the racer count, phase and sound come from damage. */
typedef struct {
    const ShipDamage *damage;       /* 801562b8 */
    uint32_t *scores;               /* 8017c484, for 80104750 */
    uint8_t *tallies, *league;      /* 8018ad64, 8018ad88 */
    SceneNodeEntry *entries;        /* DAT_801d7344, 92 entries */
    Gte *gte;                       /* 8014b614's SquareRoot0 */
    /* racers[8019be44].camera, and racers[8018ae98].camera while 8018ae94
     * is set (otherwise NULL). */
    const ViewCamera *first, *second;
    int32_t speed_scale;            /* 80173af8 */
} ShipMine;

/* 80151c64: a laid mine's callback (pickup 6, installed by 80151a84).
 * - Life drops by the low halfword of speed_scale (halfword wrap) and clamps
 *   at 0. At 0 its scene entry (record scene_slot) gets unknown_04 = 0 and
 *   nothing else happens.
 * - Otherwise angle_x advances 0x80 and the entry's node list shade-pulses
 *   (801516ec, phase life, mode 0).
 * - The first ship other than the owner without flags_ec 0x8000 whose
 *   quartered offset from the mine has ship_vector_magnitude below 100 is
 *   hit. Without flags 0x4000 or flags_ec 0x10000 it records target_ship = i
 *   (retail's extra life -1 store here precedes the unconditional one with
 *   nothing reading the record between) and is slowed: speed >> 3 for a racer that is not type zero (8013491c),
 *   otherwise velocity minus half on each axis. Then damage id 3 applies,
 *   energy 100 credits the kill to the owner (80104750), life becomes -1,
 *   the entry's unknown_04 becomes 0, and sample 1 at gain 6400 (24 at 8000
 *   while flags 0x4000 is set after the damage) plays at the mine for the
 *   first and any second camera. Retail's sound constant 40 and VECTOR pad
 *   (record pos_pad) are ignored by 80136d0c, and its kill-credit third
 *   argument by 80104750.
 * Aborts: a scene entry outside 0..91 where it is read (retail's later
 * `entry >= 0` test follows the pulse's read, so it always holds), and the
 * ship_damage and ship_kill_credit aborts (which cover the owner). The
 * entry's node must be a live object. */
void ship_mine_update(CallbackRecord *record, const ShipWeapons *weapons);
/* 80151a84: the laid mine's launcher (8014ea88 installs it for pickup 6).
 * - A life outside 1..4 only counts down: a positive life drops by the low
 *   halfword of speed_scale (halfword wrap).
 * - Otherwise the record takes its ship's section and claims the first scene
 *   entry 2..16 whose unknown_04 is not 1 (setting it to 1). With none free,
 *   scene_slot becomes -1 and life 0.
 * - It sits at the ship's position minus dir >> 4 with angle_x 0; a type-zero
 *   owner (8013491c) plays effect 9 at volume 255, pans 15 and pitch 0x100
 *   (mode 2, so the phase is unread); the hooks become 80151c64
 *   (ship_mine_update) and the pitch draw 8015b44c, and life becomes 350.
 * An owner outside 0..14 aborts on the launch path, where retail reads past
 * the 15 ships. */
void ship_mine_launch(CallbackRecord *record, const ShipWeapons *weapons);
#endif
