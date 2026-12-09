/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_PICKUP_INSTALL_H
#define SHIP_MODERN_PICKUP_INSTALL_H
#include "input_state.h"
#include "ship.h"
#include "weapon_dispatch.h"
#include <stdint.h>

/* Inputs of the pickup installer 8014ea88. `weapons` supplies the 30 records
 * (retail's second argument, DAT_801d4b08 from its callers), the ships
 * (DAT_801d7038) for the boost, the racers (DAT_801910e0), sound, spatial and
 * the pickup durations (8017839c). */
typedef struct {
    const ShipWeapons *weapons;
    const uint8_t *type8_taken;  /* pickup_type8_flag 80176328 */
    void (*autopilot)();         /* 800e2d00, the caller-bound native AI handler */
} ShipPickupInstall;

/* 8014ea88: uses `pickup` on the first record whose active halfword is 0.
 * With no free record nothing happens. Records take the callback below, no
 * notify, the life shown, ship_index = (uint8_t)index and the pickup kind
 * (the pickup unless stated); `ship->pickup` clears. A life of d[k] * 5 is
 * the wrapped product narrowed to a halfword. "Type zero" is
 * ship_racer_type_zero (8013491c) and "mode one"
 * ship_racer_type_zero_mode_one (80134964) on index; effects play through
 * 80137dfc with pans 15/15 and pitch 256.
 * - 1: no record is written; unknown_152 = d[0] * 5, the handler becomes
 *   `autopilot`, ships[index] is boosted (800e5480), and mode one plays
 *   effect 0x1a (volume 255).
 * - 2: 8015baa4, d[1] * 5; 3: 80151f90, d[2] * 5; 4: 8014c214, d[3] * 5;
 *   5: 801535e4, d[5] * 5; 9: 8015bc98 (ship_weapon_idle, its twin), 600;
 *   10: 80150578, 6; 11: 8015300c, d[9] * 5; 12: 8015bc7c, 0.
 *   3 and 10 play effect 0x11 (volume 255) for type zero; 2, 5, 11 and 12
 *   play effect 0x1a (volume 255) for mode one.
 * - 8: when *type8_taken is nonzero nothing happens (the pickup stays);
 *   otherwise 801549f8, 6, and effect 0x12 (volume 200) plays.
 * - 13, 14, 15: 801587a8, 801589c0, 80158cbc, kind 13, life 1 for type zero
 *   or 6 otherwise; type zero plays effect 10 (volume 150). Its only retail
 *   caller, 8015b3cc, turns 13 into 14 and 15, so 13 needs a direct call.
 * - 6: each free record in turn takes 80151a84 with life 12, 24, ... until
 *   one reaches 60, when the pickup clears.
 * - 7: the first two free records take 80159aec with kind_data[0] 0 and 1
 *   and lives 1 and 17; a third free record clears the pickup.
 * Cases 6 and 7 keep the pickup when free records run out first.
 * - Any other pickup clears `ship->pickup`. Retail keeps scanning, but each
 *   later free record only repeats that store, so the native stops.
 * Every effect is mode 2 (ship_sound_effect_play), which never reads the
 * phase. An index above 14 where a predicate reads it, or outside 0..14 for
 * the boost, aborts: callers pass a ship index, and retail would read past
 * the 15 racers or ships. A negative index reads no racer (both predicates
 * are false). */
void ship_pickup_install(Ship *ship, int32_t index, uint8_t pickup, const ShipPickupInstall *in);
/* 8015b3cc: pickup 13 installs 14 then 15; any other pickup installs
 * itself. */
void ship_pickup_fire(Ship *ship, int32_t index, uint8_t pickup, const ShipPickupInstall *in);

/* 8014bddc: cancels the first record (of 30) with a positive life,
 * ship_index == index and a cancellable kind; its life becomes
 * 0. Where "mode one" holds for index, a spatial stop
 * (8013670c, level -1, column index != viewed) follows:
 * - 2: ships[index].flags_ec loses 0x10000, stop row 8;
 * - 3: stop row 9, then targeted[t] (DAT_801ea988, from `drain`) becomes 0,
 *   ships[t].flags_ec loses 0x40000 and ships[index].flags_ec 0x80000, with
 *   t = kind_data[0];
 * - 5: ships[index].flags lose 0x4000, stop row 5;
 * - 9: no other effect;
 * - 11: ships[index].flags_ec loses 0x20000, stop row 11.
 * Other kinds are skipped. After a cancel, effect 20 (volume 128, pans 15/15,
 * pitch 256) plays unless ships[index].flags_ec has 0x8000. Returns 1 after
 * a cancel, else 0. Retail's ships come from its third argument, except in
 * case 3 from DAT_801d7038; every retail caller passes DAT_801d7038, so
 * `weapons->ships` serves both. A cancel with index or t outside 0..14
 * aborts: retail would index past the 15 ships. Shipped records hold ship
 * indices there; an index outside 0..255 matches no record. */
int32_t ship_pickup_cancel(int32_t index, const ShipWeapons *weapons);

/* Inputs of the player's pickup buttons 8011c3a4 and 8011c4a8 beyond the
 * installer's. The redraw (80156f74) state is random (DAT_80173a98),
 * four_reserved (pickup_four_reservation), four_blocked (DAT_8018ae94) and
 * the installer's type-8 byte, read when the redraw starts. redraw is the
 * profile byte DAT_8018ae3d. */
typedef struct {
    ShipPickupInstall install;
    int32_t *random;
    uint8_t *four_reserved;
    int32_t four_blocked;
    uint8_t redraw;
} ShipPickupButtons;

/* 8011c3a4: fires when control word 4 has 0x2000 and the ship holds a
 * pickup, or when word 0 has 0x2000 and the pickup is 15. Word 4 is read
 * once; word 0 once, or again when word 4 has 0x2000 and no pickup is held.
 * pickup_trigger_down_held records D-pad Down (0x40) in the last word 0 read,
 * even if firing is blocked. A ship whose flags lack 0x4000 and whose flags_ec
 * lack 0x30000 fires its pickup (8015b3cc), then redraws ships[index] (80156f74)
 * when redraw is set. Otherwise a racer at ship->ship_index that is not type zero mode zero
 * (80134ad8) plays effect 6 (volume 255, pans 15/15, pitch 256). The redraw
 * with index outside 0..14, or a predicate with ship_index above 14, aborts:
 * retail would read past the 15 ships or racers. The caller's random state
 * must reach a pickup other than last_rolled_pickup (see ship_pickup_draw). */
void ship_pickup_trigger(Ship *ship, int32_t index, const volatile ControlState *control,
                         const ShipPickupButtons *in);
/* 8011c4a8: with control word 4 bit 0x8000 (read once), when
 * ship_pickup_cancel(index) cancels nothing and the ship holds a pickup, the
 * pickup is dropped: pickup 4 clears *four_reserved, a racer at
 * ship->ship_index that is not type zero mode zero plays effect 20 (volume
 * 128), and the pickup becomes 0. Then redraw, when set, redraws
 * ships[index] either way. Aborts as ship_pickup_trigger. */
void ship_pickup_discard(Ship *ship, int32_t index, const volatile ControlState *control,
                         const ShipPickupButtons *in);
#endif
