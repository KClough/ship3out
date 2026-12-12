/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SHIP_CONTROL_H
#define SHIP_MODERN_SHIP_CONTROL_H
#include "challenge_result.h"
#include "motion_step.h"
#include "input_state.h"
#include "racer.h"
#include "scene.h"
#include "ship.h"
#include "callback.h"
#include "wipe/gte.h"
#include <stdint.h>
/* 8015b5d8: *state = (state>>1 arithmetic) ^ (state<<3 wrapped); returns the
 * new state's low fifteen bits. */
int32_t ship_random_next(int32_t *state);
/* 80156f74 state: random is DAT_80173a98, four_reserved pickup_four_reservation,
 * type8_taken pickup_type8_flag and four_blocked DAT_8018ae94. */
typedef struct {
    int32_t *random;
    uint8_t *four_reserved;
    uint8_t type8_taken;
    int32_t four_blocked;
} ShipPickupDraw;
/* 80156f74: redraws (next%11 as a signed halfword) until the pickup differs
 * from last_rolled_pickup, then stores it in both pickup and last_rolled_pickup.
 * Draw 0 gives 4 and increments the byte reservation when it and four_blocked are
 * zero, otherwise 5; draw 8 gives 8 only when type8_taken is zero, otherwise
 * 7; 9 gives 13 and 10 gives 11. A reservation taken by a rejected draw
 * survives. The caller's RNG state must reach a different pickup. */
void ship_pickup_draw(Ship *ships, int32_t index, const ShipPickupDraw *);
/* 80154484: pickup roll thresholds DAT_801ea9dc, the running sums of eight
 * byte weights per kind row. Phase (DAT_80194b90) 7 selects profile
 * control (DAT_801d1b7c[8]); phase 8 selects slot+4/+12/+20 (as a byte) for
 * challenge (DAT_8018ad40) kinds 0/1/3, other kinds none. *profile
 * (DAT_801ea984) keeps the selection. A nonzero profile sums
 * challenge_pickup_weight_profiles (retail 801783ec); zero sums the speed
 * class's pickup_enabled rows at the signed control. Profiles past 28 or a
 * summed control outside 0..3 abort. */
void ship_pickup_weights(int16_t thresholds[2][8], uint8_t *profile, int32_t phase, uint8_t control,
                         const ChallengeResult *challenge, const uint8_t profiles[29][2][8],
                         const uint8_t enabled[2][4][8]);
/* 80154660 state: random DAT_80173a98, four_reserved pickup_four_reservation,
 * type8_taken pickup_type8_flag, four_first DAT_801973a4, control the signed
 * DAT_801d1b7c[8], thresholds DAT_801ea9dc and enabled the speed class's
 * pickup_enabled (DAT_801d7458). */
typedef struct {
    int32_t *random;
    uint8_t *four_reserved;
    uint8_t type8_taken, four_first;
    int8_t control;
    const int16_t (*thresholds)[8];
    const uint8_t (*enabled)[4][8];
} ShipPickupRoll;
/* 80154660: a ship already holding a pickup is untouched. Otherwise each
 * draw is next % thresholds[kind][7] as a signed halfword; the first enabled
 * slot whose threshold exceeds it maps (kind 1) to 1 (4 with four_first),
 * 2, 3, 4, 5, 11, 12 or nothing, or (kind 0) to 6, 7, 8 (13 once type8 is
 * taken), 9, 10, 13, 3 or 4. A reserved 4 counts as nothing. Draws repeat
 * until a pickup differs from last_rolled_pickup; a 4 then takes the reservation,
 * and pickup and last_rolled_pickup store it. Kinds other than 0/1, a control
 * outside 0..3 or a zero range (retail's divide trap) abort. The caller's
 * RNG state and tables must reach a different pickup. */
void ship_pickup_roll(Ship *ships, int32_t index, int32_t kind, const ShipPickupRoll *);
/* 801548dc: non-player pickup roll. Each draw is next % (signed halfword
 * 10 - speed_class (DAT_801910cc)); draws 0..6 give 13, 6, 7, 11, 5, 13, 7,
 * repeating while last_rolled_pickup equals the pickup, and any other draw ends
 * with nothing (retail's intermediate 13 store is replaced). Pickup and
 * last_rolled_pickup then store the result. Speed class 10 (retail's divide
 * trap) aborts. The caller's RNG state must reach a different pickup. */
void ship_pickup_roll_ai(Ship *ships, int32_t index, int32_t *random, uint16_t speed_class);
/* 8015b88c: clears life (active) and kind of the 30 weapon
 * records (DAT_801d4b08; upstream's Weapon view of the same CallbackRecord
 * storage), the unknown_04 visibility of scene entries 0..91 (DAT_801d7344,
 * upstream's WeaponSlot view), the pickup four reservation
 * (pickup_four_reservation) and the 15 targeted flags (DAT_801ea988). */
void ship_weapons_reset(CallbackRecord weapons[30], SceneNodeEntry entries[92], uint8_t *four_reserved,
                        uint8_t targeted[15]);
/* 8015b564: flatten every section in ascending order, then perform the full
 * weapon reset above, even when section_count is nonpositive. Positive marks
 * require the flagged face/point owners described in circuit_ops.h. */
void ship_track_weapons_reset(Circuit *circuit, CallbackRecord weapons[30],
                               SceneNodeEntry entries[92], uint8_t *four_reserved,
                               uint8_t targeted[15]);
/* 8015bca0: exact 0/1 membership in weapon kinds {1,2,3,9,10};
 * neither life nor other fields participate. index must select an existing
 * weapon record. */
uint32_t ship_weapon_type_flag(int32_t index, const CallbackRecord *weapons);
/* 8011c2dc: button 0x800 raises unknown_12e by 0x26, otherwise a positive
 * value falls by 0x26; 0x400 does the same for unknown_130. Halfword wraps,
 * then each clamps to [0,0x100]. Native pressure sets the target within
 * that range, using the same ramp; a digital press takes precedence. */
void ship_airbrakes(Ship *ship, const volatile uint32_t *buttons);
/* Keep live pressure on the ship. Return the effective pressure for drag
 * and yaw, accounting for PAL ramping the brakes before applying force. */
ShipBrakePressure ship_airbrakes_step(Ship *, const volatile uint32_t *buttons, uint16_t airbrakes, ShipMotionStep);
/* 8011a938: a non-mode-zero racer (80134ad8 false for ship->ship_index) with
 * timer 0x14c seeds *countdown (DAT_80175cd4) with 0x14c. A positive timer
 * decreases by speed_scale (wrapped), otherwise it becomes zero; a
 * non-mode-zero racer then decrements *countdown. */
void ship_start_countdown(Ship *ship, const Racer *racers, int32_t speed_scale, int32_t *countdown);
/* 800e5470: clears three words. */
void ship_vector_zero(int32_t vector[3]);
/* 800e5468: retail's per-racer AI setup is empty; scene setup still calls it. */
void ship_ai_setup(void);
/* 800e5088: AI start hover. last_section = section; at timer 0x14c, phase0
 * takes pos.vy and wander[index] clears. pos.vy = phase0 + rsin((timer>>1) *
 * (3*index+80))>>7, then timer -= speed_scale, all wrapped. A nonpositive
 * timer installs next, the caller-bound native AI handler (retail 800e2d00). */
void ship_ai_hover(Ship *ships, int32_t index, int32_t *wander, int32_t speed_scale,
                   void (*next)());
/* 80118f24/80118f4c/80118f94: startup lighting through the bound SDK GTE:
 * back color (0,0,255), then identity color and light matrices. */
void ship_light_back_color(void);
void ship_light_color_identity(void);
void ship_light_matrix_identity(void);
/* Inputs of the off-track rescue handler 800ef810. */
typedef struct {
    Racer *racers;              /* 801910e0: target and target_section */
    Gte *gte;                   /* 80118fdc, 8014b614 */
    int32_t speed_scale;        /* 80173af8 */
    int32_t physics_shift;      /* 80173afc */
    int32_t viewed;             /* 8019be44: the racer 8014ac54 clears */
    void (*player)();           /* 80119d50, the caller-bound native player handler */
    /* PAL 2X-8X: the update's share for a substepped player; count 0 or 1
     * is retail. Thrust, position and the turns split over the steps and
     * arrival is tested every step. */
    ShipMotionStep step;
} ShipTrackReturn;
/* 800ef810: ships[index]'s handler while it is carried back to the track.
 * 800f04e8 installs it with timer 500 and flags bit 1. In order:
 * - flags |= 0x10; control flags (read once, then byte 0x0d) set thrust:
 *   with bit 2, limit = min(unknown_136, unknown_136 * byte / 200); a
 *   nonzero byte steps thrust toward limit by at most 19 (above limit it
 *   falls by 19); a zero byte drops thrust >= 19 by 19. Without bit 2, bit
 *   0x4000 adds 19, else thrust >= 19 drops by 19; thrust then clamps to
 *   unknown_136. Halfwords wrap.
 * - timer 500: from section->prev x4 ->next, up to ten sections are tested
 *   for flags bit 2; the one after the first flagged section (else the
 *   tenth tested) becomes ship->section and the racer's target_section,
 *   with target = its position less 500 in y. Velocity clears and timer
 *   becomes 500 - speed_scale.
 * - flags bit 1: velocity = 2 * normalised (80118fdc) target - position;
 *   rate[0] = -ratan2 of target_section to its next (x, z) less angle[0],
 *   wrapped into -2048..2048; angle[0] = fold(angle[0] + (rate[0] >> 4)).
 * - position += velocity >> 5; angle[1] -= angle[1] >> 3; angle[2] -=
 *   angle[2] >> 5. With flags bit 1, a distance (8014b614) to target below
 *   800 installs player, clears bit 1 and sets timer 75 << physics_shift.
 * - speed = 0; a type-zero mode-one racer (80134964) at index clears the
 *   viewed racer's reset flags (8014ac54).
 * Words wrap. An index outside 0..14, a NULL target_section (only this
 * handler sets it, on the timer-500 pass every install precedes) and, when
 * the flags are cleared, a viewed index outside 0..14 abort. */
void ship_track_return(Ship *ships, int32_t index, const volatile ControlState *control,
                       const ShipTrackReturn *);
#endif
