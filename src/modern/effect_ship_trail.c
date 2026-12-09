/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "ship_abort.h"

static uint32_t project_trail_section(Gte *g, const SVECTOR points[4], uint32_t xy[4], bool first)
{
    if (!first) {
        ship_gte_vector(g, 0, points[3].vx, points[3].vy, points[3].vz);
        gte_execute(g, 0x4a180001);
        xy[3] = gte_read_data(g, 14);
    }
    for (unsigned i = 0; i < 3; ++i)
        ship_gte_vector(g, i, points[i].vx, points[i].vy, points[i].vz);
    gte_execute(g, 0x4a280030);
    for (unsigned i = 0; i < 3; ++i)
        xy[i] = gte_read_data(g, 12 + i);
    if (first) {
        ship_gte_vector(g, 0, points[3].vx, points[3].vy, points[3].vz);
        gte_execute(g, 0x4a180001);
        xy[3] = gte_read_data(g, 14);
    }
    return gte_read_ctrl(g, 31);
}

void ship_effect_ship_trail(ShipEffects *ctx, const Ship *ship, const RacerResetBlock *records,
                            int32_t count, int32_t fade, uint32_t *retail_packet_bytes)
{
    int32_t rate = (uint32_t)(int32_t)ship->rate[0] << 4;
    if (rate < 0)
        rate = 0u - (uint32_t)rate;
    int32_t divisor = ship->yaw_rate_limit;
    if (!divisor)
        abort();
    int32_t length = (rate >> 1) / divisor + 16, width = 12, half = fade >> 1,
            slot = records->value;
    SVECTOR points[2][4];
    uint32_t screen[2][4], flag = 0;
    int32_t colors[2][3];
    /* FUN_8014aad4 marks each new head active; reset clears every slot.
     * A nonempty ring therefore always initializes the first section. */
    const RacerResetEntry *record = &records->entries[slot];
    if (record->flag) {
        ship_effect_trail_points(ctx->camera, record, width, length, points[0]);
        flag = project_trail_section(ctx->renderer->gte, points[0], screen[0], true);
        for (unsigned a = 0; a < 3; ++a)
            colors[0][a] = (int32_t)((uint32_t)record->color[a] * (uint32_t)fade) >> 7;
    }
    for (int32_t i = 0; i < count - 1; ++i) {
        slot = (slot + 1) % count;
        record = &records->entries[slot];
        if (!record->flag)
            break;
        length -= 2;
        if (flag & 0x80460000u)
            break;
        width -= 2;
        fade = half;
        ship_effect_trail_points(ctx->camera, record, width, length, points[1]);
        flag = project_trail_section(ctx->renderer->gte, points[1], screen[1], false);
        for (unsigned a = 0; a < 3; ++a)
            colors[1][a] = (int32_t)((uint32_t)record->color[a] * (uint32_t)fade) >> 7;
        const unsigned face[4][4] = {{1, 0, 6, 1}, {2, 1, 1, 6}, {3, 2, 6, 1}, {0, 3, 1, 6}};
        ShipOrderingTag *bucket =
            ctx->renderer->ot + (gte_read_data(ctx->renderer->gte, 19) >> 6) + 5;
        for (unsigned f = 0; f < 4; ++f) {
            int16_t xy[4][2];
            CVECTOR tint[4];
            for (unsigned v = 0; v < 4; ++v) {
                unsigned side = v >> 1, index = face[f][v & 1], shift = face[f][2 + (v & 1)];
                uint32_t packed = screen[side][index];
                xy[v][0] = packed;
                xy[v][1] = packed >> 16;
                tint[v].r = colors[side][0] >> shift;
                tint[v].g = colors[side][1] >> shift;
                tint[v].b = colors[side][2] >> shift;
                tint[v].cd = 0;
            }
            POLY_G4 *p =
                ship_effect_gouraud_quad(ctx->renderer, xy, tint, true, retail_packet_bytes);
            ship_renderer_link(bucket, p);
            if (ship_scene_on) {
                /* The classic quad inherits additive ABR from the ordering table. */
                SceneEffect draw = { .kind = SCENE_EFFECT_POLY, .corners = 4, .flags = SCENE_DRAW_SEMI,
                                     .tpage = 1u << 5 };
                uint32_t classic[4];
                for (unsigned v = 0; v < 4; ++v) {
                    const SVECTOR *point = &points[v >> 1][face[f][v & 1]];
                    draw.xyz[v][0] = point->vx;
                    draw.xyz[v][1] = point->vy;
                    draw.xyz[v][2] = point->vz;
                    ship_scene_effect_rgb(&draw, v, tint[v].r | (uint32_t)tint[v].g << 8 |
                                                        (uint32_t)tint[v].b << 16);
                    classic[v] = screen[v >> 1][face[f][v & 1]];
                }
                ship_scene_effect_gte(ctx->renderer->gte, &draw,
                                      flag & 0x80460000u ? NULL : classic, "wing trail");
            }
        }
        memcpy(screen[0], screen[1], sizeof screen[0]);
        memcpy(points[0], points[1], sizeof points[0]);
    }
}
