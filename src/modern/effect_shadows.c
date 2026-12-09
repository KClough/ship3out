/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include <math.h>
static void shadow_grid(ShipEffects *ctx, const int16_t screen[4][2])
{
    int32_t left_x, middle_x, middle_y, center_x, left_mid_x, center_top_x, left_y, bottom_mid_y,
        right_y, right_mid_y, right_mid_x, right_x, bottom_mid_x, grid_temp0, grid_temp1,
        screen_x2 = screen[2][0], screen_y2, x44, y44;
    ctx->scratch[0] = screen[0][0];
    ctx->scratch[4] = screen[1][0];
    ctx->scratch[24] = screen[3][0];
    ctx->scratch[128] = screen[0][1];
    ctx->scratch[132] = screen[1][1];
    ctx->scratch[152] = screen[3][1];
    left_x = ctx->scratch[0];
    right_x = ctx->scratch[4];
    left_y = ctx->scratch[128];
    right_y = ctx->scratch[132];
    x44 = ctx->scratch[24];
    y44 = ctx->scratch[152];
    middle_x = (left_x + right_x) >> 1;
    middle_y = (left_y + right_y) >> 1;
    left_mid_x = (left_x + screen_x2) >> 1;
    right_mid_x = (right_x + x44) >> 1;
    right_mid_y = (right_y + y44) >> 1;
    bottom_mid_x = (screen_x2 + x44) >> 1;
    center_x = (left_mid_x + right_mid_x) >> 1;
    grid_temp0 = (left_x + middle_x) >> 1;
    grid_temp1 = (left_y + middle_y) >> 1;
    left_x = (left_x + left_mid_x) >> 1;
    center_top_x = middle_x + center_x;
    ctx->scratch[20] = screen_x2;
    screen_y2 = screen[2][1];
    center_top_x >>= 1;
    ctx->scratch[1] = grid_temp0;
    grid_temp0 = (left_mid_x + center_x) >> 1;
    ctx->scratch[5] = left_x;
    left_x = (left_x + center_top_x) >> 1;
    ctx->scratch[2] = middle_x;
    middle_x = (middle_x + right_x) >> 1;
    ctx->scratch[11] = grid_temp0;
    grid_temp0 = (middle_y + right_y) >> 1;
    right_x = (right_x + right_mid_x) >> 1;
    right_y = (right_y + right_mid_y) >> 1;
    ctx->scratch[7] = center_top_x;
    center_top_x = (center_top_x + right_x) >> 1;
    ctx->scratch[10] = left_mid_x;
    left_mid_x = (left_mid_x + screen_x2) >> 1;
    screen_x2 = (screen_x2 + bottom_mid_x) >> 1;
    ctx->scratch[130] = middle_y;
    ctx->scratch[14] = right_mid_x;
    ctx->scratch[142] = right_mid_y;
    ctx->scratch[22] = bottom_mid_x;
    ctx->scratch[12] = center_x;
    ctx->scratch[129] = grid_temp1;
    ctx->scratch[6] = left_x;
    ctx->scratch[3] = middle_x;
    ctx->scratch[131] = grid_temp0;
    ctx->scratch[9] = right_x;
    left_x = (left_y + screen_y2) >> 1;
    bottom_mid_y = (screen_y2 + y44) >> 1;
    middle_x = (left_x + right_mid_y) >> 1;
    left_y = (left_y + left_x) >> 1;
    middle_y = (middle_y + middle_x) >> 1;
    grid_temp0 = (left_x + middle_x) >> 1;
    ctx->scratch[133] = left_y;
    left_y = (left_y + middle_y) >> 1;
    ctx->scratch[148] = screen_y2;
    ctx->scratch[138] = left_x;
    ctx->scratch[150] = bottom_mid_y;
    ctx->scratch[140] = middle_x;
    ctx->scratch[135] = middle_y;
    ctx->scratch[139] = grid_temp0;
    grid_temp0 = (center_x + right_mid_x) >> 1;
    grid_temp1 = (middle_x + right_mid_y) >> 1;
    middle_y = (middle_y + right_y) >> 1;
    left_x = (left_x + screen_y2) >> 1;
    center_x = (center_x + bottom_mid_x) >> 1;
    middle_x = (middle_x + bottom_mid_y) >> 1;
    screen_y2 = (screen_y2 + bottom_mid_y) >> 1;
    ctx->scratch[134] = left_y;
    ctx->scratch[137] = right_y;
    ctx->scratch[15] = left_mid_x;
    left_mid_x = (left_mid_x + center_x) >> 1;
    ctx->scratch[143] = left_x;
    left_x = (left_x + middle_x) >> 1;
    right_mid_x = (right_mid_x + x44) >> 1;
    right_mid_y = (right_mid_y + y44) >> 1;
    bottom_mid_x = (bottom_mid_x + x44) >> 1;
    bottom_mid_y = (bottom_mid_y + y44) >> 1;
    ctx->scratch[17] = center_x;
    center_x = (center_x + right_mid_x) >> 1;
    ctx->scratch[145] = middle_x;
    middle_x = (middle_x + right_mid_y) >> 1;
    ctx->scratch[141] = grid_temp1;
    ctx->scratch[13] = grid_temp0;
    ctx->scratch[8] = center_top_x;
    ctx->scratch[136] = middle_y;
    ctx->scratch[21] = screen_x2;
    ctx->scratch[149] = screen_y2;
    ctx->scratch[16] = left_mid_x;
    ctx->scratch[144] = left_x;
    ctx->scratch[19] = right_mid_x;
    ctx->scratch[147] = right_mid_y;
    ctx->scratch[23] = bottom_mid_x;
    ctx->scratch[151] = bottom_mid_y;
    ctx->scratch[18] = center_x;
    ctx->scratch[146] = middle_x;
}

static const TrackFace *floor_face(const Circuit *circuit, const Section *section)
{
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1))
        ++face;
    return face;
}

/* How far p is from a's center towards b's; unclamped. */
static double section_progress(const Section *a, const Section *b, const double p[3])
{
    double along = 0, length = 0;
    for (unsigned i = 0; i < 3; i++) {
        const double d = (double)b->pos[i] - a->pos[i];
        along += (p[i] - a->pos[i]) * d;
        length += d * d;
    }
    return length ? along / length : 0;
}

void ship_effect_floor_normal(const Circuit *circuit, const Section *from, const VECTOR *position, float out[3])
{
    const double p[3] = {position->vx, position->vy, position->vz};
    const Section *to = from->next;
    double t = section_progress(from, to, p);
    if (t < 0) {
        to = from;
        from = from->prev;
        t = section_progress(from, to, p);
    }
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const Normal *a = &floor_face(circuit, from)->normal, *b = &floor_face(circuit, to)->normal;
    out[0] = (float)(a->vx + (b->vx - a->vx) * t);
    out[1] = (float)(a->vy + (b->vy - a->vy) * t);
    out[2] = (float)(a->vz + (b->vz - a->vz) * t);
}

static void scene_shadow(const Circuit *circuit, const Ship *ship, const POLY_FT4 quads[16],
                         unsigned id, int intensity, int later)
{
    const Section *section = ship->section;
    const Section *receivers[SCENE_SHADOW_SECTIONS] = { section, section->prev, section->next, section->branch };
    float normal[3];
    ship_effect_floor_normal(circuit, section, &ship->pos, normal);
    SceneShadow shadow = {
        .ship = id, .normal = {(int16_t)lroundf(normal[0]), (int16_t)lroundf(normal[1]), (int16_t)lroundf(normal[2])},
        .center = {ship->pos.vx, ship->pos.vy, ship->pos.vz},
        .uv = { ship_asset_u16(&quads[0].u0), ship_asset_u16(&quads[15].u3) },
        .tpage = quads[0].tpage, .clut = quads[0].clut,
        .rgb = { quads[0].r0, quads[0].g0, quads[0].b0 },
    };
    if (intensity >= 0) shadow.rgb[0] = shadow.rgb[1] = shadow.rgb[2] = intensity;
    memcpy(shadow.next_rgb, shadow.rgb, sizeof shadow.rgb);
    if (later >= 0) shadow.next_rgb[0] = shadow.next_rgb[1] = shadow.next_rgb[2] = later;
    const int32_t side[3] = {ship->lateral_x, ship->lateral_y, ship->lateral_z};
    for (unsigned a = 0; a < 3; a++) {
        shadow.across[a] = ((int64_t)side[a] * 25) >> 8;
        shadow.aft[a] = -(((int64_t)ship->dir[a] * 25) >> 8);
    }
    for (unsigned i = 0; i < SCENE_SHADOW_SECTIONS; i++) {
        if (!receivers[i]) continue;
        shadow.first[i] = receivers[i]->face;
        shadow.count[i] = receivers[i]->face_count;
    }
    ship_scene_shadow(&shadow);
}

static void check_shadow(const Gte *gte, const ViewObject *camera, const int32_t corners[4][3],
                         const int16_t screen[4][2])
{
    const SceneEffectCamera view = ship_scene_effect_camera(gte);
    const int32_t eye[3] = {camera->x, camera->y, camera->z};
    SceneEffect draw = { .kind = SCENE_EFFECT_POLY, .corners = 4 };
    uint32_t xy[4];
    for (unsigned k = 0; k < 4; k++) {
        for (unsigned a = 0; a < 3; a++) draw.xyz[k][a] = (uint32_t)corners[k][a] + (uint32_t)eye[a];
        xy[k] = (uint16_t)screen[k][0] | (uint32_t)(uint16_t)screen[k][1] << 16;
    }
    ship_scene_effect_verify(&view, &draw, xy, "shadow");
}

void ship_effect_shadows(ShipEffects *ctx, const ShipShadowEffects *state, Ship *ships)
{
    Gte *g = ctx->renderer->gte;
    unsigned mask = state->racers[state->active->ship_index].local_view_slot == 1 ? 2 : 32;
    for (unsigned index = 0; index < state->count; ++index) {
        unsigned id = state->order[index];
        Ship *ship = &ships[id];
        uint32_t flags = ship->flags_ec;
        if (((flags & 0x10000) && id != state->active->ship_index) ||
            (id == state->active->ship_index && (ship->flags & 0x10004)) ||
            (flags & (0x2000 | 0x8000)) || (ship->flags & 0x10))
            continue;
        const bool classic = ship->view_mask & mask;
        const bool record = ship_scene_on && ship_scene_in_range(ship->pos.vx, ship->pos.vy, ship->pos.vz);
        if (!classic && !record) continue;
        ShipShadow *shadow = &state->shadows[id];
        const int intensity = id != state->active->ship_index ? -1 :
            flags & 0x10000 ? ((rsin((int32_t)state->phase[id] * 256) >> 7) + 32) & 255 : 128;
        /* PAL 2X-8X: the cloaked player's shadow pulse ramps to the next
         * update's phase (to be validated). */
        const int later = intensity < 0 || !(flags & 0x10000) ? intensity :
            ((rsin((int32_t)(int16_t)(state->phase[id] + state->phase_step) * 256) >> 7) + 32) & 255;
        if (classic && intensity >= 0) {
            shadow->intensity = intensity;
            for (unsigned bank = 0; bank < 3; ++bank)
                for (unsigned i = 0; i < 16; ++i) {
                    POLY_FT4 *packet = &shadow->quads[bank][i];
                    packet->r0 = packet->g0 = packet->b0 = intensity;
                    packet->code = 0x2e;
                }
        }
        POLY_FT4 *quads = shadow->quads[state->buffer];
        if (record) scene_shadow(state->circuit, ship, quads, id, intensity, later);
        if (!classic) continue;
        const TrackFace *face = floor_face(state->circuit, ship->section);
        int32_t corners[4][3];
        const int32_t side[3] = {ship->lateral_x, ship->lateral_y, ship->lateral_z};
        const int32_t position[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
        for (unsigned a = 0; a < 3; ++a) {
            int32_t forward = (int32_t)((uint32_t)ship->dir[a] * 25) >> 8,
                    across = (int32_t)((uint32_t)side[a] * 25) >> 8;
            corners[0][a] = position[a] + forward - across;
            corners[1][a] = position[a] + forward + across;
            corners[2][a] = position[a] - forward - across;
            corners[3][a] = position[a] - forward + across;
        }
        const int32_t normal[3] = {face->normal.vx, face->normal.vy, face->normal.vz};
        for (unsigned a = 0; a < 3; ++a)
            gte_write_data(g, 9 + a, (uint16_t)normal[a]);
        gte_execute(g, 0x4aa80428);
        int32_t magnitude = gte_read_data(g, 25) + gte_read_data(g, 26) + gte_read_data(g, 27);
        if (!magnitude)
            magnitude = 1;
        const TrackPoint *origin = &state->circuit->points[face->point[0]];
        const int32_t plane[3] = {origin->vx, origin->vy, origin->vz};
        for (unsigned i = 0; i < 4; ++i) {
            uint32_t dot = 0;
            for (unsigned a = 0; a < 3; ++a)
                dot += (uint32_t)(plane[a] - corners[i][a]) * normal[a];
            int32_t distance = (int32_t)(0u - dot) / magnitude;
            for (unsigned a = 0; a < 3; ++a)
                corners[i][a] -= (int32_t)((uint32_t)distance * normal[a]) >> 12;
        }
        int16_t screen[4][2];
        int32_t depth[3];
        const ViewObject *camera = ctx->camera->object;
        ship_gte_vector(g, 0, (uint32_t)corners[3][0] + camera->x,
                           (uint32_t)corners[3][1] + camera->y,
                           (uint32_t)corners[3][2] + camera->z);
        gte_execute(g, 0x4a180001);
        if (gte_read_ctrl(g, 31) & 0x80460000u)
            continue;
        uint32_t xy = gte_read_data(g, 14);
        screen[3][0] = xy;
        screen[3][1] = xy >> 16;
        for (unsigned i = 0; i < 3; ++i) {
            ship_gte_vector(g, 0, (uint32_t)corners[i][0] + camera->x,
                               (uint32_t)corners[i][1] + camera->y,
                               (uint32_t)corners[i][2] + camera->z);
            gte_execute(g, 0x4a180001);
            xy = gte_read_data(g, 14);
            screen[i][0] = xy;
            screen[i][1] = xy >> 16;
            depth[i] = gte_read_data(g, 19);
        }
        if (ship_scene_check_projection()) check_shadow(g, camera, corners, screen);
        shadow_grid(ctx, screen);
        for (unsigned row = 0; row < 4; ++row) {
            DR_MODE *mode = (void *)ctx->renderer->packets;
            ctx->renderer->packets += sizeof *mode;
            setlen(mode, 2);
            mode->code[0] = state->enabled | 0xe1000420u;
            mode->code[1] = 0;
            for (unsigned col = 0; col < 4; ++col) {
                POLY_FT4 *packet = &quads[row * 4 + col];
                unsigned at = row * 5 + col;
                packet->x0 = ctx->scratch[at];
                packet->y0 = ctx->scratch[128 + at];
                packet->x1 = ctx->scratch[at + 1];
                packet->y1 = ctx->scratch[129 + at];
                packet->x2 = ctx->scratch[at + 5];
                packet->y2 = ctx->scratch[133 + at];
                packet->x3 = ctx->scratch[at + 6];
                packet->y3 = ctx->scratch[134 + at];
            }
            int32_t selected = depth[row == 3 ? 2 : row];
            ship_effect_drawmode(ctx->renderer, ctx->dither, 1, selected);
            ShipOrderingTag *head = &ctx->renderer->ot[selected >> 6];
            addPrim(head, mode);
            for (unsigned col = 0; col < 4; ++col)
                addPrim(head, &quads[row * 4 + col]);
        }
    }
}
