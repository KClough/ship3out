/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_CAMERA_SIMULATION_H
#define SHIP_GAME_CAMERA_SIMULATION_H
#include <libgte.h>
#include "circuit_config.h"
#include "input_state.h"
#include "racer.h"
#include "ship.h"
#include "transform_object.h"
#include "wipe/gte.h"
#include "motion_step.h"
#include <stdint.h>

/* 800ea870: three output words, with the original signed-halfword trig values. */
void ship_camera_up(int32_t out[3], const Ship *);
/* 800ea760/800e9f14. Actual native arrays/owners. camera->object->rotation
 * points to a complete native TransformObject, not a standalone MATRIX.
 * Attached uses racer->ship_index; orbit uses the separate selected_index. */
void ship_camera_attached(ViewCamera *, const Racer *, const Ship *ships);
void ship_camera_orbit(ViewCamera *, const Racer *, const Ship *ships,
                       int32_t selected_index, Gte *);

/* 800e9cb4 / 800ea3b4: phase/expiry preserve signed-halfword wrapping.
 * The caller supplies the actual reselection handler installed at expiry;
 * it is not invoked by these two handlers. Fixed owns a persistent VECTOR,
 * whose pad and all coordinates survive unless the phase starts at zero.
 * The section chain must cover the eleven next links used at startup. */
void ship_camera_replay_orbit(ViewCamera *, Racer *, const Ship *, uint8_t override,
                              void (*reselect)(ViewCamera *, Racer *), Gte *);
void ship_camera_replay_fixed(ViewCamera *, Racer *, const Ship *, VECTOR *position,
                              uint8_t override, void (*reselect)(ViewCamera *, Racer *), Gte *);
/* 800ea0c8: real section walk, mode==1 long search, signed-halfword lag
 * narrowing before division toward zero, and wrapped full-word vertical lag. */
void ship_camera_chase(ViewCamera *, Racer *, const Ship *, int32_t section_mode, Gte *);
/* 800e9510: flag-4 reverse attached matrix order, otherwise the exact chase
 * step with a 100-unit height. Retail's discarded pure neighbor lookup has
 * no state/GTE effect and is omitted; no virtual timing is inferred. */
void ship_camera_reverse(ViewCamera *, Racer *, const Ship *, int32_t section_mode, Gte *);
/* count > 1: a substep of a PAL update (ship_camera_chase_step). */
void ship_camera_reverse_step(ViewCamera *, Racer *, const Ship *, int32_t section_mode, Gte *, ShipMotionStep);
/* 80104a1c: non-mutating query of the two actual RNG/tick inputs. */
int32_t ship_random_peek(int32_t part_a, int32_t part_b);
/* 80104a48: the same query with part_a+2560, wrapped; also non-mutating. */
int32_t ship_random_offset_peek(int32_t part_a, int32_t part_b);
/* 80104a74: the same query with part_a+3840, wrapped; also non-mutating. */
int32_t ship_random_wide_peek(int32_t part_a, int32_t part_b);
typedef struct {
    Ship *ships;
    int32_t random_a, random_b;
    uint8_t *override;
    /* Actual bound native callbacks, in moving/orbit/chase/stationary order.
     * Their owner provides machine context; callbacks execute immediately on
     * racer->camera, not the unused original first camera argument. */
    void (*handlers[4])(ViewCamera *, Racer *);
} ShipReplaySelection;
/* 800ea56c: reset phase, original flags/RNG/override precedence and real
 * two-argument callback invocation. Original third operand is unused by all
 * four selected retail handlers and is omitted, not stored as guest state. */
void ship_camera_replay_select(const ShipReplaySelection *, Racer *);

typedef struct {
    int32_t range, scaled, duration, param, route_duration, remaining;
} ShipCameraRouteTrace;
typedef struct {
    const CircuitEntry *entries, *entry;
    /* CIRCUIT_VIEW_COUNT decoded views. Only ship_camera_blend updates limit. */
    CircuitView *views;
    /* Configuration +0x50 selection: names an entry_a/entry_b field of views
     * or another retained selection; compared by identity, never decoded. */
    const int32_t *entry_index;
    int32_t entry_b_mode; /* 92%: Value 2 permits the static entry-B path. */
    Racer *racers;
    int32_t class_width, class_height;
    ShipCameraRouteTrace trace;
    /* Bind both for a spectator; otherwise use racers[ship->ship_index]. */
    int16_t *lens_left, *lens_right;
} ShipCameraRoute;
/* 800f3cbc / 800f45c0. Native decoded records, never cast packed assets to
 * these structures. All evaluated entry/view/racer indices name real backing;
 * the traversed chain terminates. Outputs do not alias input owners. Original
 * divide-by-zero/INT_MIN/-1 traps abort rather than becoming native C UB.
 * Fixed ignores the original view/param operands and updates only trace.range.
 * Other retained position/viewport/trace bytes are not initialized here. */
void ship_camera_route(ShipCameraRoute *, int32_t pos[3], int32_t *blend,
                       int32_t *pull, int32_t *distance, int32_t range,
                       const Ship *, int32_t view, int32_t param);
void ship_camera_route_static(ShipCameraRoute *, int32_t pos[3], int32_t *blend,
                              int32_t *pull, int32_t *distance, int32_t range,
                              const Ship *);

typedef struct {
    ShipCameraRoute *route;
    const Ship *ships;     /* 801d7038 */
    int32_t selected;      /* 8019be44: index whose timer drives mode 1 */
    int32_t clock;         /* 80173aec */
    int32_t blend_mode;    /* 80175eb0 */
    uint8_t replay;        /* 801d1b3d */
    ShipMotionStep step;
    int32_t timer_delta;    /* countdown timer advance through this PAL update */
    int32_t held[3];       /* 801879cc: retained view-0 position, updated */
    int32_t blend_flag;    /* 8017632c, updated */
} ShipCameraBlend;
/* 800f3388. views[view].mode must be 0 (range = SquareRoot0 of the section
 * walk from views[view].section to ship->section) or 1 (timed range; updates
 * views[view].limit). Retail leaves range as leftover register state for any
 * other mode; no shipped track contains one, and ship_circuit_routes rejects
 * them at load. Such a mode aborts here before any state changes. The walk
 * must reach ship->section; entry_a/entry_b and selected name real backing.
 * The selected entry pointer/index are restored. Outputs do not alias. */
void ship_camera_blend(ShipCameraBlend *, int32_t out[3], int32_t a[3], int32_t b[3],
                       int32_t *distance, const Ship *, int32_t view, Gte *);

/* Inputs of the view button 8011bbec: the racers (801910e0) and ships
 * (801d7038), blend_mode (80175eb0), DAT_8018ae94 and the bound camera
 * handlers stored in Racer.f39c. reverse (800e9510) is only compared. */
typedef struct {
    Racer *racers;
    Ship *ships;
    int32_t blend_mode;
    int32_t alternate_blocked;                   /* DAT_8018ae94 */
    void (*reverse)(ViewCamera *, Racer *);      /* 800e9510 */
    void (*chase)(ViewCamera *, Racer *);        /* 800e8e14 */
    void (*attached)(ViewCamera *, Racer *);     /* 800ea760 */
    void (*alternate)(ViewCamera *, Racer *);    /* 800e913c */
} ShipViewToggle;
/* 8011bbec: control word 4 (read once) bit 0x1000 changes racers[index]'s
 * camera. The ship is ships[racers[index].ship_index]. Nothing happens when
 * the racer at the ship's ship_index is type zero mode zero (80134ad8), when
 * blend_mode is nonzero, or when f39c is reverse. Otherwise, by ship flags
 * & 0x10004:
 * - 0 or 0x10000: attached; flags set 4 and clear 0x10000;
 * - 4 with alternate_blocked zero: alternate; flags set 0x10004;
 * - 4 otherwise, or 0x10004: chase; flags clear 4 and 0x10000.
 * An index outside 0..14 aborts, and with bit 0x1000 so does a racer or ship
 * ship_index above 14: retail would read past the 15 racers or ships. */
void ship_view_toggle(int32_t index, const volatile ControlState *control, const ShipViewToggle *);
#endif
