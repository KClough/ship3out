/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_CAMERA_PLAYER_H
#define SHIP_MODERN_CAMERA_PLAYER_H
#include "camera_simulation.h"
#include "circuit_resources.h"
#include "camera_tracking.h"
#include "motion_step.h"

/* 800e8e14: actual section projection and SDK magnitude, signed-halfword lag
 * stores before toward-zero damping, full-word vertical history and native
 * transform. Uses racer->ship_index, not the racer's row. Reached projection
 * obeys ship_section_projection's backed inverse-cosine table contract. */
void ship_camera_player(ViewCamera *, Racer *, const Ship *, int32_t section_mode, Gte *);
void ship_camera_player_step(ViewCamera *, Racer *, const Ship *, int32_t section_mode, Gte *, ShipMotionStep);

/* 800e913c: retained velocity/accumulator/offset history, including the
 * original CPU square followed by GTE SQR0. The discarded up-vector query
 * is pure. Ships, camera transform and tracking are distinct live owners. */
void ship_camera_alternate(ViewCamera *, const Racer *, const Ship *,
                            CameraTracking *, Gte *);
/* count > 1: a substep of a PAL update; both filter stages take the step's
 * velocity change and the step's share of PAL's relaxation. */
void ship_camera_alternate_step(ViewCamera *, const Racer *, const Ship *,
                                 CameraTracking *, Gte *, ShipMotionStep);

typedef struct {
    Ship *ships;
    const ShipCircuitResources *circuit;
    int32_t mode;                 /* 80194b90: exactly one looks four links ahead */
    int32_t section_mode;         /* 801d1b80: exactly one is the long walk */
    int32_t alternate_blocked;    /* 8018ae94 */
    uint8_t view;                 /* setup byte +0x2a */
    void (*attached)(ViewCamera *, Racer *);   /* 800ea760 */
    void (*player)(ViewCamera *, Racer *);     /* 800e8e14 */
    void (*alternate)(ViewCamera *, Racer *);  /* 800e913c, installation only */
} ShipCameraStart;
/* 800e98cc: four/ten next links, original wrapped integer trajectory, global
 * search on a nonzero flag_1c (cleared), otherwise actual continuing search;
 * SDK heading/transform and timer-gated native callback/ship flag selection.
 * Handler installation is not immediate invocation. Retains camera roll.
 * All reached owners/links and callback identities must be backed; camera's
 * rotation points at a complete TransformObject. Ship indices are 0..14. */
void ship_camera_countdown(const ShipCameraStart *, ViewCamera *, Racer *, Gte *);
#endif
