/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "scene_submit.h"
#include "wipe/gpu.h"
#include "scene_record.h"
#include <string.h>

static void scene_vertex(Gte *gte, const SVECTOR *vertex)
{
    u32 xy = (u16)vertex->vx | ((u32)(u16)vertex->vy << 16);
    u32 z = (u16)vertex->vz | ((u32)(u16)vertex->pad << 16);
    gte_write_data(gte, 0, xy);
    gte_write_data(gte, 1, z);
}

static void record_sky(const ShipRenderer *renderer, const GridPrimitiveSet *rec, const MATRIX *view, int cell)
{
    const uint64_t start = ship_scene_time();
    SceneSky sky = { .head = { SCENE_SKY, 0, sizeof sky },
        .cell = cell & 63,
        .screen = gte_read_ctrl(renderer->gte, 26),
        .azimuth = scene_grid_azimuth_offset,
        .geometry = { (int32_t)gte_read_ctrl(renderer->gte, 24) >> 16,
                      (int32_t)gte_read_ctrl(renderer->gte, 25) >> 16 } };
    for (unsigned k = 0; k < 9; k++) sky.rotation[k] = view->m[k / 3][k % 3];
    for (unsigned k = 0; k < 3; k++) sky.translation[k] = view->t[k];
    ship_scene_record_sky(rec, &sky);
    ship_scene_timed(start);
}

void ship_scene_record_sky(const GridPrimitiveSet *rec, const SceneSky *snapshot)
{
    const SceneSky sky = *snapshot;
    const int cell = sky.cell;
    ship_scene_sky(&sky);
    if (ship_scene_classic) {
        ship_scene_classic_sky(rec,scene_sky_vertices,scene_sky_colors);
        return;
    }

    const bool check = ship_scene_check_projection();
    Gte gte;
    if (check) {
        gte = (Gte){ 0 };
        for (unsigned i = 0; i < 5; i++) {
            const uint32_t hi = i == 4 ? 0 : (uint16_t)sky.rotation[i * 2 + 1];
            gte_write_ctrl(&gte, i, (uint16_t)sky.rotation[i * 2] | hi << 16);
        }
        for (unsigned i = 0; i < 3; i++) gte_write_ctrl(&gte, i + 5, sky.translation[i]);
        for (unsigned i = 0; i < 2; i++) gte_write_ctrl(&gte, i + 24, (uint32_t)(uint16_t)sky.geometry[i] << 16);
        gte_write_ctrl(&gte, 26, sky.screen);
    }
    for (int row = 0; row < SCENE_SKY_SECTORS; row++) {
        const unsigned color0 = (row + cell) & 63, color1 = (color0 + 1) & 63;
        const bool retail = row < SCENE_SKY_ROWS;
        const SVECTOR *rows[2];
        for (int i = 0; i < 2; i++) {
            const int at = (row + i) & 63;
            rows[i] = at <= SCENE_SKY_ROWS ? scene_sky_vertices[at] :
                ship_sky_extension[at - SCENE_SKY_ROWS - 1];
        }
        for (unsigned col = 0; col < SCENE_SKY_COLUMNS; col++) {
            const unsigned at = col < 7 ? col : 8;
            const SVECTOR *corner[4] = { &rows[0][at], &rows[0][at + 1], &rows[1][at], &rows[1][at + 1] };
            SceneDraw draw = { .corners = 4 };
            const void *xy[4];
            if (col == 7) {
                /* UVs, page and CLUT were assigned at resource load, not
                 * produced by projection. */
                const POLY_FT4 *strip = &rec->strip[color0];
                draw.flags = SCENE_DRAW_TEXTURED;
                draw.tpage = strip->tpage;
                draw.clut = strip->clut;
                const uint8_t *uv[4] = { &strip->u0, &strip->u1, &strip->u2, &strip->u3 };
                for (unsigned k = 0; k < 4; k++) {
                    draw.uv[k] = uv[k][0] | (uint16_t)uv[k][1] << 8;
                    memcpy(draw.color[k], &strip->r0, 3);
                }
                if (check && retail) {
                    xy[0] = &strip->x0; xy[1] = &strip->x1; xy[2] = &strip->x2; xy[3] = &strip->x3;
                }
            } else {
                for (unsigned k = 0; k < 4; k++)
                    memcpy(draw.color[k], &scene_sky_colors[k < 2 ? color0 : color1][col + (k & 1)], 3);
                if (check && retail) {
                    const POLY_G4 *grid = &rec->grid[row][col];
                    xy[0] = &grid->x0; xy[1] = &grid->x1; xy[2] = &grid->x2; xy[3] = &grid->x3;
                }
            }
            int32_t xyz[4][3];
            for (unsigned k = 0; k < 4; k++) {
                xyz[k][0] = corner[k]->vx; xyz[k][1] = corner[k]->vy; xyz[k][2] = corner[k]->vz;
                if (check && retail) {
                    uint32_t actual;
                    memcpy(&actual, xy[k], 4);
                    scene_vertex(&gte, corner[k]);
                    gte_execute(&gte, 0x4a180001);
                    ship_scene_projection(gte_read_data(&gte, 14), actual, "sky");
                }
            }
            ship_scene_draw(SCENE_MESH_SKY + row * SCENE_SKY_COLUMNS + col, xyz, draw);
        }
    }
}

#ifdef SHIP_DS3D
#include "../ds3d.h"
/* Nintendo DS, direct drawing: the sky goes to the DS geometry engine as its
 * 175 world-space quads with the camera's turn, instead of 260 vertices put
 * through the GTE and walked as PS1 packets. It is linked where the grid was
 * and drawn behind everything, as the ordering table had it. The GTE still
 * projects the last four vertices, which is all the game can observe. */
typedef struct {
    Ds3dJob job;
    const GridPrimitiveSet *rec;
    int16_t rt[3][3];
    int32_t t[3], h, ofx, ofy, cell;
} SkyJob;
typedef struct { OT_TYPE head; uint32_t words[2]; SkyJob job; } SkyPacket;

static inline void sky_vertex(Ds3dHwVertex *v, const SVECTOR *p)
{
    v->x = p->vx; v->y = p->vy; v->z = p->vz;
}

static void sky_draw(const Ds3dJob *base)
{
    const SkyJob *job = (const SkyJob *)base;
    ds3d_sky_begin(job->rt, job->t, job->h, job->ofx, job->ofy, 0);
    Ds3dHwVertex v[4];
    /* The grid first, then the skyline strip over it, as the PS1 drew them. */
    bool opaque = true;
    for (int k = 0; k < 64 && opaque; ++k)
        for (int col = 0; col < 8; ++col) if ((scene_sky_colors[k][col] >> 24) & 2) opaque = false;
    if (opaque) ds3d_sky_grid(&scene_sky_vertices[0][0].vx, &scene_sky_colors[0][0], job->cell);
    else for (int row = 0; row < 25; ++row) {
        const int k = (row + job->cell) & 0x3f;
        const uint8_t *c0 = (const uint8_t *)scene_sky_colors[k], *c1 = (const uint8_t *)scene_sky_colors[(k + 1) & 0x3f];
        const SVECTOR *r0 = scene_sky_vertices[row], *r1 = scene_sky_vertices[row + 1];
        for (int col = 0; col < 7; ++col) {
            const uint8_t *c[4] = { c0 + col * 4, c0 + col * 4 + 4, c1 + col * 4, c1 + col * 4 + 4 };
            sky_vertex(&v[0], &r0[col]); sky_vertex(&v[1], &r0[col + 1]);
            sky_vertex(&v[2], &r1[col]); sky_vertex(&v[3], &r1[col + 1]);
            for (int i = 0; i < 4; ++i) { v[i].r = c[i][0]; v[i].g = c[i][1]; v[i].b = c[i][2]; }
            ds3d_hw_face(v, 4, DS3D_GOURAUD | ((c[0][3] & 2) ? DS3D_SEMI : 0), 0, 0);
        }
    }
    ds3d_sky_begin(job->rt, job->t, job->h, job->ofx, job->ofy, 1);
    for (int row = 0; row < 25; ++row) {
        const SVECTOR *r0 = scene_sky_vertices[row], *r1 = scene_sky_vertices[row + 1];
        const POLY_FT4 *node = &job->rec->strip[(job->cell + row) & 63];
        sky_vertex(&v[0], &r0[8]); sky_vertex(&v[1], &r0[9]);
        sky_vertex(&v[2], &r1[8]); sky_vertex(&v[3], &r1[9]);
        const uint8_t *uv[4] = { &node->u0, &node->u1, &node->u2, &node->u3 };
        for (int i = 0; i < 4; ++i) {
            v[i].r = node->r0; v[i].g = node->g0; v[i].b = node->b0;
            v[i].u = uv[i][0]; v[i].v = uv[i][1];
        }
        ds3d_hw_face(v, 4, DS3D_TEXTURED | ((node->code & 2) ? DS3D_SEMI : 0) | ((node->code & 1) ? DS3D_RAW : 0),
                     node->tpage, node->clut);
    }
}

static void sky_link(ShipRenderer *renderer, const GridPrimitiveSet *rec, s32 cell)
{
    const Gte *g = renderer->gte;
    SkyPacket *packet = (SkyPacket *)(void *)renderer->packets;
    renderer->packets += sizeof *packet;
    packet->head.len = 2;
    packet->words[0] = 0xEF000000u;
    packet->words[1] = (uint32_t)(uintptr_t)&packet->job;
    SkyJob *job = &packet->job;
    job->job.draw = sky_draw;
    job->rec = rec;
    for (unsigned r = 0; r < 3; ++r) {
        for (unsigned c = 0; c < 3; ++c) job->rt[r][c] = (int16_t)g->rt[r][c];
        job->t[r] = g->tr[r];
    }
    job->h = g->h; job->ofx = g->ofx; job->ofy = g->ofy;
    job->cell = cell;
    ship_renderer_link(renderer->ot, packet);
}
#endif

#if defined(SHIP_DS3D) && defined(DS_PACKET_SKY)
/* Nintendo DS: the same projection with each of the 260 sky vertices put
 * through the GTE once instead of about three times. The last four are then
 * projected again in the original order, so the GTE ends exactly as the
 * original sequence leaves it. */
/* Halfword stores: the packets' XY words are only 2-byte aligned. */
#define SET_XY(x, y, w) ((x) = (int16_t)(w), (y) = (int16_t)((w) >> 16))
static void project_sky(Gte *gte, GridPrimitiveSet *rec, int cell)
{
    static u32 sxy[26][10];
    for (int r = 0; r < 26; ++r)
        for (int c = 0; c < 10; ++c) {
            sxy[r][c] = gte_rtps_sxy(gte, &scene_sky_vertices[r][c].vx);
        }
    for (int i = 0; i < 4; ++i) {
        scene_vertex(gte, &scene_sky_vertices[24 + i / 2][8 + i % 2]);
        gte_execute(gte, 0x4a180001);
    }
    for (int row = 0; row < 25; ++row) {
        POLY_FT4 *node = &rec->strip[(cell + row) & 63];
        POLY_G4 *g4 = &rec->grid[row][0];
        const int k = (row + cell) & 0x3f;
        const u32 *colour0 = scene_sky_colors[k], *colour1 = scene_sky_colors[(k + 1) & 0x3f];
        for (int col = 0; col < 7; ++col, ++g4) {
            *(u32 *)&g4->r0 = colour0[col];
            *(u32 *)&g4->r2 = colour1[col];
            *(u32 *)&g4->r1 = colour0[col + 1];
            *(u32 *)&g4->r3 = colour1[col + 1];
            SET_XY(g4->x0, g4->y0, sxy[row][col]);
            SET_XY(g4->x2, g4->y2, sxy[row + 1][col]);
            SET_XY(g4->x1, g4->y1, sxy[row][col + 1]);
            SET_XY(g4->x3, g4->y3, sxy[row + 1][col + 1]);
        }
        SET_XY(node->x0, node->y0, sxy[row][8]);
        SET_XY(node->x1, node->y1, sxy[row][9]);
        SET_XY(node->x2, node->y2, sxy[row + 1][8]);
        SET_XY(node->x3, node->y3, sxy[row + 1][9]);
    }
}
#else
static void project_sky(Gte *gte, GridPrimitiveSet *rec, int cell)
{
    /* The seven coloured quads share eight vertices across each row. Keep
     * the preceding row instead of projecting every corner of every face. */
    uint32_t xy[2][SCENE_SKY_COLUMNS];
#ifdef SHIP_PSX
    _Static_assert(_Alignof(GridPrimitiveSet) >= 4, "sky DMA alignment");
    rec = __builtin_assume_aligned(rec, 4);
    POLY_G4 *tail = NULL;
    unsigned previous_side = 0;
    /* RTPT borrows V1/V2. The strip's final RTPS restores every other
     * observable result, including the complete depth FIFO and FLAG. */
    const uint32_t xy1 = gte_read_data(gte, 2), z1 = gte_read_data(gte, 3);
    const uint32_t xy2 = gte_read_data(gte, 4), z2 = gte_read_data(gte, 5);
#endif
    for (unsigned row = 0; row <= SCENE_SKY_ROWS; ++row) {
        uint32_t *bottom = xy[row & 1];
        unsigned col = 0;
#ifdef SHIP_PSX
        for (; col + 3 <= SCENE_SKY_COLUMNS; col += 3) {
            for (unsigned i = 0; i < 3; ++i) {
                const SVECTOR *v = &scene_sky_vertices[row][col + i];
                ship_gte_vector(gte, i, v->vx, v->vy, v->vz);
            }
            gte_execute(gte, SHIP_GTE_RTPT);
            bottom[col] = gte_read_data(gte, 12);
            bottom[col + 1] = gte_read_data(gte, 13);
            bottom[col + 2] = gte_read_data(gte, 14);
        }
#endif
        for (; col < SCENE_SKY_COLUMNS; ++col) {
            scene_vertex(gte, &scene_sky_vertices[row][col]);
            gte_execute(gte, SHIP_GTE_RTPS);
            bottom[col] = gte_read_data(gte, 14);
        }
#ifdef SHIP_PSX
        /* SXY saturates X to [-1024,1023]. All negative, or all
         * nonnegative with bit 9 set, misses even the full 512-wide
         * draw area. Only the untextured grid is state-neutral. */
        uint32_t common = bottom[0], combined = bottom[0];
        for (unsigned j = 1; j < SCENE_SKY_COLUMNS; ++j) {
            common &= bottom[j];
            combined |= bottom[j];
        }
        unsigned side = (combined & 0x8000) ? common & 0x8000 : common & 0x200;
        const bool outside = (previous_side & side) != 0;
        previous_side = side;
        /* Keep the first row as the prelinked OT head. Rebuild every
         * surviving row link because this page may have skipped others. */
        if (!row || (tail && outside)) continue;
        if (tail) setaddr(tail, &rec->grid[row - 1][0]);
        tail = &rec->grid[row - 1][SCENE_SKY_COLUMNS - 2];
#else
        if (!row) continue;
#endif
        const uint32_t *top = xy[(row - 1) & 1];
        const uint32_t *upper = scene_sky_colors[(cell + row - 1) & 63];
        const uint32_t *lower = scene_sky_colors[(cell + row) & 63];
        for (unsigned col = 0; col < SCENE_SKY_COLUMNS - 1; ++col) {
            POLY_G4 *q = &rec->grid[row - 1][col];
            memcpy(&q->r0, &upper[col], 4);
            memcpy(&q->r1, &upper[col + 1], 4);
            memcpy(&q->r2, &lower[col], 4);
            memcpy(&q->r3, &lower[col + 1], 4);
            memcpy(&q->x0, &top[col], 4);
            memcpy(&q->x1, &top[col + 1], 4);
            memcpy(&q->x2, &bottom[col], 4);
            memcpy(&q->x3, &bottom[col + 1], 4);
        }
    }
#ifdef SHIP_PSX
    setaddr(tail, &rec->strip[cell & 63]);
    gte_write_data(gte, 2, xy1);
    gte_write_data(gte, 3, z1);
    gte_write_data(gte, 4, xy2);
    gte_write_data(gte, 5, z2);
#endif

    /* Project the textured strip last. Its final two pairs replace all four
     * depth FIFO entries in retail order, just like the deferred path. */
    uint32_t left = 0, right = 0;
    for (unsigned row = 0; row <= SCENE_SKY_ROWS; ++row) {
        const uint32_t prev_left = left, prev_right = right;
        scene_vertex(gte, &scene_sky_vertices[row][8]);
        gte_execute(gte, SHIP_GTE_RTPS);
        left = gte_read_data(gte, 14);
        scene_vertex(gte, &scene_sky_vertices[row][9]);
        gte_execute(gte, SHIP_GTE_RTPS);
        right = gte_read_data(gte, 14);
        if (!row) continue;
        POLY_FT4 *q = &rec->strip[(cell + row - 1) & 63];
        memcpy(&q->x0, &prev_left, 4);
        memcpy(&q->x1, &prev_right, 4);
        memcpy(&q->x2, &left, 4);
        memcpy(&q->x3, &right, 4);
    }
}

#endif

void ship_sky_materialize(ShipSkyProjection *sky, GridPrimitiveSet *rec)
{
    project_sky(&sky->gte, rec, sky->cell);
    sky->pending = false;
}

void ship_sky_redraw(const ShipClassicSky *saved)
{
    /* Never patch the live view that reclaimed this buffer. Strip materials
     * belong to the circuit and are unaffected by frame buffer reuse. */
    GridPrimitiveSet scratch;
    memcpy(scratch.strip, saved->grid->strip, sizeof scratch.strip);
    Gte gte = saved->sky.gte;
    project_sky(&gte, &scratch, saved->sky.cell);
    for (int row = 0; row < 25; row++)
        for (int col = 0; col < 7; col++)
            gpu_gp0_list((const uint32_t *)((const OT_TYPE *)&scratch.grid[row][col] + 1), 8);
    for (int row = 0; row < 25; row++)
        gpu_gp0_list((const uint32_t *)((const OT_TYPE *)&scratch.strip[(saved->sky.cell + row) & 63] + 1), 9);
}

void ship_scene_submit(ShipRenderer *renderer, GridPrimitiveSet *rec,
                       const TransformObject *camera, const s16 rotation[3],
                       s32 aspect, s32 depth)
{
    TransformObject sky = *camera;
    Gte *gte = renderer->gte;
    ShipOrderingTag *entry = renderer->ot;
    s32 cell;
    s32 i;
    s32 off;

    frame_clear_red = scene_clear_red;
    frame_clear_green = scene_clear_green;
    frame_clear_blue = scene_clear_blue;
    ship_transform_rotation(&sky, rotation[2], rotation[1],
                 rotation[0] & 0x3f);
    ship_scene_scale_transform(gte, &sky, aspect, depth);
    const MATRIX *view = (const MATRIX *)&sky;
    ship_gte_matrix(gte, 0, view);
    for (unsigned axis = 0; axis < 3; ++axis)
        gte_write_ctrl(gte, 5 + axis, view->t[axis]);
    setaddr(rec->strip_last, rec->strip_first);
    cell = (rotation[0] + scene_grid_azimuth_offset) >> 6;
    i = cell & 0x3f;
    off = (i + 24) % 64;
#ifndef SHIP_PSX
    setaddr(&rec->grid[24][6], &rec->strip[i]);
#endif
    rec->strip_last = &rec->strip[off];
    rec->strip_first = (POLY_FT4 *)nextPrim(rec->strip_last);
    const bool observe = ship_scene_on && ship_scene_check_projection();
    if (ship_scene_on && !observe) record_sky(renderer, rec, view, cell);
    if (renderer->defer_sky) {
        *renderer->defer_sky = (ShipSkyProjection){ .gte = *gte, .cell = cell, .pending = true };
        /* RTPS replaces MAC/IR/FLAG. The last four vertices also replace
         * every depth and XY FIFO slot the next game draw could observe. */
        for (unsigned i = 0; i < 4; i++) {
            scene_vertex(gte, &scene_sky_vertices[24 + i / 2][8 + i % 2]);
            gte_execute(gte, 0x4a180001);
        }
    } else {
#if defined(SHIP_DS3D) && !defined(DS_PACKET_SKY)
        /* The grid is drawn by the DS geometry engine. Leave the GTE as the
         * original projection's last four vertices do. */
        for (unsigned i = 0; i < 4; i++) {
            scene_vertex(gte, &scene_sky_vertices[24 + i / 2][8 + i % 2]);
            gte_execute(gte, 0x4a180001);
        }
#else
        project_sky(gte, rec, cell);
#endif
    }
#if defined(SHIP_DS3D) && !defined(DS_PACKET_SKY)
    (void)entry;
    sky_link(renderer, rec, cell);
#else
    addPrims(entry, &rec->grid[0][0], rec->strip_last);
#endif
    if (observe) record_sky(renderer, rec, view, cell);
}
