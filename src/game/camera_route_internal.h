/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_CAMERA_ROUTE_INTERNAL_H
#define SHIP_GAME_CAMERA_ROUTE_INTERNAL_H
#include "camera_simulation.h"
#include "ship_abort.h"

/* Detached cameras carry fractional progress as range/denominator. */
void ship_camera_route_ticks(ShipCameraRoute *, int32_t pos[3], int32_t *blend,
                             int32_t *pull, int32_t *distance, int64_t range,
                             const Ship *, int32_t view, int32_t param, int32_t denominator);

/* Retail 800f3d28 / 800f3d40 and the corresponding per-entry guards. */
static inline int32_t ship_camera_route_div(int32_t numerator, int32_t divisor)
{
    if (!divisor || (numerator == INT32_MIN && divisor == -1)) abort();
    return numerator / divisor;
}

typedef struct {
    int16_t *left, *right;
} ShipCameraLens;

static inline ShipCameraLens ship_camera_route_lens(const ShipCameraRoute *context, const Ship *ship)
{
    if (context->lens_left)
        return (ShipCameraLens){context->lens_left, context->lens_right};
    Racer *racer = &context->racers[ship->ship_index];
    return (ShipCameraLens){&racer->camera_left, &racer->camera_right};
}

static inline void ship_camera_set_lens(ShipCameraLens lens, int32_t width, int32_t height)
{
    *lens.left = (int16_t)(uint16_t)width;
    *lens.right = (int16_t)(uint16_t)height;
}

static inline void ship_camera_route_viewport(ShipCameraRoute *context,
                                               const Ship *ship, const CircuitEntry *entry)
{
    const ShipCameraLens lens = ship_camera_route_lens(context, ship);
    if (*lens.left == context->class_width && *lens.right == context->class_height &&
        (entry->viewport_width.word != *lens.left || entry->viewport_height.word == *lens.right)) {
        ship_camera_set_lens(lens, entry->viewport_width.word, entry->viewport_height.word);
    }
}
static inline void ship_camera_route_offsets(int32_t pos[3], const Ship *ship,
                                             int32_t forward, int32_t lateral, int32_t vertical)
{
    pos[0] = (int32_t)((uint32_t)pos[0] + ((int32_t)((uint32_t)ship->dir[0] * (uint32_t)forward) >> 12));
    pos[1] = (int32_t)((uint32_t)pos[1] + ((int32_t)((uint32_t)ship->dir[1] * (uint32_t)forward) >> 12));
    pos[2] = (int32_t)((uint32_t)pos[2] + ((int32_t)((uint32_t)ship->dir[2] * (uint32_t)forward) >> 12));
    pos[0] = (int32_t)((uint32_t)pos[0] + ((int32_t)((uint32_t)ship->lateral_x * (uint32_t)lateral) >> 12));
    pos[1] = (int32_t)((uint32_t)pos[1] + ((int32_t)((uint32_t)ship->lateral_y * (uint32_t)lateral) >> 12));
    pos[2] = (int32_t)((uint32_t)pos[2] + ((int32_t)((uint32_t)ship->lateral_z * (uint32_t)lateral) >> 12));
    pos[0] = (int32_t)((uint32_t)pos[0] + ((int32_t)((uint32_t)ship->up_axis[0] * (uint32_t)vertical) >> 12));
    pos[1] = (int32_t)((uint32_t)pos[1] + ((int32_t)((uint32_t)ship->up_axis[1] * (uint32_t)vertical) >> 12));
    pos[2] = (int32_t)((uint32_t)pos[2] + ((int32_t)((uint32_t)ship->up_axis[2] * (uint32_t)vertical) >> 12));
}
#endif
