/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SHIP_COLLISION_H
#define SHIP_GAME_SHIP_COLLISION_H
#include "motion_step.h"
#include "object_header.h"
#include "ship_scan.h"
#include "wall_response.h"

/* Next eligible response in simulation time, indexed by unordered pair.
 * Direct pair calls can alias the two ships, so include the diagonal. */
typedef struct {
    int64_t next[15 * 16 / 2];
} ShipContactTimes;

/* 800eb4f8/800ed988. response supplies the common damage, cameras, debris
 * and RNG owners; its wall-response mode is not read. models is 8017bee0,
 * probes is 8017ed84, and viewed/other_viewed are 8019be44/8018ae98. A
 * non-NULL second response camera means the original link-mode branch.
 * All nested contexts refer to the same ships, racers, sound and GTE. */
typedef struct {
    const ShipWallResponse *response;
    ObjectHeader *const *models;
    int32_t *probes;
    Gte *gte;
    int32_t viewed, other_viewed;
    /* NULL on the original PAL path. Substeps still probe every contact. */
    ShipContactTimes *contacts;
    int32_t frame;
    ShipMotionStep step;
    uint16_t substepped;
    uint16_t *pushed;    /* dev: [15] partner masks pushed apart, for the lab trace */
    struct ShipFullEffects *full;
    int32_t visibility_mode;
} ShipCollision;

/* Squared proximity with retail's trapping signed ADDs, the first eligible
 * precise model test, mass-weighted response, damage, two-camera sound and
 * debris. Halfwords/ordinary words wrap. Aliased first/second are retained.
 * Reached slots outside 0..14, signed ADD overflow and checked division
 * traps abort loudly. Model geometry retains ship_models_intersect's
 * backing contract. The previous SDK GTE binding is restored. */
void ship_pair_collision(Ship *ships, int32_t first, int32_t second,
                         const ShipCollision *);
/* Find the backward neighbor, then collide (neighbor,index), not reversed. */
void ship_collision_scan(Ship *ships, int32_t index, const ShipListEntry *order,
                         int16_t count, const ShipCollision *);
#endif
