/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_AI_CONTROL_H
#define SHIP_MODERN_AI_CONTROL_H
#include "camera_simulation.h"
#include "lap_slot.h"
#include "pickup_install.h"
#include "ship_geometry.h"
#include "ship_neighbor.h"
#include "speed_class.h"
#include "motion_step.h"
#include <stdbool.h>

/* What an AI ship's step decided for its motion: the speed along the
 * section, the steering line and the pushing face. Each substep decides
 * again before the spring, face push and turn rates take the live pose. */
typedef struct {
    int32_t dir[3];            /* speed along the section, the spring's bias */
    int32_t at[3], toward[3];  /* the steering line */
    const TrackFace *face;     /* grounded: the face whose plane pushes */
    int16_t rate[2];           /* the turn rates the update's losses read: its start's, scaled to PAL's held-line lag */
    int16_t pace;              /* the update's whole speed change, which its steps share */
    bool active, grounded;     /* active: the PAL update took its first substep */
    bool handover;             /* the update handed an autopilot back: bank doubles after its last substep */
    int32_t lift[3];           /* autopilot floor displacement over one PAL interval */
    unsigned lift_left;        /* SHIP_MOTION_UNITS, independent of the step count */
} ShipAiMotion;
/* 800e2d00. All nested contexts refer to the same actual ships/racers and
 * weapon pool. The three immutable four-entry speed tables retain their retail values.
 * entrants/count are setup[0x85] and DAT_801deea0; laps/section_count are
 * DAT_80194b98/DAT_801cd9a0; route_progress is DAT_801ea75c. finish_lap is
 * the selected byte of DAT_801ce98c. The caller binds the actual player
 * callback (80119d50), not an interpreter trampoline. */
typedef struct {
    const ShipAvoidance *avoidance;
    const ShipPickupInstall *pickups;
    ShipViewToggle view;
    const LapSlot *laps;
    const ShipListEntry *order;
    const int16_t *entrants;
    const int32_t *route_progress;
    const SpeedClass *speed_class;
    Gte *gte;
    void (*player)();
    int32_t speed_scale, physics_shift;
    int32_t split_disabled;         /* 80173340 */
    int32_t viewed;                 /* 8019be44 */
    int16_t section_count, order_count;
    uint16_t speed;                 /* 801910cc, 0..3 */
    uint8_t entrant_count, triple_speed, strong_pads, finish_lap;
    ShipMotionStep step;            /* count <= 1: retail's PAL update */
    ShipAiMotion *motion;           /* per ship; only used by detached substeps */
} ShipAiControl;

/* Native ship acceleration, avoidance/weapons, route choice, hover/contact,
 * steering and autopilot expiry. Halfwords and words wrap; variable shifts
 * use their low five bits. Every reached section/face/point/lap has backing.
 * Aborts loudly for speed outside 0..3 (retail reads outside its copied
 * stack table), a reached ship/racer outside 0..14, or a checked division
 * trap. The projection's existing contract also applies. Substepped, this
 * is phase 0: the autopilot's surface push, timers and handover stay once
 * per PAL update. */
void ship_ai_control(Ship *ships, int32_t index, const volatile ControlState *control,
                     const ShipAiControl *);
/* Change view or cancel a running autopilot, without ticking its duration. */
bool ship_ai_autopilot_actions(Ship *, int32_t index, const volatile ControlState *, const ShipAiControl *);
/* Phase 1..count-1 of an AI ship whose PAL update ran with in->step: the
 * step's share of the update's speed change (gains, boost, losses and pads
 * decided whole at phase 0), the step's other decisions, then its motion.
 * An autopilot that handed the ship back to its player during the update
 * keeps the update's decisions and motion, as retail's whole update was
 * the AI's. Returns false when the ship didn't take the PAL update's first
 * substep or has since changed to another controller. */
bool ship_ai_motion_substep(Ship *ships, int32_t index, const ShipAiControl *in);
#endif
