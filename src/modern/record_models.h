#ifndef SHIP_MODERN_RECORD_MODELS_H
#define SHIP_MODERN_RECORD_MODELS_H
#include "game_renderer.h"
#include "callback.h"
#include "position_state.h"
#include "scene.h"
#include "ship.h"
#include "quad_texture.h"
#include <stddef.h>

/* Notify hooks that place one scene entry's model and queue it in mode 0
 * through ship_model_queue_push. They are typed weapon-record hooks reading
 * the renderer, the model queue and the 92 scene entries (DAT_801d7344, the
 * notify dispatcher 8015b338's second argument) from `ShipWeapons`
 * (weapon_dispatch.h). Positions go through ship_view_position and rotations
 * through ship_effect_rotation on the entry's transform; both set its +0x40
 * flag. An entry index outside 0..91 aborts: retail reads past the table.
 * Entries reached must hold loaded nodes, as in retail. */

/* 8015b188, and the identical 801599c4: a negative record scene_slot does
 * nothing; otherwise that entry takes the record's x/y/z, then its
 * angle_x/y/z. */
void ship_record_model_draw(CallbackRecord *record, const ShipWeapons *weapons);
/* 8015b44c: as 8015b188, but the rotation is (angle_x, 0, 0) and comes
 * before the position. Retail first copies the colour DAT_8016eae4 into
 * stack bytes nothing reads. */
void ship_record_model_pitch_draw(CallbackRecord *record, const ShipWeapons *weapons);
/* 8015b904: entry 0 takes the record's x/y/z, then the rotation
 * (angle_x, angle_y, 0); scene_slot is not read. */
void ship_record_model_first_draw(CallbackRecord *record, const ShipWeapons *weapons);
/* 8015b9d0, installed by 8014d964: entry 1 takes the gate's centre
 * grid[4] (`ShipWeapons.gate_hazard->gate`, 801e9818) as its position and is
 * queued; the record is not read. */
void ship_gate_hazard_draw(CallbackRecord *record, const ShipWeapons *weapons);

/* The racer clone hooks read ships, entries, game, queue, timers5/timers11
 * (through their low halfwords), control, stamp_base, animate_base, the
 * textures and viewed_ship from `ShipWeapons` (weapon_dispatch.h).
 * 80153400 (8015300c installs it for entry 76 + ship): the record's entry
 * takes x/y/z and its ship's angles. It is queued when timer5 is 0 or control
 * bit 2 is clear, ship_model_texture_stamp(entry, (s16)timer11, control,
 * stamp_base) returns nonzero, and the ship lacks flag 4 or is not the viewed
 * ship; the tests stop at the first failure. */
void ship_racer_clone_stamp_draw(CallbackRecord *record, const ShipWeapons *weapons);
/* 80153a68 (801535e4 installs it for entry 53 + ship): x/y/z and the ship's
 * angles, then ship_material_animate(entry, (s16)timer5, control as the
 * clock, animate_base), which always returns 1. It is queued when the ship
 * lacks flag 4 or is not the viewed ship. Both hooks abort for a record ship
 * past 14 (retail reads past the ships and timers) and inherit the stamp's
 * and the animation's texture contracts. */
void ship_racer_clone_animate_draw(CallbackRecord *record, const ShipWeapons *weapons);
#endif
