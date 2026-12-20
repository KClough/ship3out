/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_PRESENTATION_FLEET_H
#define SHIP_PRESENTATION_FLEET_H

#include "race_models.h"

/* Resolve mesh IDs only against the resident race that published the frame.
 * Pose, articulation and tint belong to the view, not to those meshes. */
enum { SHIP_BODY, SHIP_PULSE, SHIP_COCKPIT, SHIP_LIT_HULL };
typedef struct {
    MATRIX pose[3]; /* body, left and right brake, before projection */
    uint32_t tint;
    uint8_t kind, model, count;
} ShipBodyFrame;

typedef struct {
    ShipBodyFrame body[15];
    uint8_t order[15], used, player;
} ShipFleetFrame;

static inline const ObjectHeader *ship_body_model(const ShipRaceModels *assets,
                                                 const ShipBodyFrame *body, unsigned part)
{
    if (body->kind == SHIP_BODY) return assets->slots[body->model * 3 + part].model;
    if (body->kind == SHIP_PULSE) return assets->pulses[body->model];
    return assets->cockpit;
}

#endif
