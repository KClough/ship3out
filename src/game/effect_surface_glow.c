/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"

const TrackFace *ship_effect_surface_anchor(Gte *g, const Circuit *circuit, const Section *section, VECTOR *position)
{
    section = ship_effect_near_section(section, *position);
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1))
        ++face;
    const TrackPoint *origin = &circuit->points[face->point[0]];
    VECTOR plane = {origin->vx, origin->vy, origin->vz, 0};
    int32_t distance = ship_effect_plane_distance(g, plane, *position, face->normal);
    position->vx -= (int32_t)((uint32_t)distance * face->normal.vx) >> 12;
    position->vy -= (int32_t)((uint32_t)distance * face->normal.vy) >> 12;
    position->vz -= (int32_t)((uint32_t)distance * face->normal.vz) >> 12;
    return face;
}

static void surface_glow(ShipEffects *ctx, const Circuit *circuit, const TrackFace *face,
                         const VECTOR *position, CVECTOR color, bool record, uint32_t motion_key,
                         const ShipTrackGlow *road)
{
    Gte *g = ctx->renderer->gte;
    const TrackPoint *p1 = &circuit->points[face->point[1]], *p2 = &circuit->points[face->point[2]],
                     *p3 = &circuit->points[face->point[3]];
    VECTOR side = {p1->vx - p2->vx, p1->vy - p2->vy, p1->vz - p2->vz, 0},
           forward = {p3->vx - p2->vx, p3->vy - p2->vy, p3->vz - p2->vz, 0};
    ship_effect_normalize(g, &side);
    ship_effect_normalize(g, &forward);
    if (ship_scene_on && road && road->scene_ship) {
        /* Classic uses the single native receiver, not R's smoothed mesh. */
        const SceneEffect draw = {.kind = SCENE_EFFECT_ROAD_GLOW, .road = {
            .center = {position->vx, position->vy, position->vz}, .ship = road->scene_ship - 1,
            .across = {side.vx, side.vy, side.vz}, .along = {forward.vx, forward.vy, forward.vz},
            .rgb = {color.r / 3, color.g / 3, color.b / 3},
        }};
        ship_scene_effect_gte(g, &draw, NULL, NULL);
        if (road->step_eye) return;
    }
    const int32_t base[3] = {position->vx, position->vy, position->vz},
                  a[3] = {side.vx, side.vy, side.vz}, b[3] = {forward.vx, forward.vy, forward.vz};
    int32_t points[5][3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        points[0][axis] = base[axis];
        points[1][axis] = base[axis] + ((int32_t)(0u - (uint32_t)a[axis] * 1280) >> 12);
        points[2][axis] = base[axis] + ((int32_t)(0u - (uint32_t)b[axis] * 1280) >> 12);
        points[3][axis] = base[axis] + ((int32_t)((uint32_t)a[axis] * 1280) >> 12);
        points[4][axis] = base[axis] + ((int32_t)((uint32_t)b[axis] * 1280) >> 12);
    }
    POLY_G3 *packets = (void *)ctx->renderer->packets;
    ctx->renderer->packets += 4 * sizeof *packets;
    for (unsigned i = 0; i < 4; ++i) {
        setPolyG3(&packets[i]);
        setSemiTrans(&packets[i], 1);
    }
    const ViewObject *camera = ctx->camera->object;
    for (unsigned i = 0; i < 3; ++i)
        ship_gte_vector(g, i, (uint32_t)points[i + 1][0] + camera->x,
                           (uint32_t)points[i + 1][1] + camera->y,
                           (uint32_t)points[i + 1][2] + camera->z);
    gte_execute(g, 0x4a280030);
    uint32_t screen[5];
    for (unsigned i = 0; i < 3; ++i)
        screen[i + 1] = gte_read_data(g, 12 + i);
    ship_gte_vector(g, 0, (uint32_t)points[4][0] + camera->x, (uint32_t)points[4][1] + camera->y,
                       (uint32_t)points[4][2] + camera->z);
    gte_execute(g, 0x4a180001);
    screen[4] = gte_read_data(g, 14);
    ship_gte_vector(g, 0, (uint32_t)points[0][0] + camera->x, (uint32_t)points[0][1] + camera->y,
                       (uint32_t)points[0][2] + camera->z);
    gte_execute(g, 0x4a180001);
    screen[0] = gte_read_data(g, 14);
    int32_t depth = (int32_t)gte_read_data(g, 19) - 128;
    if (depth < 0)
        depth = 0;
    for (unsigned i = 0; i < 4; ++i) {
        POLY_G3 *packet = &packets[i];
        unsigned next = i == 3 ? 1 : i + 2;
        packet->x0 = screen[0];
        packet->y0 = screen[0] >> 16;
        packet->x1 = screen[i + 1];
        packet->y1 = screen[i + 1] >> 16;
        packet->x2 = screen[next];
        packet->y2 = screen[next] >> 16;
        packet->r0 = color.r / 3;
        packet->g0 = color.g / 3;
        packet->b0 = color.b / 3;
        packet->r1 = packet->g1 = packet->b1 = packet->r2 = packet->g2 = packet->b2 = 0;
        addPrim(&ctx->renderer->ot[depth >> 6], packet);
        if (record && ship_scene_on) {
            const unsigned corners[3] = {0, i + 1, next};
            const int32_t eye[3] = { camera->x, camera->y, camera->z };
            SceneEffect draw = { .kind = SCENE_EFFECT_POLY, .corners = 3, .flags = SCENE_DRAW_SEMI,
                .space = SCENE_EFFECT_DECAL, .tpage = 1u << 5,
                .color = {{packet->r0, packet->g0, packet->b0}} };
            if (motion_key) draw.motion_key = motion_key | i;
            /* The projectile rides above the track. Classic needs this exact
             * floor to lower its live core and fan together. Store the world
             * point and normal in the unused fourth vertices of triangles 0,1. */
            if (ship_scene_classic_live && motion_key) {
                if (i == 0) {
                    const TrackPoint plane = circuit->points[face->point[0]];
                    draw.xyz[3][0] = plane.vx;
                    draw.xyz[3][1] = plane.vy;
                    draw.xyz[3][2] = plane.vz;
                } else if (i == 1) {
                    draw.xyz[3][0] = face->normal.vx;
                    draw.xyz[3][1] = face->normal.vy;
                    draw.xyz[3][2] = face->normal.vz;
                }
            }
            for (unsigned k = 0; k < 3; k++)
                for (unsigned a = 0; a < 3; a++) draw.xyz[k][a] = (uint32_t)points[corners[k]][a] + eye[a];
            ship_scene_effect_gte(g, &draw, (const uint32_t[]){screen[0], screen[i + 1], screen[next]}, "surface glow");
        }
    }
#ifdef SHIP_DS3D
    ship_effect_drawmode(ctx->renderer, ctx->dither, 1, depth);
#endif
}

void ship_effect_surface_glow(ShipEffects *ctx, const Circuit *circuit, const TrackFace *face,
                              const VECTOR *position, CVECTOR color, bool record, uint32_t motion_key)
{
    surface_glow(ctx, circuit, face, position, color, record, motion_key, NULL);
}

void ship_effect_road_glow(ShipEffects *ctx, const ShipTrackGlow *road, const Section *section,
                           VECTOR *position, CVECTOR color)
{
    const TrackFace *face = ship_effect_surface_anchor(ctx->renderer->gte, road->circuit, section, position);
    surface_glow(ctx, road->circuit, face, position, color, false, 0, road);
}
