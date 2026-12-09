/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_WEAPON_DRAIN_H
#define SHIP_MODERN_WEAPON_DRAIN_H
#include "callback.h"
#include "effects.h"
#include "lap_slot.h"
#include "racer_damage.h"
#include "ship_scan.h"
#include <stdint.h>

/* The drain weapon: its owner (the record's ship_index) takes energy from
 * the racer just ahead, the target in kind_data[0]. Inputs besides the
 * ships, racers, speed_scale, viewed ship, countdown condition and sound in
 * `ShipWeapons` (weapon_dispatch.h), reached through `ShipWeapons.drain`. */
typedef struct {
    const ShipListEntry *order;     /* DAT_801985e0, for 800e5358 */
    int16_t count;                  /* DAT_801973d0 */
    const LapSlot *lap_slots;       /* DAT_80194b98 */
    int16_t lap_length;             /* DAT_801cd9a0 */
    uint8_t *targeted;              /* DAT_801ea988, one byte per ship */
    /* 801562b8; also the racers' feedback lanes, the energy fractions
     * (801ea798) and energies (801ea75c) the drain moves, and the wrecks,
     * racer count and phase of the kill credit. */
    const ShipDamage *damage;
    uint32_t *scores;               /* 8017c484, for 80104750 */
    uint8_t *tallies, *league;      /* 8018ad64, 8018ad88 */
    ShipEffects *effects;           /* the notify's marker (80152878) */
    const ShipMarkerEffects *markers;
} ShipDrain;

/* The follow window shared by the launcher and the update: both ships'
 * section flags bit 0x10 agree and the other's lap-slot position is at most
 * 47 ahead or 3 behind self's, a negative difference adding lap_length. */

/* 80151f90: the drain's launcher. other = ship_neighbor_active(ships,
 * order, count, owner), which is never the owner and never has flags_ec bits
 * 0x18000, so retail's repeated self and flag tests are omitted. Without an
 * other in the follow window life becomes 0 and a type-zero owner (8013491c)
 * plays effect 20 (volume 128, pans 15/15, pitch 256). Otherwise:
 * - kind_data[0] takes other; a type-zero, mode-one owner (80134964) plays
 *   effect 16 (volume 100, pans 15/15, pitch 256);
 * - the hooks become 8015228c (ship_drain_update) and 8015ba80
 *   (ship_drain_draw);
 * - for such an owner, spatial row 9 starts in column owner != viewed with
 *   pitch 0x80 while other's flags_ec has 0x20000, else 0x100, pans 15/15,
 *   level 255 (incoming secondary volume 0, as for the status launchers);
 * - other's flags_ec gains 0x40000 and the owner's 0x80000.
 * Life is not written on that path. Reached ships have sections and lap
 * slots inside lap_slots. An owner or a found other outside 0..14 aborts:
 * retail reads past the 15 ships. */
void ship_drain_launch(CallbackRecord *record, const ShipWeapons *weapons);

/* 8015228c: the drain's callback. source is the owner, target kind_data[0].
 * 1. close: source and target differ, target's flags_ec lacks 0x10000 and
 *    target is in source's follow window.
 * 2. targeted[target] = 1, then targeted[source] = 0. While target's
 *    flags_ec has 0x20000 the two swap and the pair is written again.
 * 3. Life drops by speed_scale as halfwords. At a halfword life of 0 or
 *    less, or without target flags_ec 0x40000, source flags_ec 0x80000, or
 *    with target flags_ec 0x10000, the drain stops (below), and the next
 *    step still runs.
 * 4. While close, source's fraction is positive, target's energy is at most
 *    100 and target's flags lack 0x4000: target's feedback effect (0x8000,
 *    priority 1, payload 0xcc), source's fraction drops by 64 (floored at
 *    0) and target's rises by 64 (wrapping); each energy becomes its
 *    fraction >> 8 (source's first). Then damage id 0 (801562b8) for target,
 *    and target's energy at 100 credits the kill to source (80104750; its
 *    third argument, record kind, is ignored). Otherwise it stops.
 * Stopping: a type-zero, mode-one owner stops spatial row 9 (column owner
 * != viewed, pitch 0x100, pans 15/15, level -1); life becomes 0. When the
 * (possibly swapped) target is kind_data[0], target loses flags_ec
 * 0x40000, source 0x80000 and targeted[target] clears; otherwise source
 * loses 0x40000, target 0x80000 and targeted[source] clears.
 * Reached ships have sections and lap slots inside lap_slots. A source or
 * target outside 0..14 aborts: retail reads past the 15 ships. The
 * ship_damage and ship_kill_credit contracts apply. */
void ship_drain_update(CallbackRecord *record, const ShipWeapons *weapons);

/* 8015ba80: the drain's notify, the marker (80152878, ship_effect_marker)
 * over target kind_data[0] in mode 1. A target outside 0..14 aborts: retail
 * reads past the 15 ships and their phases and energies. */
void ship_drain_draw(CallbackRecord *record, const ShipWeapons *weapons);
#endif
