/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_BACKDROP_SIMULATION_H
#define SHIP_MODERN_BACKDROP_SIMULATION_H
#include "backdrop.h"
#include "view.h"
#include <stdint.h>

/* 8013e740/8013e8a0. Live group 0..3 and sprite/object index; segment
 * variant is 0..2. RNG belongs to the caller and advances in retail order.
 * Geometry, vector pads, sprite unknown bytes and segment fade survive. */
void ship_backdrop_sprite_respawn(BackdropState *, uint32_t *random_state,
                                  unsigned group, unsigned index);
void ship_backdrop_object_respawn(BackdropState *, uint32_t *random_state,
                                  unsigned group, unsigned index);
/* 8013dd80. One simulation update, not a PAL scheduler. Only groups whose
 * wrapped camera-relative origins fit signed16 on all axes advance. Counts
 * bound live backing arrays; group_count <=4. Sprite life wraps as a byte,
 * object life as a signed word; respawn occurs exactly on the transition to
 * zero. Expiring segment fade is written BEFORE respawn, which preserves it.
 * Empty groups do not read their sprite/object arrays. */
struct ShipBackdropLifetimes;
void ship_backdrop_update(BackdropState *, uint32_t *random_state,
                          const ViewObject *camera, struct ShipBackdropLifetimes *lifetimes);
#endif
