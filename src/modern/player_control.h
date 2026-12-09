/* Native player handler and its bound owners. */
#ifndef SHIP_MODERN_PLAYER_CONTROL_H
#define SHIP_MODERN_PLAYER_CONTROL_H
#include "camera_simulation.h"
#include "pickup_install.h"
#include "ship_physics.h"

/* All nested owners refer to the same fifteen ships/racers and counter
 * arrays. physics supplies scale/shift and the GTE; damage supplies the
 * writable wrecks, energy, sound, spatial state and installed chase camera.
 * view and pickups preserve their normal retail call ordering. */
typedef struct {
    const ShipPhysics *physics;
    const ShipDamage *damage;
    ShipViewToggle view;
    const ShipPickupButtons *pickups;
    uint8_t *steering_divisor;       /* 80173abe: zero becomes one on analog steering */
    const uint16_t *airbrakes;
    int32_t thrust_multiplier;      /* 801d4750 */
    int8_t control;                 /* signed setup byte 8 */
    bool substep_actions;           /* replayed or live Reduced input after phase 0 */
} ShipPlayerControl;

/* 80119d50: ships[index]. Retail's third argument (named cam upstream)
 * is the weapon record pool, supplied by pickups->install.weapons here.
 * Wreck counters other than -1 run physics only when
 * inactive; flags_ec 0x8000 skips a live racer. Without flags 0x40, halve
 * motion and run physics before controls. Then steer (analog, left/right,
 * or return to centre), clamp yaw rate, pitch, launch boost at timer 75,
 * decrement boost/timer, apply energy boost and throttle (or stall damping),
 * request speed feedback, airbrakes, view, pickup fire/drop, and physics.
 * A stalled ship below speed 300 finally gets wreck=100, flags_ec bit 4,
 * the chase camera, and flags bits 4/0x10000 cleared.
 * All word/halfword arithmetic wraps; variable shifts mask their count.
 * The decreasing analog branch deliberately steps again after snapping to
 * its target, as retail does. Control words/bytes are volatile reads in
 * retail order, including reads after damage and the initial physics call.
 * The unused entry rectangle copy and acceleration damping stores are
 * omitted: physics overwrites acceleration before any callee reads it.
 * Setup -2/-1 reads the rectangle's two
 * packed words as divisors in retail; neither can trigger speed feedback
 * for a halfword speed and nonzero scale. Normal setup values are 0..3.
 * Loud lazy aborts: index outside 0..14 before the wreck read; ship_index
 * above 14 if feedback reads its racer; zero speed_scale at the speed
 * division (retail break 7); setup outside -2..3 at the table read (retail
 * reads undefined stack words). Nested calls retain their own contracts. */
void ship_player_control(Ship *ships, int32_t index, const volatile ControlState *control,
                         const ShipPlayerControl *);
#endif
