#ifndef SHIP_PSX_RENDERER_OPS_HW_H
#define SHIP_PSX_RENDERER_OPS_HW_H

#include "renderer.h"
#include "asset.h"
#include <string.h>

/* Included by renderer_ops.h. Native face records, vertex pairs and
 * 12-byte texture tiles all start at word boundaries. */
#define RENDERER_ALIGNED(p) __builtin_assume_aligned((p), 4)
enum { RENDERER_OBSERVE = 0 };

static inline void load_model_pair(const int16_t *pair, uint32_t *first, uint32_t *zz, uint32_t *second)
{
    const uint8_t *p = RENDERER_ALIGNED(pair);
    memcpy(first, p, 4);
    memcpy(zz, p + 4, 4);
    memcpy(second, p + 8, 4);
}

static inline void track_indices(const ShipTrackFace *face, int *left, int *right)
{
    const uint32_t pair = ship_asset_u32(RENDERER_ALIGNED(face->point));
    *left = (int16_t)pair;
    *right = (int32_t)pair >> 16;
}

static inline void load_triangle_vectors(Gte *g, const ShipTriangleVertex *v)
{
    (void)g;
    /* The 20-byte workspace vertices start with SXY, then packed XYZ. */
    _Static_assert(offsetof(ShipTriangleVertex, x) == 4, "triangle vector offset");
    __asm__ volatile ("lwc2 $0,4(%0)\n\tlwc2 $1,8(%0)\n\t"
                      "lwc2 $2,24(%0)\n\tlwc2 $3,28(%0)\n\t"
                      "lwc2 $4,44(%0)\n\tlwc2 $5,48(%0)"
                      : : "r"(v), "m"(v[0]), "m"(v[1]), "m"(v[2]));
}

/* Store the screen FIFO straight to scratch, without an MFC2 and
 * load-delay slot per vertex. Neither AVSZ3 nor NCLIP changes SXY. */
static inline void store_triangle_screen(Gte *g, ShipTriangleVertex *v)
{
    (void)g;
    __asm__ volatile ("swc2 $12,0(%3)\n\tswc2 $13,20(%3)\n\tswc2 $14,40(%3)"
                      : "=m"(v[0].sxy), "=m"(v[1].sxy), "=m"(v[2].sxy) : "r"(v));
}

static inline void start_track(Gte *g, const ShipTrackVertex *v)
{
    /* VZ0 consumes the low halfword only. Leave the scratch pad intact. */
    __asm__ volatile ("lwc2 $0,0(%0)\n\tlwc2 $1,4(%0)" : : "r"(v), "m"(*v));
    gte_execute(g, SHIP_GTE_RTPS);
}

static inline uint32_t read_track(Gte *g, ShipTrackVertex *v, const ShipTrackVertex *next)
{
    (void)g;
    /* SZ3 supplies the low halfword. finish_track replaces its unused
     * high half with the clip flags immediately after this transfer. */
    if (next) {
        __asm__ volatile ("lwc2 $0,0(%2)\n\tlwc2 $1,4(%2)\n\t"
                          "swc2 $19,12(%3)\n\tswc2 $14,8(%3)\n\t.word %4"
                          : "=m"(v->depth_flags), "=m"(v->sxy)
                          : "r"(next), "r"(v), "i"(SHIP_GTE_RTPS), "m"(*next));
    } else {
        __asm__ volatile ("swc2 $19,12(%2)\n\tswc2 $14,8(%2)"
                          : "=m"(v->depth_flags), "=m"(v->sxy) : "r"(v));
    }
    return v->depth;
}

static inline uint32_t projection_result(Gte *g, uint32_t *depth)
{
    (void)g;
    uint32_t xy;
    __asm__ volatile ("mfc2 %0,$14\n\tmfc2 %1,$19\n\tnop" : "=r"(xy), "=r"(*depth));
    return xy;
}

/* RTPS has latched V0. The two reads cover the next input's delay slots;
 * launching the next RTPS covers the CPU load delay on depth. */
static inline uint32_t next_projection(Gte *g, uint32_t next_xy, uint32_t next_z, uint32_t *depth)
{
    (void)g;
    uint32_t xy;
    __asm__ volatile (".set push\n\t.set noreorder\n\t"
                      "mtc2 %2,$0\n\tmtc2 %3,$1\n\t"
                      "mfc2 %0,$14\n\tmfc2 %1,$19\n\t.word %4\n\t.set pop"
                      : "=r"(xy), "=r"(*depth)
                      : "r"(next_xy), "r"(next_z), "i"(SHIP_GTE_RTPS));
    return xy;
}

/* Fill the two COP2 input delay slots with unrelated vertex loads. */
static inline void start_face(Gte *g, uint32_t x, uint32_t y, uint32_t z,
                              const ShipModelVertex *a, const ShipModelVertex *b,
                              uint32_t *za, uint32_t *zb)
{
    (void)g;
    _Static_assert(offsetof(ShipModelVertex, depth_flags) == 4, "projected depth offset");
    __asm__ volatile (".set push\n\t.set noreorder\n\t"
                      "mtc2 %2,$12\n\tmtc2 %3,$13\n\tmtc2 %4,$14\n\t"
                      "lw %0,4(%5)\n\tlw %1,4(%6)\n\t.word %7\n\t.set pop"
                      : "=&r"(*za), "=r"(*zb)
                      : "r"(x), "r"(y), "r"(z), "r"(a), "r"(b), "i"(SHIP_GTE_NCLIP),
                        "m"(a->depth_flags), "m"(b->depth_flags));
}

static inline void load_face_depth(Gte *g, bool quad, unsigned a, unsigned b, unsigned c, unsigned d)
{
    (void)g;
    if (quad) {
        __asm__ volatile (".set push\n\t.set noreorder\n\t"
                          "mtc2 %0,$16\n\tmtc2 %1,$17\n\tmtc2 %2,$18\n\tmtc2 %3,$19\n\t.set pop"
                          : : "r"(a), "r"(b), "r"(c), "r"(d));
    } else {
        __asm__ volatile (".set push\n\t.set noreorder\n\t"
                          "mtc2 %0,$17\n\tmtc2 %1,$18\n\tmtc2 %2,$19\n\t.set pop"
                          : : "r"(a), "r"(b), "r"(c));
    }
}

static inline void track_color(ShipPacketWord *word, const uint8_t *color, unsigned code)
{
    word->word = (ship_asset_u32(RENDERER_ALIGNED(color)) & 0xffffffu) | (code << 24);
}

static inline void link_packet(ShipOrderingTag *bucket, void *packet, unsigned length, bool preset)
{
    (void)preset;
    _Static_assert(sizeof *bucket == sizeof(uint32_t), "PSX DMA tag");
    ShipPacketWord *head = (ShipPacketWord *)bucket;
    /* These are ClearOTagR buckets, never primitive tails. Their DMA
     * length is always zero, including in copied interpolation tables. */
    ((ShipPacketWord *)packet)->word = head->word | (length << 24);
    head->word = (uintptr_t)packet & 0xffffffu;
}
#endif
