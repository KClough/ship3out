/* Game renderer reconstructed from 8016f94c..801719dc. Geometry and GP0
 * words retain PS1 widths; only runtime pointers and packet links widen. */
#ifndef SHIP_GAME_PRIMITIVE_RENDERER_H
#define SHIP_GAME_PRIMITIVE_RENDERER_H

#include <libgpu.h>
#include <libgte.h>
#include "gte_native.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Text and sky are retained by frame index until DMA completes. The
 * PSX interpolation endpoint reuses the driving view's overlays. */
#ifdef SHIP_PSX
enum { SHIP_FRAME_PAGES = 2 };
#else
enum { SHIP_FRAME_PAGES = 3 };
#endif
enum { SHIP_TEXT_PACKETS = SHIP_FRAME_PAGES * 300 };

#ifndef SHIP_ORDERING_TAG_DEFINED
typedef OT_TYPE ShipOrderingTag;
#endif

#if defined(SHIP_PSX) || defined(SHIP_DS_PACKED)
#include "../psx/include/psx_track_point.h"
typedef PsxTrackPoint ShipTrackPoint;
#else
typedef struct { int32_t x, y, z; } ShipTrackPoint;
_Static_assert(sizeof(ShipTrackPoint) == 12, "track point wire layout");
#endif
typedef struct {
    int16_t point[4], normal[3];
    uint8_t texture, flags, color[4], reserved[4];
} ShipTrackFace;

typedef struct {
    int16_t x, y, z, pad;
    union { struct { int16_t sx, sy; }; uint32_t sxy; };
    union { struct { uint16_t depth; int16_t outside; }; uint32_t depth_flags; };
} ShipTrackVertex;

/* GP0 payloads follow the native ordering tag. The final UVs share
 * words with padding, so only write their low halfwords. */
typedef union __attribute__((may_alias)) {
    uint32_t word;
    struct { uint16_t uv, texture; };
} ShipPacketWord;

static inline unsigned ship_vertex_outside(int width, int height, int16_t x, int16_t y)
{
    unsigned outside = (x > width) | ((x < 0) << 1);
    return outside | ((y > height) << 2) | ((y < 0) << 3);
}

typedef struct {
    uint32_t sxy;
    int16_t x, y, z, pad;
    CVECTOR color;
    uint16_t uv, reserved;
} ShipTriangleVertex;

typedef struct {
    ShipTriangleVertex vertex[6];
    uint8_t subdivision[32], indices[36];
} ShipTriangleWorkspace;

typedef union {
    uint16_t packed;
    struct { uint8_t u, v; } bytes;
} ShipClipUV;

typedef struct {
    int32_t mode, offset[3], depth_bias;
    const int16_t (*vertices)[6];
    uint8_t indices[4];
    CVECTOR colors[4];
    ShipClipUV uv[4];
    int16_t x[4], y[4], z[4];
    uint16_t clut, tpage;
    int16_t count;
    uint8_t attributes, flags;
} ShipClipInput;

typedef struct { int16_t index[4]; } ShipClipOrder;

/* A skipped sky needs only its projection inputs until Classic is requested. */
typedef struct { Gte gte; int cell; bool pending; } ShipSkyProjection;

typedef struct {
    Gte *gte;
    ShipOrderingTag *ot;
    uint8_t *packets;
    POLY_FT4 *quads;
    POLY_FT3 *split;
    ShipClipInput *clip;
    /* Retail's 1 KB at 1f800000: the track, model and triangle passes and the
     * effects reuse it, and kind-3 particles read what they leave. */
    uint32_t *shared;
    ShipTrackVertex *track_workspace;
    ShipTriangleWorkspace *triangle_workspace;
    int32_t translation[3];
    int32_t width, height;
    int32_t screen, horizontal, vertical, near;
    ShipClipOrder quad_order, tri_order;
    ShipSkyProjection *defer_sky;
    /* Original models and circuit geometry feed particle scratch only.
     * Classic replay and all packet consumers leave this false. */
    bool scratch_only;
#ifdef SHIP_DS3D
    const struct TrackView *track_view;
#endif
    /* Local RG DS Plus "Original+": receives each textured packet's per-vertex
     * GTE SZ (packet vertex order), keyed by its first command word, for perspective-correct Classic texturing.
     * NULL everywhere else; it never changes a packet. */
    void (*depth_hook)(const void *packet, const uint16_t *sz, unsigned count);
} ShipRenderer;
#ifdef SHIP_DS3D
const struct TrackView *ship_renderer_track_view(ShipRenderer *ctx);
#endif

typedef struct {
    const ShipTrackPoint *point[3];
    CVECTOR color[3];
    uint16_t uv[3];
    uint32_t texture;
    uint8_t flags;
    bool visible;
} ShipRenderTriangle;

_Static_assert(sizeof(ShipTrackFace) == 24, "track face wire layout");
_Static_assert(sizeof(ShipTrackVertex) == 16, "track projection workspace");
_Static_assert(sizeof(ShipTriangleVertex) == 20, "triangle workspace layout");
_Static_assert(sizeof(ShipTriangleWorkspace) == 188, "triangle lookup layout");

static inline void ship_renderer_depth(const ShipRenderer *ctx, const void *packet,
                                       uint16_t a, uint16_t b, uint16_t c, uint16_t d, unsigned count)
{
    if (!ctx->depth_hook) return;
    const uint16_t sz[4] = {a, b, c, d};
    /* Keyed by the packet's first command word, where GP0 reads begin. */
    ctx->depth_hook((const ShipOrderingTag *)packet + 1, sz, count);
}

static inline void ship_renderer_link(ShipOrderingTag *bucket, void *packet)
{
#ifdef GP0_SRC
    {
        extern void gp0_src_note(unsigned cmd, const void *pc);
        const void *pc;
        __asm__ volatile("mov %0, pc" : "=r"(pc));
        gp0_src_note(((const uint8_t *)packet)[7], pc);
    }
#endif
    addPrim(bucket, packet);
}

/* The track buffers are preinitialised FT4/FT3 arrays, as in the game.
 * Workspace needs 2 + 2*face_count + 11 track vertices. Returns whether the
 * projected strip passed the common-outside rejection. */
bool ship_renderer_track(ShipRenderer *ctx, const ShipTrackPoint *points,
                         const ShipTrackFace *faces, unsigned first,
                         unsigned face_count, unsigned selector,
#ifdef SHIP_PSX
                         const ShipTrackFace *previous,
#endif
                         const uint8_t *texture_table);
/* Load partial XYZ, colour and UV writes without projecting the triangle. */
void ship_renderer_triangle_load(ShipRenderer *ctx, const ShipRenderTriangle *triangle);
/* Project the workspace after a native or packed material load. */
void ship_renderer_triangle_project(ShipRenderer *ctx, unsigned flags, uint32_t texture, unsigned selector);
void ship_renderer_triangle(ShipRenderer *ctx, const ShipRenderTriangle *triangle,
                            unsigned selector);
void ship_renderer_clip(ShipRenderer *ctx);

typedef struct {
    union { struct { int16_t sx, sy; }; uint32_t sxy; };
    union { struct { uint16_t depth, outside; }; uint32_t depth_flags; };
} ShipModelVertex;
typedef struct { uint32_t rotation[5]; int32_t translation[3]; } ShipModelMatrix;
typedef struct {
    const int16_t (*vertices)[6];
    const uint8_t *primitives;
    const ShipModelMatrix *matrix; /* NULL: use the current camera transform. */
    unsigned vertex_count, primitive_count;
} ShipModel;
struct SceneModelFace;
/* PAL 2X-8X scene ramps (to be validated): what the next PAL update shows. */
typedef struct {
    uint32_t color;         /* the override colour; bit 24 set when known */
    const uint8_t *records; /* the records' flat colours */
    const uint8_t *fade;    /* the records naming the next texture frame */
    uint8_t done, total;    /* current one shows `total` updates, `done` gone */
    uint16_t stamp_tpage, stamp_clut; /* if total is set without records, next FT3/FT4 stamp */
} ShipModelLater;
typedef struct {
    int32_t translation[3], depth_bias;
    const ShipModelLater *later;
    uint32_t color; /* RGB in the low 24 bits. */
    bool track_space, override_color;
    bool verify_projection;
    bool reject_depth_wrap; /* extended world: reject instead of wrapping into the near plane */
#ifdef SHIP_PSX
    bool above_near;
#endif
    void (*observe)(const struct SceneModelFace *face, const uint32_t *classic_xy);
} ShipModelSettings;
typedef struct { uint32_t sxy[4]; uint16_t index, depth; } ShipBillboardProjection;

/* Vertex pairs are packed x0,y0,z0,z1,x1,y1. Workspace holds the vertex
 * count rounded up to a pair; primitive records retain fixed-width little-endian fields in their asset layout. */
int32_t ship_renderer_model(ShipRenderer *ctx, const ShipModel *model,
                            ShipModelVertex *workspace, const ShipModelSettings *settings);
#ifdef SHIP_PSX
void psx_render_scenery(ShipRenderer *ctx, const ShipModel *model, const ShipModelSettings *settings,
                        ShipModelVertex *workspace);
#endif
/* Read the asset polygons without the retail projection, clipping or OT. */
void ship_renderer_model_faces(const uint8_t *record, unsigned count, const ShipModelSettings *settings);
/* Camera rotation is nine signed halfwords; output also preserves the
 * camera matrix produced in the original scratch workspace. */
void ship_renderer_billboard_view(ShipRenderer *ctx, const int16_t rotation[9],
                                  int32_t aspect, int32_t screen, int32_t distance,
                                  MATRIX *matrix);
/* Positive count; output needs 49 slots: the provisional 49th projection
 * is written before the original 48-visible-object overflow is reported. */
int32_t ship_renderer_billboards(ShipRenderer *ctx, const void *records,
                                 size_t stride, unsigned count, int32_t angle,
                                 int32_t aspect, ShipBillboardProjection output[49]);

#endif
