/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "ship_abort.h"

extern const u8 ship_class_red[8], ship_class_green[8], ship_class_blue[8];

void ship_effect_glow_box(ShipEffects *ctx, const RacerResetBlock *block, const Ship *ship,
                          RacerTrailState *state, int32_t clock, int16_t page)
{
    const RacerResetEntry *entry = &block->entries[block->value];
    const VECTOR pos = entry->center;
    SVECTOR points[4];
    ship_effect_oriented_points(ctx->camera, entry, ship, 42, 0, &points[0], &points[1], &points[2],
                                &points[3]);
    const VECTOR a = {(int32_t)((uint32_t)ship->lateral_x * 18u) >> 12,
                      (int32_t)((uint32_t)ship->lateral_y * 18u) >> 12,
                      (int32_t)((uint32_t)ship->lateral_z * 18u) >> 12, 0};
    const VECTOR b = {(int32_t)((uint32_t)ship->up_axis[0] * 18u) >> 12,
                      (int32_t)((uint32_t)ship->up_axis[1] * 18u) >> 12,
                      (int32_t)((uint32_t)ship->up_axis[2] * 18u) >> 12, 0};
    const CVECTOR white = {255, 255, 255, 0}, black = {0, 0, 0, 0};
    ship_effect_axis_fan(ctx, &pos, &a, &b, 2, 12, white, white, 255);
    if (ship->cls > 7)
        abort();
    const CVECTOR body = {ship_class_red[ship->cls], ship_class_green[ship->cls],
                          ship_class_blue[ship->cls], 0};
    ship_effect_axis_fan(ctx, &pos, &a, &b, 6, 12, black, body, 255);
    Gte *g = ctx->renderer->gte;
    uint32_t xy[4];
    for (unsigned i = 0; i < 3; ++i)
        ship_gte_vector(g, i, points[i].vx, points[i].vy, points[i].vz);
    gte_execute(g, 0x4a280030);
    for (unsigned i = 0; i < 3; ++i)
        xy[i] = gte_read_data(g, 12 + i);
    ship_gte_vector(g, 0, points[3].vx, points[3].vy, points[3].vz);
    gte_execute(g, 0x4a180001);
    xy[3] = gte_read_data(g, 14);
    int32_t left = 512, top = 256, right = -1, bottom = -1;
    for (unsigned i = 0; i < 4; ++i) {
        const int32_t x = (int16_t)xy[i], y = (int16_t)(xy[i] >> 16);
        left = x < left ? x : left;
        right = x > right ? x : right;
        top = y < top ? y : top;
        bottom = y > bottom ? y : bottom;
    }
    const int32_t width = right - left, height = bottom - top;
    state->glow_box_x = (s16)left;
    state->glow_box_y = (s16)top;
    state->glow_box_width = (s16)width;
    state->glow_box_height = (s16)height;
    if (left > 0 && left < 511 - width && top > 0 && top < 255 - height && width * height != 0) {
        state->glow_box_clock = clock;
        return;
    }
    if (page == 0)
        state->glow_box_y = (s16)(state->glow_box_y + 256);
}
