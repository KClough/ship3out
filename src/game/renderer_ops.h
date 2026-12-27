#ifndef SHIP_GAME_RENDERER_OPS_H
#define SHIP_GAME_RENDERER_OPS_H

#include "renderer.h"
#include <string.h>

/* Only data transfers, packet layout and native alignment differ. Geometry,
 * command order and the projection pipeline live in the callers. */
#ifdef SHIP_PSX
#include "renderer_ops_hw.h"
#else
#define RENDERER_ALIGNED(p) (p)
enum { RENDERER_OBSERVE = 1 };

static inline void load_model_pair(const int16_t *pair, uint32_t *first, uint32_t *zz, uint32_t *second)
{
    *first = (uint16_t)pair[0] | ((uint32_t)(uint16_t)pair[1] << 16);
    *zz = (uint16_t)pair[2] | ((uint32_t)(uint16_t)pair[3] << 16);
    *second = (uint16_t)pair[4] | ((uint32_t)(uint16_t)pair[5] << 16);
}

static inline void track_indices(const ShipTrackFace *face, int *left, int *right)
{
    *left = face->point[0];
    *right = face->point[1];
}

static inline void load_triangle_vectors(Gte *g, const ShipTriangleVertex *v)
{
    ship_gte_vector(g, 0, v[0].x, v[0].y, v[0].z);
    ship_gte_vector(g, 1, v[1].x, v[1].y, v[1].z);
    ship_gte_vector(g, 2, v[2].x, v[2].y, v[2].z);
}

static inline void store_triangle_screen(Gte *g, ShipTriangleVertex *v)
{
    v[0].sxy = gte_read_data(g, 12);
    v[1].sxy = gte_read_data(g, 13);
    v[2].sxy = gte_read_data(g, 14);
}

static inline void start_track(Gte *g, const ShipTrackVertex *v)
{
    ship_gte_vector(g, 0, v->x, v->y, v->z);
    gte_execute(g, SHIP_GTE_RTPS);
}

static inline uint32_t projection_result(Gte *g, uint32_t *depth)
{
    uint32_t xy = gte_read_data(g, 14);
    *depth = gte_read_data(g, 19);
    return xy;
}

static inline uint32_t read_track(Gte *g, ShipTrackVertex *v, const ShipTrackVertex *next)
{
    uint32_t depth;
    v->sxy = projection_result(g, &depth);
    if (next) start_track(g, next);
    return depth;
}

static inline uint32_t next_projection(Gte *g, uint32_t next_xy, uint32_t next_z, uint32_t *depth)
{
    uint32_t xy = projection_result(g, depth);
    gte_write_data(g, 0, next_xy);
    gte_write_data(g, 1, (uint16_t)next_z);
    gte_execute(g, SHIP_GTE_RTPS);
    return xy;
}

static inline void start_face(Gte *g, uint32_t x, uint32_t y, uint32_t z,
                              const ShipModelVertex *a, const ShipModelVertex *b,
                              uint32_t *za, uint32_t *zb)
{
    gte_write_data(g, 12, x);
    gte_write_data(g, 13, y);
    gte_write_data(g, 14, z);
    gte_execute(g, SHIP_GTE_NCLIP);
    *za = a->depth_flags;
    *zb = b->depth_flags;
}

static inline void load_face_depth(Gte *g, bool quad, unsigned a, unsigned b, unsigned c, unsigned d)
{
    if (quad) gte_write_data(g, 16, a);
    gte_write_data(g, 17, quad ? b : a);
    gte_write_data(g, 18, quad ? c : b);
    gte_write_data(g, 19, quad ? d : c);
}

static inline void track_color(ShipPacketWord *word, const uint8_t *color, unsigned code)
{
    (void)code;
    memcpy(word, color, 3); /* Preserve the initialized pool's command byte. */
}

static inline void link_packet(ShipOrderingTag *bucket, void *packet, unsigned length, bool preset)
{
    if (!preset) setlen((ShipOrderingTag *)packet, length);
    ship_renderer_link(bucket, packet);
}
#endif
#endif
