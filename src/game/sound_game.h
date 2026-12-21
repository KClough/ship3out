/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SOUND_GAME_H
#define SHIP_GAME_SOUND_GAME_H
#include "sound_effects.h"
#include "effects.h"
#include "callback.h"
#include "ship_control.h"
#include "types/section_marker.h"
#include "track.h"
#include "wipe/gte.h"
#include "sound_geometry.h"
#include "lap_slot.h"
#include "racer.h"
#include "scene.h"
#include "ship.h"
#include "ship_scan.h"
#include "motion_step.h"
#include <stdint.h>

/* Game rules that end in real sound playback (sound_effects.h,
 * sound_geometry.h). Every effect they start uses mode 2, which never
 * consumes the live phase, so none takes a ShipSoundPhase. */

/* 8014c0fc: the low byte of pickup selects effect 0x1c..0x2a (volume 255,
 * pans 15/15, pitch 256) for pickups 1..8, 10, 11 and 13; any other byte
 * plays nothing. */
void ship_pickup_sound(ShipSoundState *sound, const ShipSoundSpatial *spatial, uint32_t pickup);

/* 801542a0: the first of the 30 others (DAT_801d4b08) of type 6 with
 * positive life whose quartered offset from weapon (each wrapped difference
 * shifted arithmetically by 2) has ship_sound_distance below 120 is hit: its
 * life becomes 0, weapon's life -2 and both scene entries' unknown_04
 * (DAT_801d7344, retail ignores its third argument) 0. Sample 4 then plays at
 * weapon's position (pitch 0, gain 8160) for first, the first selected
 * racer's camera (DAT_8019be44), and for second when non-NULL (the
 * DAT_8018ae98 camera while DAT_8018ae94 is set). weapon may be one of the
 * others. A hit slot outside 0..91 aborts: retail writes past the 92
 * entries. Records are callback records: life `active` and kind,
 * scene_slot, position x/y/z (pos_pad is the sound vector's pad). */
void ship_weapon_mine_hit(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                          CallbackRecord *weapon, CallbackRecord others[30], SceneNodeEntry entries[92],
                          const ViewCamera *first, const ViewCamera *second);

/* Both targeting passes return true on a new assignment. A null sound
 * refreshes eligibility without repeating the PAL tick's notification. */
/* 80152e10: ships are the 15 rows of DAT_801d7038 (retail reads them through
 * both its argument and the global; its only caller passes the global).
 * other = ship_neighbor_active(ships, order, count, index) (DAT_801985e0,
 * DAT_801973d0), which is never index and never has flags_ec bits 0x18000,
 * so retail's repeated self and flag tests are omitted. index follows a
 * found other that shares section flag 0x10 with index and whose
 * lap_slots (DAT_80194b98) position is at most 47 ahead or 3 behind, a
 * negative difference adding lap_length (DAT_801cd9a0). Otherwise
 * target[0] becomes -1. A followed other that is not targeted (DAT_801ea988)
 * and differs from target[0] becomes target[0];
 * then effect 16 (volume 100, pans 15/15, pitch 256) plays when
 * ship_racer_type_zero_mode_one(racers, index) (DAT_801910e0). lap_slots
 * covers every reached ship's lap_slot. index or a found other outside 0..14
 * aborts: retail reads past the fifteen ships. */
bool ship_target_acquire(ShipSoundState *sound, const ShipSoundSpatial *spatial, Ship ships[15],
                         const ShipListEntry *order, int16_t count, const Racer *racers,
                         const LapSlot *lap_slots, int16_t lap_length,
                         const uint8_t targeted[15], int32_t index);

/* 8014f378, including its 8014f01c path when ship flags bit 3 is clear:
 * refresh both target bytes. Report only new assignments; a later
 * substep with no acquisition leaves the previous signal intact.
 * Stale targets clear on
 * a track-side change, flags_ec 0x10000, or the path's lap-distance limit.
 * Empty slots search forward with 800e5358 when bit 3 is set and backward with
 * 800e5144 otherwise, then reuse the last found target when necessary. Every
 * assignment plays effect 16 for a type-zero, mode-one racer. An index or
 * reached target outside 0..14 aborts rather than indexing past native rows. */
bool ship_missile_lock_on_refresh(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                                  Ship ships[15], const ShipListEntry *order, int16_t count,
                                  const Racer *racers, const LapSlot *lap_slots, int16_t lap_length,
                                  uint8_t acquired[2], int32_t index);

typedef struct {
    unsigned face;
    uint16_t value;
} ShipPickupPulse;

/* 80153c1c state: faces of the circuit (DAT_801985d4), racers DAT_801910e0,
 * roll the 80154660 state (its random also drives 801548dc), phase
 * DAT_80194b90, speed_scale (80173af8), speed_class DAT_801910cc and
 * challenge_kind the ChallengeResult kind byte DAT_8018ad40. */
typedef struct {
    ShipSoundState *sound;
    const ShipSoundSpatial *spatial;
    Gte *gte;
    TrackFace *faces;
    Racer *racers;
    const ShipPickupRoll *roll;
    int32_t phase, speed_scale;
    uint16_t speed_class;
    uint8_t challenge_kind;
    /* PAL 2X-8X: the update's share. Phase 0 is the full PAL pass; later
     * phases test collection and count blocks only. collected holds each
     * pad's collection phase (count entries), with SHIP_PICKUP_PAD_HELD
     * while the block keeps it dark. */
    ShipMotionStep step;
    uint8_t *collected;
    ShipPickupPulse *pulses; /* Optional per-pad output in authored order. */
} ShipPickupPads;
enum { SHIP_PICKUP_PAD_HELD = 0x80 };
/* 80153c1c: nothing in phase 8 with challenge kind 2. Otherwise the GTE far
 * colour becomes (229, 200, 0) << 4 and each of the count pad records
 * (DAT_801d74b4) colours a face: the first face from its section's face
 * with flag bit 0, or the one after it unless pad flag 2 (boost pad) is set.
 * Pad flag 4 selects kind 0 (251, 5, 163), otherwise kind 1 (0, 163, 129).
 * Each of ships 0..11 on the pad's section, without flags_ec 0x8000, whose
 * flags bit 0x20 matches the boost flag collects a pad whose unknown_08 is
 * not negative and whose unknown_0c bit is clear: a type-zero racer
 * (8013491c) without a pickup rolls with ship_pickup_roll, and a type-zero
 * mode-one racer (80134964) then gets unknown_398 = 31 and its pickup sound;
 * another racer rolls with ship_pickup_roll_ai. Collection sets unknown_08 to
 * -12 * speed_scale and the ship's unknown_0c bit, both wrapping. An unblocked
 * pad then depth-cues the face colour by |rsin(angle)| (GTE DPCS, all four
 * retail's store of the code byte rewrites the loaded value); a blocked one turns grey (63) and adds speed_scale to
 * unknown_08. Bytes 4..6 copy bytes 0..2 and angle advances 0x80. Shipped
 * face runs reach a flagged face and its successor; ship_pickup_roll and
 * ship_pickup_roll_ai aborts apply. With step.count > 1 a block counts
 * once per update, in the phase it was collected in, and the pad stays
 * dark until that phase after the count reaches 0, twelve updates after
 * the collection; phases after 0 leave the face colours and angle to the
 * next update. Returns the number of emitted pulse samples. */
unsigned ship_pickup_pads(const ShipPickupPads *pads, Ship ships[12], SectionMarker *records,
                      int32_t count);
/* The timed-status countdown shared by 8015bb58, 801531b4 and 80153780. Life
 * drops by the low halfword of speed_scale (halfword wrap). Dropping below
 * 0x33 (life < 0x33 <= life + speed_scale, the sum wrapping in words) plays
 * effect 0x1e (volume 255, pans 15/15, pitch 256) for a type-zero, mode-one
 * owner (80134964). At life <= 0 life becomes 0 and, for such an owner,
 * spatial row `row` stops in column owner != viewed (8019be44); the result is
 * then nonzero and the caller clears its status flag (disjoint state, so the
 * order against the stop is unobservable). An owner outside 0..14 aborts
 * where a predicate reads it. */
int ship_status_countdown(CallbackRecord *record, const Racer *racers, int32_t speed_scale,
                          int32_t viewed, ShipSoundState *sound, ShipSoundSpatial *spatial,
                          unsigned row);
/* The three status hooks below read ships, racers, speed_scale, viewed, sound
 * and spatial (and the pickup ones timers5/timers11) from `ShipWeapons`
 * (weapon_dispatch.h). */
/* 8015bb58: the shield (pickup 2) record's callback, installed by 8015baa4:
 * the countdown on row 8; expiry clears the owner's flags_ec 0x10000. An
 * owner outside 0..14 aborts where it is read. */
void ship_shield_update(CallbackRecord *record, const ShipWeapons *weapons);
/* 801531b4: the pickup-11 record's callback, installed by 8015300c: the
 * countdown on row 11, whose expiry clears the owner's flags_ec 0x20000
 * (retail tests the bit first; clearing a clear bit is the same store).
 * Then both damage timers (timers11, timers5) drop by 8, clamped at 0 when
 * positive, and the record takes the owner's position. An owner outside
 * 0..14 aborts. */
void ship_pickup11_status_update(CallbackRecord *record, const ShipWeapons *weapons);
/* 80153780: the pickup-5 record's callback, installed by 801535e4: both
 * damage timers drop by 4 (as above), the record takes the owner's position,
 * plus dir >> 6 on each axis while the ship's flags bit 4 is set, then the
 * countdown on row 5, whose expiry clears the ship's flags 0x4000. An owner
 * outside 0..14 aborts. */
void ship_pickup5_status_update(CallbackRecord *record, const ShipWeapons *weapons);

/* Status launchers, the first callbacks 8014ea88 installs. Each first asks
 * the type-zero, mode-one predicate (80134964) about the owner and for such
 * an owner starts spatial row `row` in column owner != viewed (8019be44):
 * ship_sound_spatial_update(row, column, pitch 0x100, 15, 15, level 255,
 * countdown). Its incoming secondary volume is 0: retail passes a
 * caller register that only slots started with mode bit 8 plus bit 2 or 4
 * consume, and no game caller starts one. An owner outside 0..14 aborts at
 * the predicate, which retail reads past the 15 racers. */
/* 8015baa4: row 8; the owner's flags_ec gains 0x10000; callback 8015bb58
 * (ship_shield_update), notify NULL. */
void ship_shield_launch(CallbackRecord *record, const ShipWeapons *weapons);
/* 8015300c: row 11; the owner's flags_ec gains 0x20000; callback 801531b4
 * (ship_pickup11_status_update), notify 80153400 (ship_racer_clone_stamp_draw);
 * timers11 then timers5 of the owner become 0; the record takes the ship's
 * section, scene entry 76 + owner and the ship's position. */
void ship_pickup11_launch(CallbackRecord *record, const ShipWeapons *weapons);
/* 801535e4: row 5; timers11 then timers5 of the owner become 0; the record
 * takes the ship's section; the ship's flags gain 0x4000; scene entry 53 +
 * owner and the ship's position; callback 80153780
 * (ship_pickup5_status_update), notify 80153a68
 * (ship_racer_clone_animate_draw). */
void ship_pickup5_launch(CallbackRecord *record, const ShipWeapons *weapons);
#endif
