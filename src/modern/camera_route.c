/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_route_internal.h"

static int32_t route_lerp(int32_t from, int32_t to, int64_t remaining, int64_t duration,
                          int32_t denominator)
{
    const int32_t delta = (int32_t)((uint32_t)to - (uint32_t)from);
    if (denominator)
        return (int32_t)((uint32_t)from + (uint32_t)((int64_t)delta * remaining / duration));
    return (int32_t)((uint32_t)from + (uint32_t)ship_camera_route_div(
        (int32_t)((uint32_t)delta * (uint32_t)remaining), (int32_t)duration));
}

void ship_camera_route_ticks(ShipCameraRoute *context, int32_t pos[3], int32_t *blend,
                             int32_t *pull, int32_t *distance, int64_t range,
                             const Ship *ship, int32_t view, int32_t param, int32_t denominator)
{
    const CircuitEntry *entry = context->entry;
    /* Substep mix coefficients multiply the separation of the camera anchors.
     * Keep their fractional bits until that final multiply. */
    const int32_t scale = denominator ? 256 : 1;
    const int32_t ticks = denominator ? denominator : 1;
    int64_t remaining = range;
    context->trace.range = (int32_t)(range / ticks);
    if (context->views[view].mode != 1) {
        const int32_t duration = context->views[view].route_duration;
        if (denominator) {
            if (!duration) abort();
            remaining = remaining * param / duration;
        } else {
            remaining = ship_camera_route_div((int32_t)((uint32_t)remaining * (uint32_t)param), duration);
        }
    }
    context->trace.scaled = (int32_t)(remaining / ticks);
    context->trace.param = param;
    context->trace.route_duration = context->views[view].route_duration;
    while (entry && entry->next_index != -1 && (int64_t)entry->duration * ticks < remaining) {
        if (denominator) remaining -= (int64_t)entry->duration * ticks;
        else remaining = (int32_t)((uint32_t)remaining - (uint32_t)entry->duration);
        entry = &context->entries[entry->next_index];
    }
    context->trace.remaining = remaining / ticks;
    context->trace.duration = entry->duration;
    const int64_t duration = (int64_t)entry->duration * ticks;
    if (denominator && !duration && entry->next_index != -1) abort();
    if (entry->position_mode == -1) {
        if (remaining > 0 && entry->next_index != -1) {
            const CircuitEntry *next = &context->entries[entry->next_index];
            pos[0] = route_lerp(entry->position_x, next->position_x, remaining, duration, denominator);
            pos[1] = route_lerp(entry->position_y, next->position_y, remaining, duration, denominator);
            pos[2] = route_lerp(entry->position_z, next->position_z, remaining, duration, denominator);
        } else {
            pos[0] = entry->position_x; pos[1] = entry->position_y; pos[2] = entry->position_z;
        }
    } else if (entry->position_mode == 0) {
        pos[0] = ship->pos.vx; pos[1] = ship->pos.vy; pos[2] = ship->pos.vz;
    } else if (entry->position_mode == 1) {
        pos[0] = entry->position_x; pos[1] = entry->position_y; pos[2] = entry->position_z;
    }
    int32_t forward, lateral, vertical;
    if (entry->next_index != -1) {
        const CircuitEntry *next = &context->entries[entry->next_index];
        *blend = route_lerp(entry->blend * scale, next->blend * scale, remaining, duration, denominator);
        *pull = route_lerp(entry->pull * scale, next->pull * scale, remaining, duration, denominator);
        *distance = route_lerp(entry->distance, next->distance, remaining, duration, denominator);
        forward = route_lerp(entry->forward_offset, next->forward_offset, remaining, duration, denominator);
        vertical = route_lerp(entry->vertical_offset, next->vertical_offset, remaining, duration, denominator);
        lateral = route_lerp(entry->lateral_offset, next->lateral_offset, remaining, duration, denominator);
        int32_t width = route_lerp(entry->viewport_width.word, next->viewport_width.word, remaining, duration, denominator);
        int32_t height = route_lerp(entry->viewport_height.word, next->viewport_height.word, remaining, duration, denominator);
        context->racers[ship->ship_index].camera_left = (int16_t)(uint16_t)width;
        context->racers[ship->ship_index].camera_right = (int16_t)(uint16_t)height;
    } else {
        *blend = entry->blend * scale; *pull = entry->pull * scale; *distance = entry->distance;
        forward = entry->forward_offset; vertical = entry->vertical_offset; lateral = entry->lateral_offset;
        ship_camera_route_viewport(context, ship, entry);
    }
    ship_camera_route_offsets(pos, ship, forward, lateral, vertical);
}

void ship_camera_route(ShipCameraRoute *context, int32_t pos[3], int32_t *blend,
                       int32_t *pull, int32_t *distance, int32_t range,
                       const Ship *ship, int32_t view, int32_t param)
{
    ship_camera_route_ticks(context, pos, blend, pull, distance, range, ship, view, param, 0);
}
