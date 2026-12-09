/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_route_internal.h"
#include "effects.h"
#include "gte_math.h"
#include "ship_abort.h"
#include <math.h>

static void blend_lerp(int32_t out[3], const int32_t a[3], const int32_t b[3], int32_t weight)
{
    for (unsigned i = 0; i < 3; ++i)
        out[i] = (int32_t)((uint32_t)b[i] +
            (uint32_t)((int32_t)(((uint32_t)a[i] - (uint32_t)b[i]) * (uint32_t)weight) >> 8));
}

static void blend_pull(int32_t out[3], const int32_t a[3], const int32_t b[3], int32_t pull, Gte *gte)
{
    VECTOR v = {(int32_t)((uint32_t)a[0] - (uint32_t)b[0]), (int32_t)((uint32_t)a[1] - (uint32_t)b[1]),
                (int32_t)((uint32_t)a[2] - (uint32_t)b[2]), 0};
    ship_effect_normalize(gte, &v);
    out[0] = (int32_t)((uint32_t)a[0] - (uint32_t)((int32_t)((uint32_t)v.vx * (uint32_t)pull) >> 8));
    out[1] = (int32_t)((uint32_t)a[1] - (uint32_t)((int32_t)((uint32_t)v.vy * (uint32_t)pull) >> 8));
    out[2] = (int32_t)((uint32_t)a[2] - (uint32_t)((int32_t)((uint32_t)v.vz * (uint32_t)pull) >> 8));
}

static void blend_mix(int32_t out[3], const int32_t a[3], const int32_t b[3],
                      int32_t weight, int32_t pull_a, int32_t pull_b, bool fractional, Gte *gte)
{
    if (fractional) {
        double delta[3];
        for (unsigned i = 0; i < 3; ++i) delta[i] = (double)a[i] - b[i];
        const bool pulled = pull_a || pull_b;
        double factor = weight / 65536.0;
        if (pulled) {
            const double length = sqrt(delta[0]*delta[0] + delta[1]*delta[1] + delta[2]*delta[2]);
            factor = length ? -((double)pull_a + pull_b) / (16.0 * length) : 0.0;
        }
        for (unsigned i = 0; i < 3; ++i)
            out[i] = (int32_t)lround((pulled ? a[i] : b[i]) + delta[i] * factor);
        return;
    }
    if (pull_b != 0 || pull_a != 0)
        blend_pull(out, a, b, (int32_t)((uint32_t)pull_b + (uint32_t)pull_a), gte);
    else
        blend_lerp(out, a, b, weight);
}

void ship_camera_blend(ShipCameraBlend *blend, int32_t out[3], int32_t a[3], int32_t b[3],
                       int32_t *distance, const Ship *ship, int32_t view, Gte *gte)
{
    ShipCameraRoute *route = blend->route;
    CircuitView *config = &route->views[view];
    int64_t range;
    int32_t denominator = 0;
    if (config->mode == 0) {
        const Section *section = config->section;
        uint32_t d[3] = {0, 0, 0};
        while (section != ship->section) {
            for (unsigned i = 0; i < 3; ++i)
                d[i] += (uint32_t)section->next->pos[i] - (uint32_t)section->pos[i];
            section = section->next;
        }
        d[0] += (uint32_t)ship->pos.vx - (uint32_t)section->pos[0];
        d[1] += (uint32_t)ship->pos.vy - (uint32_t)section->pos[1];
        d[2] += (uint32_t)ship->pos.vz - (uint32_t)section->pos[2];
        if (blend->step.count > 1) {
            /* Whole route ticks can repeat while the ship keeps moving. */
            const double x = (int32_t)d[0], y = (int32_t)d[1], z = (int32_t)d[2];
            denominator = 256;
            range = (int64_t)(sqrt(x * x + y * y + z * z) * denominator);
        } else {
            range = (int32_t)ship_square_root0(gte, (int32_t)(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
        }
    } else if (config->mode == 1) {
        if (config->limit == -1 || blend->clock < config->limit)
            config->limit = blend->clock;
        range = config->limit >= 0
            ? (int32_t)(332u - (uint32_t)blend->ships[blend->selected].timer) : 0;
        if (blend->replay == 1)
            range = 332;
        else if (blend->timer_delta && blend->step.count > 1) {
            const int32_t steps = (int32_t)blend->step.count;
            range = range * steps - blend->timer_delta * (steps - 1 - (int32_t)blend->step.phase);
            if (range < 0) range = 0;
            denominator = steps;
        }
    } else {
        /* Retail passes leftover $t4 here; there is no defined range. */
        abort();
    }

    const int32_t *saved_index = route->entry_index;
    const CircuitEntry *saved_entry = route->entry;
    Racer *racer = &route->racers[ship->ship_index];
    int32_t blend_a = 0, blend_b = 0, pull_a = 0, pull_b = 0, distance_a, distance_b;
    route->entry_index = &config->entry_a;
    route->entry = &route->entries[config->entry_a];
    racer->camera_left = (int16_t)(uint16_t)route->class_width;
    racer->camera_right = (int16_t)(uint16_t)route->class_height;
    ship_camera_route_ticks(route, a, &blend_a, &pull_a, &distance_a, range, ship, view,
                            config->param_a, denominator);
    if (blend->blend_mode == 2 && saved_index == &config->entry_b && route->entry_b_mode == 2) {
        route->entry_index = saved_index;
        route->entry = saved_entry;
        ship_camera_route_static(route, b, &blend_b, &pull_b, &distance_b,
                                 denominator ? range / denominator : range, ship);
        if (denominator) { blend_b *= 256; pull_b *= 256; }
    } else {
        route->entry_index = &config->entry_b;
        route->entry = &route->entries[config->entry_b];
        ship_camera_route_ticks(route, b, &blend_b, &pull_b, &distance_b, range, ship, view,
                                config->param_b, denominator);
    }
    route->entry_index = saved_index;
    route->entry = saved_entry;
    *distance = (int32_t)((uint32_t)distance_a + (uint32_t)distance_b);

    int32_t weight = (int32_t)((uint32_t)blend_a + (uint32_t)blend_b);
    if (blend->blend_mode != 0) {
        blend_mix(out, a, b, weight, pull_a, pull_b, denominator != 0, gte);
        if (view == 0)
            blend->blend_flag = 1;
    } else if (view != 0) {
        blend_mix(out, a, b, weight, pull_a, pull_b, denominator != 0, gte);
        blend->blend_flag = 0;
    } else if (route->views[0].limit == -1 || (ship->timer > 0 && blend->replay == 0)) {
        blend_mix(out, a, b, weight, 0, 0, denominator != 0, gte);
        for (unsigned i = 0; i < 3; ++i)
            blend->held[i] = out[i];
        blend->blend_flag = 1;
    } else {
        for (unsigned i = 0; i < 3; ++i)
            out[i] = blend->held[i];
        blend->blend_flag = 0;
    }
}
