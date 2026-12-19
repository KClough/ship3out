/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "collision_vectors.h"
#include "scene_record.h"
#include <math.h>

#define WRAP_MUL(a, b) ((int32_t)((uint32_t)(a) * (uint32_t)(b)))
#define WRAP_ADD(a, b) ((int32_t)((uint32_t)(a) + (uint32_t)(b)))
#define WRAP_SUB(a, b) ((int32_t)((uint32_t)(a) - (uint32_t)(b)))

static const TrackFace *flat_face(const Circuit *circuit, const Section *section)
{
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1))
        ++face;
    return face;
}

/* Signed distance from `at` to the face plane, then `at` minus that along the normal. */
static VECTOR plane_offset(Gte *g, const Circuit *circuit, const TrackFace *face, VECTOR at)
{
    const TrackPoint *origin = &circuit->points[face->point[0]];
    const VECTOR point = {origin->vx, origin->vy, origin->vz, 0};
    const int32_t distance = ship_effect_plane_distance(g, point, at, face->normal);
    return (VECTOR){WRAP_MUL(distance, face->normal.vx) >> 12,
                    WRAP_MUL(distance, face->normal.vy) >> 12,
                    WRAP_MUL(distance, face->normal.vz) >> 12, 0};
}

static SceneEffect road_glint(const QuadTextureResource *texture)
{
    SceneEffect draw = {.kind = SCENE_EFFECT_ROAD_GLINT, .corners = 4,
        .flags = SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI,
        .tpage = getTPage(0, 1, texture->pixel_x, texture->pixel_y),
        .clut = getClut(texture->palette_x, texture->palette_y),
        .uv = {texture->u_top_left[0] | texture->v_top_left[0] << 8,
               texture->u_top_right[0] | texture->v_top_right[0] << 8,
               texture->u_bottom_left[0] | texture->v_bottom_left[0] << 8,
               texture->u_bottom_right[0] | texture->v_bottom_right[0] << 8},
    };
    return draw;
}

/* Sample in the original order. The road angle scales the displacement,
 * but neither the angle nor projection determines which randoms are drawn. */
ShipRoadSparks ship_effect_road_sparks(const ShipTrackGlow *in)
{
    ShipRoadSparks sparks = {0};
    if (!in->starting)
        for (unsigned i = 0; i < 3; ++i) sparks.along[i] = ship_effect_random(in->random);
    for (unsigned i = 0; i < 3; ++i) {
        sparks.sign[i] = ship_effect_random(in->random) & 1 ? 1 : -1;
        ship_effect_random(in->random);
        if (!in->starting || in->countdown_camera)
            sparks.jitter[i] = (ship_effect_random(in->random) & 0x3f) - 0x20;
    }
    return sparks;
}

/* 800f6e04: RTPS of the low halfwords under the caller's GTE state. */
static void spark(ShipEffects *ctx, const ShipTrackGlow *in, VECTOR at, const int32_t offset[3],
                  unsigned index, const ShipRoadSparks *sparks, int32_t red, int32_t green, int32_t blue)
{
    Gte *g = ctx->renderer->gte;
    const int32_t sign = sparks->sign[index];
    if (!in->step_eye) {
        ship_gte_vector(g, 0, WRAP_ADD(at.vx, offset[0]), WRAP_ADD(at.vy, offset[1]), WRAP_ADD(at.vz, offset[2]));
        gte_execute(g, SHIP_GTE_RTPS);
    }
    if (!in->starting || in->countdown_camera) {
        const int32_t jitter = sparks->jitter[index];
        int32_t *channels[3] = {&red, &green, &blue};
        for (unsigned i = 0; i < 3; ++i) {
            const int32_t value = *channels[i] + jitter;
            *channels[i] = value < 0 ? 0 : value > 255 ? 255 : value;
        }
    }
    if (ship_scene_on && in->scene_ship) {
        SceneEffect draw = road_glint(ctx->event_texture);
        draw.motion_key = SCENE_EFFECT_KEY_GLINT | ((in->scene_ship - 1) * SCENE_ROAD_GLINTS + index);
        draw.glint.center[0] = at.vx;
        draw.glint.center[1] = at.vy;
        draw.glint.center[2] = at.vz;
        draw.glint.size_jitter = sign;
        draw.color[0][0] = red;
        draw.color[0][1] = green;
        draw.color[0][2] = blue;
        ship_scene_effect_gte(g, &draw, NULL, NULL);
        if (in->step_eye) return;
    }
    const uint32_t screen = gte_read_data(g, 14);
    int32_t depth = (int32_t)gte_read_data(g, 19);
    if (!depth)
        depth = 1;
    int32_t dot = 6 - (depth >> 8) + sign;
    if (dot < 2)
        dot = 2;
    depth -= 128;
    if (depth < 0)
        depth = 0;
    ship_effect_screen_sprite(ctx, (int16_t)screen, (int16_t)(screen >> 16), depth, dot * 2,
                              (CVECTOR){(uint8_t)red, (uint8_t)green, (uint8_t)blue, 0}, 255, NULL);
}

void ship_effect_track_glow(ShipEffects *ctx, const ShipTrackGlow *in, const Section *section,
                            const VECTOR *position, CVECTOR color)
{
    Gte *g = ctx->renderer->gte;
    const Circuit *circuit = in->circuit;
    const ViewObject *view = ctx->camera->object;
    const int32_t *offset = in->step_eye ? in->step_eye : (const int32_t[]){view->x, view->y, view->z};
    const Section *eye_section = in->step_eye ? in->step_section : ctx->camera->section;
    const VECTOR camera = {WRAP_SUB(0, offset[0]), WRAP_SUB(0, offset[1]), WRAP_SUB(0, offset[2]), 0};
    const VECTOR camera_drop = plane_offset(g, circuit, flat_face(circuit, eye_section), camera);
    VECTOR endpoint = {WRAP_SUB(camera.vx, camera_drop.vx), WRAP_SUB(camera.vy, camera_drop.vy),
                       WRAP_SUB(camera.vz, camera_drop.vz), 0};
    const VECTOR ship_drop = plane_offset(g, circuit, flat_face(circuit, section), *position);
    VECTOR direction = {WRAP_SUB(position->vx, camera.vx), WRAP_SUB(position->vy, camera.vy),
                        WRAP_SUB(position->vz, camera.vz), 0};
    VECTOR projected = {
        WRAP_SUB(WRAP_ADD(WRAP_SUB(position->vx, ship_drop.vx), camera_drop.vx), camera.vx),
        WRAP_SUB(WRAP_ADD(WRAP_SUB(position->vy, ship_drop.vy), camera_drop.vy), camera.vy),
        WRAP_SUB(WRAP_ADD(WRAP_SUB(position->vz, ship_drop.vz), camera_drop.vz), camera.vz), 0};
    ship_effect_normalize(g, &direction);
    ship_effect_normalize(g, &projected);
    int32_t weight = WRAP_ADD(WRAP_ADD(WRAP_MUL(direction.vx, projected.vx),
                                       WRAP_MUL(direction.vy, projected.vy)),
                              WRAP_MUL(direction.vz, projected.vz));
    const int32_t magnitude = WRAP_MUL(ship_vector_magnitude(direction, g),
                                       ship_vector_magnitude(projected, g)) >> 12;
    /* MIPS div: INT32_MIN / -1 leaves INT32_MIN, as the wrapped negation does. */
    weight = !magnitude ? 0 : magnitude == -1 ? WRAP_SUB(0, weight) : weight / magnitude;
    if (weight < 0)
        weight = WRAP_SUB(0, weight);
    if (weight < 3584)
        weight = 3584;
    if (weight > 4096)
        weight = 4096;
    weight -= 3584;
    const int32_t ship[3] = {position->vx, position->vy, position->vz},
                  eye[3] = {camera.vx, camera.vy, camera.vz};
    int32_t middle[3], draw[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        const int32_t scaled = WRAP_MUL(WRAP_SUB(eye[axis], ship[axis]) >> 1, weight);
        middle[axis] = WRAP_ADD(scaled >> 9, ship[axis]);
        draw[axis] = WRAP_ADD(scaled >> 10, ship[axis]);
    }
    VECTOR glow = {draw[0], draw[1], draw[2], 0};
    ship_effect_road_glow(ctx, in, section, &glow, color);
    if (!in->sparks)
        return;
    VECTOR midpoint = {middle[0], middle[1], middle[2], 0};
    const VECTOR drop = plane_offset(g, circuit,
        flat_face(circuit, ship_effect_near_section(section, midpoint)), midpoint);
    midpoint = (VECTOR){WRAP_SUB(midpoint.vx, drop.vx), WRAP_SUB(midpoint.vy, drop.vy),
                        WRAP_SUB(midpoint.vz, drop.vz), 0};
    int32_t along[3];
    const ShipRoadSparks sparks = ship_effect_road_sparks(in);
    if (!in->starting) {
        if (!weight)
            weight = 1;
        for (unsigned i = 0; i < 3; ++i)
            along[i] = sparks.along[i] % weight - (weight >> 1);
    } else {
        for (unsigned i = 0; i < 3; ++i)
            along[i] = weight + (int32_t)i * 256 - (weight >> 1);
    }
    endpoint = (VECTOR){WRAP_SUB(endpoint.vx, midpoint.vx) >> 1,
                        WRAP_SUB(endpoint.vy, midpoint.vy) >> 1,
                        WRAP_SUB(endpoint.vz, midpoint.vz) >> 1, 0};
    for (unsigned i = 0; i < 3; ++i)
        spark(ctx, in,
              (VECTOR){WRAP_ADD(midpoint.vx, WRAP_MUL(endpoint.vx, along[i]) >> 10),
                       WRAP_ADD(midpoint.vy, WRAP_MUL(endpoint.vy, along[i]) >> 10),
                       WRAP_ADD(midpoint.vz, WRAP_MUL(endpoint.vz, along[i]) >> 10), 0}, offset, i, &sparks,
              color.r >> 1, color.g >> 1, color.b >> 1);
}

static double section_distance(const Section *section, const VECTOR *point)
{
    const double x = (double)section->pos[0] - point->vx;
    const double y = (double)section->pos[1] - point->vy;
    const double z = (double)section->pos[2] - point->vz;
    return x * x + y * y + z * z;
}

static void road_drop(double drop[3], const Circuit *circuit, const Section *section, const VECTOR *point)
{
    const TrackPoint *origin = &circuit->points[flat_face(circuit, section)->point[0]];
    float normal[3];
    ship_effect_floor_normal(circuit, section, point, normal);
    const double distance = (((double)point->vx - origin->vx) * normal[0] +
                             ((double)point->vy - origin->vy) * normal[1] +
                             ((double)point->vz - origin->vz) * normal[2]) * (1.0 / (4096 * 4096));
    for (unsigned a = 0; a < 3; ++a) drop[a] = distance * normal[a];
}

/* Follow the circuit toward the footprint without selecting a stacked,
 * unrelated road. */
static const Section *near_road(const Section *section, const VECTOR *center)
{
    double distance = section_distance(section, center);
    for (;;) {
        const Section *best = section;
        const Section *adjacent[] = {section->prev, section->next, section->branch};
        for (unsigned i = 0; i < sizeof adjacent / sizeof *adjacent; ++i) {
            if (!adjacent[i]) continue;
            const double d = section_distance(adjacent[i], center);
            if (d < distance) {
                distance = d;
                best = adjacent[i];
            }
        }
        if (best == section) break;
        section = best;
    }
    return section;
}

static void fan_axis(int16_t out[3], const TrackPoint *end, const TrackPoint *origin)
{
    const double x = (double)end->vx - origin->vx, y = (double)end->vy - origin->vy,
                 z = (double)end->vz - origin->vz;
    const double length = sqrt(x * x + y * y + z * z);
    const double scale = length > 0 ? 4096 / length : 0;
    out[0] = (int16_t)lround(x * scale);
    out[1] = (int16_t)lround(y * scale);
    out[2] = (int16_t)lround(z * scale);
}

static void record_road_glow(const SceneEffectCamera *camera, const Circuit *circuit,
                             const Section *section, VECTOR center, unsigned ship, CVECTOR color)
{
    section = near_road(section, &center);
    const TrackFace *face = flat_face(circuit, section);
    const TrackPoint *p = circuit->points;
    SceneEffect draw = {.kind = SCENE_EFFECT_ROAD_GLOW, .road = {
        .center = {center.vx, center.vy, center.vz}, .ship = ship,
        .rgb = {color.r / 3, color.g / 3, color.b / 3},
    }};
    fan_axis(draw.road.across, &p[face->point[1]], &p[face->point[2]]);
    fan_axis(draw.road.along, &p[face->point[3]], &p[face->point[2]]);
    const Section *receivers[] = {section, section->prev, section->next, section->branch};
    for (unsigned i = 0; i < sizeof receivers / sizeof *receivers; ++i) {
        if (!receivers[i]) continue;
        draw.road.first[i] = receivers[i]->face;
        draw.road.count[i] = receivers[i]->face_count;
    }
    ship_scene_effect(camera, &draw, NULL, NULL);
}

/* Lift shallow intersections with the adjacent road only. The sprite still
 * goes through the normal depth test, including against other track levels. */
static void glint_clear_road(const Circuit *circuit, const Section *section, VECTOR *center)
{
    const TrackFace *face = flat_face(circuit, near_road(section, center));
    const TrackPoint *p = &circuit->points[face->point[0]];
    const Normal n = face->normal;
    const double d = (((double)center->vx - p->vx) * n.vx + ((double)center->vy - p->vy) * n.vy +
                      ((double)center->vz - p->vz) * n.vz) / 4096;
    if (d > -96 && d < 24) {
        const double lift = fmin(24 - d, (d + 96) * 2) / 4096;
        center->vx += (int32_t)lround(n.vx * lift);
        center->vy += (int32_t)lround(n.vy * lift);
        center->vz += (int32_t)lround(n.vz * lift);
    }
}

/* Rank the random samples along the ray so interpolation doesn't make
 * glints cross and clump on the way to otherwise separated positions. */
static void glint_arrangement(int32_t point[SCENE_ROAD_GLINTS], uint32_t *random)
{
    for (unsigned i = 0; i < SCENE_ROAD_GLINTS; i++) {
        const int32_t sample = ship_effect_random(random);
        unsigned j = i;
        while (j && point[j - 1] > sample) {
            point[j] = point[j - 1];
            --j;
        }
        point[j] = sample;
    }
}

void ship_effect_track_reflection(const ShipEffects *ctx, const Circuit *circuit, const Section *section,
                                  const Section *eye_section, const int32_t eye_offset[3],
                                  const VECTOR *nozzle, unsigned ship, CVECTOR color,
                                  uint32_t tick, unsigned substep, unsigned steps)
{
    const VECTOR eye = {WRAP_SUB(0, eye_offset[0]), WRAP_SUB(0, eye_offset[1]), WRAP_SUB(0, eye_offset[2]), 0};
    double eye_drop[3], ship_drop[3];
    road_drop(eye_drop, circuit, eye_section, &eye);
    road_drop(ship_drop, circuit, section, nozzle);

    /* Classic's view-angle weighting, without GTE direction quantization. */
    const int32_t from[3] = {nozzle->vx, nozzle->vy, nozzle->vz};
    const double ray[3] = {(double)eye.vx - from[0], (double)eye.vy - from[1], (double)eye.vz - from[2]};
    double aa = 0, bb = 0, ab = 0;
    for (unsigned a = 0; a < 3; ++a) {
        const double flat = ray[a] + ship_drop[a] - eye_drop[a];
        aa += ray[a] * ray[a];
        bb += flat * flat;
        ab += ray[a] * flat;
    }
    const double along = aa && bb ? fmin(0.25, fmax(0, 2 * fabs(ab) / sqrt(aa * bb) - 1.75)) : 0;
    const SceneEffectCamera camera = ship_scene_effect_camera(ctx->renderer->gte);
    const VECTOR glow = {(int32_t)lround(from[0] + ray[0] * along), (int32_t)lround(from[1] + ray[1] * along),
                         (int32_t)lround(from[2] + ray[2] * along), 0};
    record_road_glow(&camera, circuit, section, glow, ship, color);

    const VECTOR midpoint = {(int32_t)lround(from[0] + ray[0] * 2 * along),
                             (int32_t)lround(from[1] + ray[1] * 2 * along),
                             (int32_t)lround(from[2] + ray[2] * 2 * along), 0};
    section = near_road(section, &midpoint);
    double drop[3];
    road_drop(drop, circuit, section, &midpoint);
    const double middle[] = {midpoint.vx - drop[0], midpoint.vy - drop[1], midpoint.vz - drop[2]};
    const double to_eye[] = {eye.vx - eye_drop[0] - middle[0], eye.vy - eye_drop[1] - middle[1],
                             eye.vz - eye_drop[2] - middle[2]};
    /* Use one layout on the grid and at speed. Move the same three glints
     * between successive PAL arrangements instead of teleporting them. */
    const uint32_t seed = (ship + 1) * UINT32_C(0x85ebca6b);
    uint32_t prior = tick * UINT32_C(0x9e3779b9) ^ seed;
    uint32_t random = (tick + 1) * UINT32_C(0x9e3779b9) ^ seed;
    int32_t from_samples[SCENE_ROAD_GLINTS], to_samples[SCENE_ROAD_GLINTS];
    glint_arrangement(from_samples, &prior);
    glint_arrangement(to_samples, &random);
    const double phase = substep ? (double)substep / steps : 0;
    /* Scale fixed uniform samples rather than changing a modulo divisor
     * as the camera angle changes between substeps. */
    double offset[SCENE_ROAD_GLINTS];
    for (unsigned i = 0; i < SCENE_ROAD_GLINTS; i++)
        offset[i] = along * ((from_samples[i] + (to_samples[i] - from_samples[i]) * phase) / 32768 - 0.5);

    /* Brightness and size get their own sample at every simulation step.
     * Keep the PAL endpoints for spacing independent of this phase seed. */
    random ^= substep * UINT32_C(0x27d4eb2d);

    SceneEffect draw = road_glint(ctx->event_texture);
    for (unsigned i = 0; i < SCENE_ROAD_GLINTS; i++) {
        VECTOR center = {(int32_t)lround(middle[0] + to_eye[0] * offset[i]),
                         (int32_t)lround(middle[1] + to_eye[1] * offset[i]),
                         (int32_t)lround(middle[2] + to_eye[2] * offset[i]), 0};
        glint_clear_road(circuit, section, &center);
        draw.motion_key = SCENE_EFFECT_KEY_GLINT | (ship * SCENE_ROAD_GLINTS + i);
        draw.glint.center[0] = center.vx;
        draw.glint.center[1] = center.vy;
        draw.glint.center[2] = center.vz;
        draw.glint.size_jitter = ship_effect_random(&random) & 1 ? 1 : -1;
        ship_effect_random(&random);
        const int32_t jitter = (ship_effect_random(&random) & 63) - 32;
        const int32_t rgb[] = {(color.r >> 1) + jitter, (color.g >> 1) + jitter, (color.b >> 1) + jitter};
        for (unsigned a = 0; a < 3; a++)
            draw.color[0][a] = rgb[a] < 0 ? 0 : rgb[a] > 255 ? 255 : rgb[a];
        ship_scene_effect(&camera, &draw, NULL, NULL);
    }
}
