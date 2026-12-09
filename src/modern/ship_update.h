/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SHIP_UPDATE_H
#define SHIP_MODERN_SHIP_UPDATE_H
#include "ai_control.h"
#include "player_control.h"
#include "ship_collision.h"
#include "ship_control.h"
#include "start_control.h"

/* Installed identities are the actual native entry points, not marker
 * callbacks or guest PCs. All contexts share the same ships/racers/GTE.
 * ai->order_count is refreshed after the frame's real active ordering. */
typedef struct {
    const ShipPlayerControl *player;
    ShipAiControl *ai;
    const ShipTrackReturn *rescue;
    const ShipStartControl *start;
} ShipControllers;

typedef struct {
    Racer *racers;
    const LapSlot *laps;
    ShipListEntry *order;
    int16_t *count;
    const Circuit *circuit;
    Gte *gte;
    const ShipControllers *controllers;
    const ShipCollision *collision;
    int32_t viewed;                 /* 8019be44: reset flags */
    int32_t selected;               /* 80194b28: orientation's selected ship */
    int32_t phase;                  /* 80194b90 */
    ShipMotionStep player_step;
    uint16_t motion_players;
} ShipUpdate;

/* 80119138. Disabled mode-one racers reset the viewed racer's flags even
 * when all ships are inactive. Otherwise: order/compact, reset probes,
 * call each real controller on its live racer control view, optional
 * collision, movement magnitude, then orientation/section updates. */
void ship_update(Ship *, const ShipUpdate *);
/* PAL 2X-8X: a live player, one held by the countdown, or one carried back
 * to the track (rescue); all move per substep. */
bool ship_update_player_active(const Ship *, int32_t index, const ShipUpdate *);
/* A player whose PAL update fired an autopilot keeps that update's
 * remaining substeps: retail's whole update moved it as a player, and the
 * autopilot takes over at the next. A rescue that starts or ends mid-update
 * continues under the new handler. A countdown's release does not: the
 * caller skips the rest of that update, as PAL's next update moves first.
 * The caller owns the update's player set. */
bool ship_update_player_substep_active(const Ship *, int32_t index, const ShipUpdate *);
/* One substep under the ship's handler: player control, the countdown, or
 * rescue, with the player physics' step; controllers->start and ->rescue
 * must be bound for theirs. */
void ship_update_player_motion(Ship *, int32_t index, const ControlState *, const ShipUpdate *);
#endif
