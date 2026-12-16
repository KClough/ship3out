/* The PS1 GPU's primitives on the 3DS's GPU (after the WipEout XL port's
 * gpu_3ds.c). G's gpu.c offers each primitive (wipe/gpu_hw.h); the ones
 * drawn into a picture buffer (an area the display shows) are recorded here
 * on G's thread instead of rasterized. Between fields, while G waits for
 * the next ask, the host takes the recorded frame; it replays it with
 * citro3d on its own core into a render target per buffer and per eye, and
 * shows the displayed buffer's on the top screen.
 *
 * Stereo: the GTE's projections (gte.c) leave each screen position's SZ in a
 * small table; a vertex found there gets a factor 1 - plane / SZ (0 on the
 * screen's plane, towards 1 far away), the shader shifts it sideways by the
 * eye's offset times it. Without a depth (2D: HUD, menus) it stays on the
 * screen's plane.
 *
 * Textures are whole 256x256 texture pages through their CLUT, decoded on
 * G's thread into RGBA8 with the alpha as a code: 0 transparent (colour 0),
 * 128 semi-transparent (the STP bit), 255 opaque. Semi-transparent textured
 * primitives draw twice: opaque texels plain, STP texels blended. */
#include <3ds.h>
#include <citro3d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "wipe/gpu.h"
#include "wipe/gpu_hw.h"
#include "n3ds.h"
#include "gpu_shbin.h"

/* ---- recording (G's thread) ---------------------------------------------- */

enum { KIND_FLAT, KIND_TEX, KIND_TEX_RAW, KIND_UPLOAD };
enum { OPAQUE = 255 };
enum { BUFFERS_MAX = 4, SETS = 3, VERTS_MAX = 90000, CMDS_MAX = 12000, ARENA_BYTES = 3 << 20 };
/* Texture blocks: 32..256 texels square at any 16-texel origin, by class. */
enum { CLASSES = 4, BLOCK_HASH = 4096 };
static const int class_size[CLASSES] = {32, 64, 128, 256};
static const int class_want[CLASSES] = {640, 320, 64, 16};

typedef struct {
    float x, y, z, w;
    float s, t;
    uint8_t r, g, b, a;
} HwVertex;

typedef struct {
    uint8_t buffer, kind, semi, two_pass;
    int16_t sc[4];          /* scissor: buffer pixels x0, y0, x1, y1 (exclusive) */
    C3D_Tex *tex;
    uint32_t first, count;
} Cmd;

typedef struct {
    uint8_t buffer;
    int16_t x, y, w, h;     /* in the buffer */
    uint32_t at;            /* the pixels' offset in the arena */
} Upload;

typedef struct {
    int x, y, w, h;         /* VRAM; w 0: unused */
    int mx, my, mw, mh;     /* the shown part, relative to x, y */
    uint32_t gen;           /* changes when the slot is given to another area (its targets start black) */
} BufferRect;

typedef struct {
    Cmd *cmds;
    uint32_t ncmds;
    HwVertex *vbo;
    uint32_t nverts;
    uint8_t *arena;
    uint32_t arena_used;
    Upload uploads[512];
    uint32_t nuploads;
    BufferRect buffers[BUFFERS_MAX];
    int nbuffers;
    int shown;              /* the displayed buffer, or -1 */
    bool rgb24;             /* the display shows packed 24-bit RGB (movies) */
    uint32_t rgb24_first;   /* its quad's vertices in vbo (0: none) */
    uint32_t frame;
} FrameSet;

static FrameSet sets[SETS];
static FrameSet *rec;                /* the set G records into */
static BufferRect buffers[BUFFERS_MAX];
static int nbuffers;
static const uint16_t *vram;
static uint32_t field;               /* fields taken */
static bool overflow_logged, read_logged, screen_tex_logged;

typedef struct {
    C3D_Tex tex;
    uint64_t key;                    /* page, colours, CLUT, window; origin and class on top */
    uint32_t used;                   /* the last field a frame using it was taken */
    int32_t next;                    /* hash chain */
    int16_t vx0, vy0, vx1, vy1;      /* the VRAM it was decoded from (page part; whole page with a window) */
    uint8_t cls;
    bool valid;
} Block;
static Block *blocks;
static int nblocks, class_first[CLASSES], class_count[CLASSES], class_clock[CLASSES];
static int32_t block_hash[BLOCK_HASH];
static unsigned decodes, tex_misses;

/* Depth from the GTE: screen position -> SZ, stamped with the field. */
enum { DEPTH_SLOTS = 32768, DEPTH_PROBES = 8 };
typedef struct { int16_t x, y; uint16_t sz; uint16_t stamp; } DepthSlot;
static DepthSlot depth_table[DEPTH_SLOTS];
static uint16_t depth_stamp = 1;
static unsigned depth_stats[4], depth_puts; /* hit, none, filled from the primitive, (unused); projections */

static inline unsigned depth_hash(int sx, int sy)
{
    return ((unsigned)sx * 73856093u ^ (unsigned)sy * 19349663u) & (DEPTH_SLOTS - 1);
}

static inline bool depth_fresh(const DepthSlot *d) { return d->stamp && (uint16_t)(depth_stamp - d->stamp) <= 2; }

/* A projection's depth, kept for this field and the next two; the same position keeps the newest. */
static void depth_put(int sx, int sy, unsigned sz)
{
    unsigned h = depth_hash(sx, sy), free_at = DEPTH_SLOTS;
    for (int k = 0; k < DEPTH_PROBES; ++k, h = (h + 1) & (DEPTH_SLOTS - 1)) {
        DepthSlot *d = &depth_table[h];
        if (depth_fresh(d) && d->x == sx && d->y == sy) { free_at = h; break; }
        if (free_at == DEPTH_SLOTS && (!depth_fresh(d) || d->stamp != depth_stamp)) free_at = h;
    }
    if (free_at == DEPTH_SLOTS) free_at = depth_hash(sx, sy); /* (all eight taken this field: the first) */
    depth_table[free_at] = (DepthSlot){(int16_t)sx, (int16_t)sy, (uint16_t)sz, depth_stamp};
    ++depth_puts;
}

/* SZ at a screen position, or 0. */
static unsigned depth_sz(int sx, int sy)
{
    unsigned h = depth_hash(sx, sy);
    for (int k = 0; k < DEPTH_PROBES; ++k, h = (h + 1) & (DEPTH_SLOTS - 1)) {
        const DepthSlot *d = &depth_table[h];
        if (d->stamp && d->x == sx && d->y == sy && depth_fresh(d)) return d->sz;
    }
    return 0;
}

static float depth_of_sz(unsigned sz)
{
    if (!sz) return 0.0f;
    float f = 1.0f - n3ds_tune.stereo_plane / (float)sz;
    if (f < -n3ds_tune.stereo_pop) f = -n3ds_tune.stereo_pop;
    return f;
}

/* A primitive's vertices' factors: one with no projection (a clipped corner) takes the others' mean SZ. */
static void depth_factors(const GpuHwVertex *v, int n, float *z)
{
    unsigned sz[4], sum = 0, known = 0;
    for (int i = 0; i < n; ++i) {
        sz[i] = depth_sz(v[i].sx, v[i].sy);
        if (sz[i]) sum += sz[i], ++known;
    }
    /* 2D (HUD, menus) can land on a projected position by chance: depth only when every corner was projected,
     * or two of a triangle's three (a corner clipped near the camera). */
    const bool three_d = known == (unsigned)n || (n == 3 && known == 2);
    for (int i = 0; i < n; ++i) {
        if (!three_d) sz[i] = 0, ++depth_stats[1];
        else if (sz[i]) ++depth_stats[0];
        else sz[i] = sum / known, ++depth_stats[2];
        z[i] = depth_of_sz(sz[i]);
    }
}

static bool overlaps(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh);

static int buffer_containing(int x0, int y0, int x1, int y1)
{
    for (int i = 0; i < nbuffers; ++i) {
        const BufferRect *b = &buffers[i];
        if (b->w && x0 >= b->x && y0 >= b->y && x1 < b->x + b->w && y1 < b->y + b->h) return i;
    }
    return -1;
}

static uint32_t buffer_gens;

/* A new picture area: buffers it overlaps are retired (the game changed its layout). */
static int buffer_add(int x, int y, int w, int h)
{
    int slot = -1;
    for (int i = 0; i < nbuffers; ++i) {
        BufferRect *b = &buffers[i];
        if (b->w && overlaps(x, y, w, h, b->x, b->y, b->w, b->h)) b->w = 0;
        if (!b->w && slot < 0) slot = i;
    }
    if (slot < 0) {
        if (nbuffers == BUFFERS_MAX) return -1;
        slot = nbuffers++;
    }
    buffers[slot] = (BufferRect){x, y, w, h, 0, 0, w, h > 256 ? 256 : h, ++buffer_gens};
    fprintf(stderr, "gpu: buffer %d at %d,%d %dx%d\n", slot, x, y, w, h);
    return slot;
}

/* The buffer a primitive draws into: its drawing area's, or for an area bigger than any picture (all of VRAM),
 * the buffer around the primitive itself (bbox: x0, y0, x1, y1 inclusive). */
static int buffer_for(const int16_t a[4], const int bbox[4])
{
    const int w = a[2] - a[0] + 1, h = a[3] - a[1] + 1;
    if (w > 640 || h > 480) {
        const int x0 = bbox[0] > a[0] ? bbox[0] : a[0], y0 = bbox[1] > a[1] ? bbox[1] : a[1];
        const int x1 = bbox[2] < a[2] ? bbox[2] : a[2], y1 = bbox[3] < a[3] ? bbox[3] : a[3];
        if (x1 < x0 || y1 < y0) return -2; /* nothing to draw */
        return buffer_containing(x0, y0, x1, y1);
    }
    const int b = buffer_containing(a[0], a[1], a[2], a[3]);
    if (b >= 0) return b;
    if (w >= 256 && h >= 192) return buffer_add(a[0], a[1], w, h);
    static int16_t seen[16][4];
    static int nseen;
    for (int i = 0; i < nseen; ++i)
        if (!memcmp(seen[i], a, sizeof seen[i])) return -1;
    if (nseen < 16) {
        memcpy(seen[nseen++], a, sizeof seen[0]);
        fprintf(stderr, "gpu: area %d,%d-%d,%d drawn in software\n", a[0], a[1], a[2], a[3]);
    }
    return -1;
}

static bool overlaps(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* A VRAM rectangle that may wrap, as at most four plain ones, tested. */
static bool wrapped_overlaps(int x, int y, int w, int h, int bx, int by, int bw, int bh)
{
    for (int dx = 0; dx <= 1; ++dx)
        for (int dy = 0; dy <= 1; ++dy)
            if (overlaps(x - dx * VRAM_W, y - dy * VRAM_H, w, h, bx, by, bw, bh)) return true;
    return false;
}

static Cmd *begin(int buffer, int kind, int semi, int two_pass, C3D_Tex *tex, const int16_t sc[4], uint32_t verts)
{
    if (rec->nverts + verts > VERTS_MAX || rec->ncmds == CMDS_MAX) {
        if (!overflow_logged) fprintf(stderr, "gpu: frame too big (%lu vertices)\n", (unsigned long)rec->nverts);
        overflow_logged = true;
        return NULL;
    }
    if (rec->ncmds) {
        Cmd *l = &rec->cmds[rec->ncmds - 1];
        if (l->buffer == buffer && l->kind == kind && l->semi == semi && l->two_pass == two_pass && l->tex == tex &&
            !memcmp(l->sc, sc, sizeof l->sc))
            return l;
    }
    Cmd *c = &rec->cmds[rec->ncmds++];
    *c = (Cmd){(uint8_t)buffer, (uint8_t)kind, (uint8_t)semi, (uint8_t)two_pass, {sc[0], sc[1], sc[2], sc[3]},
               tex, rec->nverts, 0};
    return c;
}

static inline void put(float x, float y, float z, float s, float t, uint8_t r, uint8_t g, uint8_t b)
{
    HwVertex *o = &rec->vbo[rec->nverts++];
    *o = (HwVertex){x, y, z, 1.0f, s, t, r, g, b, 255};
}

/* ---- texture pages -------------------------------------------------------- */

static inline uint32_t tile_offset(unsigned x, unsigned y, unsigned width)
{
    static const uint8_t m[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    return ((y >> 3) * (width >> 3) + (x >> 3)) * 64 + (m[x & 7] | (m[y & 7] << 1));
}

static inline uint32_t rgba_of(uint16_t c)
{
    if (!c) return 0;
    const uint32_t r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
    return (r | r >> 5) << 24 | (g | g >> 5) << 16 | (b | b >> 5) << 8 | ((c & 0x8000) ? 128u : 255u);
}

static uint64_t tex_key(const GpuHwStyle *s)
{
    /* (depth 3 reads as 15-bit, as on the console) */
    const bool clut = s->depth < 2;
    return (uint64_t)(s->page_x >> 6) | (uint64_t)(s->page_y >> 8) << 4 | (uint64_t)s->depth << 5 |
           (uint64_t)(clut ? s->clut_x >> 4 : 0) << 7 | (uint64_t)(clut ? s->clut_y : 0) << 13 |
           (uint64_t)s->u_keep << 22 | (uint64_t)s->u_set << 30 | (uint64_t)s->v_keep << 38 |
           (uint64_t)s->v_set << 46;
}

static inline uint32_t hash_of(uint64_t key) { return (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 52) & (BLOCK_HASH - 1); }

static void unhash(int id)
{
    int32_t *at = &block_hash[hash_of(blocks[id].key)];
    while (*at >= 0 && *at != id) at = &blocks[*at].next;
    if (*at == id) *at = blocks[id].next;
    blocks[id].valid = false;
}

static void decode_block(Block *e, const GpuHwStyle *s, int ou, int ov)
{
    const int size = class_size[e->cls];
    uint32_t *out = e->tex.data;
    const uint16_t *clut = vram + (s->clut_y & (VRAM_H - 1)) * VRAM_W;
    const int cx = s->clut_x;
    for (int y = 0; y < size; ++y) {
        const int vv = (((ov + y) & 255) & s->v_keep) | s->v_set;
        const uint16_t *row = vram + ((s->page_y + vv) & (VRAM_H - 1)) * VRAM_W;
        for (int x = 0; x < size; ++x) {
            const int uu = (((ou + x) & 255) & s->u_keep) | s->u_set;
            uint16_t c;
            if (s->depth == 0) {
                const unsigned i = (row[(s->page_x + (uu >> 2)) & (VRAM_W - 1)] >> ((uu & 3) * 4)) & 15;
                c = clut[(cx + i) & (VRAM_W - 1)];
            } else if (s->depth == 1) {
                const unsigned i = (row[(s->page_x + (uu >> 1)) & (VRAM_W - 1)] >> ((uu & 1) * 8)) & 255;
                c = clut[(cx + i) & (VRAM_W - 1)];
            } else { /* 2, and 3 as the console reads it */
                c = row[(s->page_x + uu) & (VRAM_W - 1)];
            }
            out[tile_offset((unsigned)x, (unsigned)y, (unsigned)size)] = rgba_of(c);
        }
    }
    GSPGPU_FlushDataCache(out, (u32)size * size * 4);
    /* What a VRAM write must hit to change it: the block's part of the page, or the page with a window. */
    const int shift = s->depth == 0 ? 2 : s->depth == 1 ? 1 : 0;
    if (s->u_keep != 0xFF || s->v_keep != 0xFF || ou + size > 256 || ov + size > 256) {
        e->vx0 = s->page_x, e->vy0 = s->page_y;
        e->vx1 = (int16_t)(s->page_x + (256 >> shift)), e->vy1 = (int16_t)(s->page_y + 256);
    } else {
        e->vx0 = (int16_t)(s->page_x + (ou >> shift)), e->vy0 = (int16_t)(s->page_y + ov);
        e->vx1 = (int16_t)(s->page_x + ((ou + size + (1 << shift) - 1) >> shift)), e->vy1 = (int16_t)(s->page_y + ov + size);
    }
}

/* The texture block holding texels [umin, umax] x [vmin, vmax] (umax may pass 255: the page repeats). Sets its
 * origin and size, or returns NULL when every block of the size is still in use. */
static C3D_Tex *texture_for(const GpuHwStyle *s, int umin, int vmin, int umax, int vmax, int *ou, int *ov, int *size)
{
    int cls = 0;
    *ou = umin & ~15, *ov = vmin & ~15;
    while (cls < CLASSES - 1 && (umax >= *ou + class_size[cls] || vmax >= *ov + class_size[cls])) ++cls;
    if (umax >= *ou + 256 || vmax >= *ov + 256) *ou = 0, *ov = 0; /* (all of the page, repeating) */
    *size = class_size[cls];
    const uint64_t key = tex_key(s) | (uint64_t)(*ou >> 4) << 54 | (uint64_t)(*ov >> 4) << 58 | (uint64_t)cls << 62;
    static int last = -1;
    if (last >= 0 && blocks[last].valid && blocks[last].key == key) {
        blocks[last].used = field;
        return &blocks[last].tex;
    }
    for (int32_t i = block_hash[hash_of(key)]; i >= 0; i = blocks[i].next)
        if (blocks[i].key == key) {
            blocks[i].used = field;
            last = i;
            return &blocks[i].tex;
        }
    /* A free block of the class: not used by a frame still on its way to the GPU. */
    int victim = -1;
    for (int n = 0; n < class_count[cls]; ++n) {
        const int i = class_first[cls] + class_clock[cls];
        class_clock[cls] = (class_clock[cls] + 1) % class_count[cls];
        if (!blocks[i].valid || blocks[i].used + SETS + 1 <= field) { victim = i; break; }
    }
    if (victim < 0) { ++tex_misses; return NULL; }
    if (!screen_tex_logged) {
        const int width = s->depth == 0 ? 64 : s->depth == 1 ? 128 : 256;
        for (int b = 0; b < nbuffers; ++b)
            if (buffers[b].w && overlaps(s->page_x, s->page_y, width, 256, buffers[b].x, buffers[b].y, buffers[b].w,
                                         buffers[b].h)) {
                fprintf(stderr, "gpu: texture page %d,%d lies in buffer %d (shows no picture)\n", s->page_x,
                        s->page_y, b);
                screen_tex_logged = true;
            }
    }
    Block *e = &blocks[victim];
    if (e->valid) unhash(victim);
    e->key = key;
    decode_block(e, s, *ou, *ov);
    e->valid = true;
    e->used = field;
    const uint32_t h = hash_of(key);
    e->next = block_hash[h];
    block_hash[h] = victim;
    ++decodes;
    last = victim;
    return &e->tex;
}

static void textures_invalidate(int x, int y, int w, int h)
{
    for (int i = 0; i < nblocks; ++i) {
        const Block *e = &blocks[i];
        if (!e->valid) continue;
        bool hit = wrapped_overlaps(x, y, w, h, e->vx0, e->vy0, e->vx1 - e->vx0, e->vy1 - e->vy0);
        const int depth = (int)((e->key >> 5) & 3);
        if (!hit && depth < 2) {
            const int cx = (int)((e->key >> 7) & 63) << 4, cy = (int)((e->key >> 13) & 511);
            hit = wrapped_overlaps(x, y, w, h, cx, cy, depth == 0 ? 16 : 256, 1);
        }
        if (hit) unhash(i);
    }
}

/* ---- the hooks ------------------------------------------------------------ */

static void scissor_of(const BufferRect *b, const int16_t area[4], int16_t sc[4])
{
    sc[0] = (int16_t)(area[0] > b->x ? area[0] - b->x : 0);
    sc[1] = (int16_t)(area[1] > b->y ? area[1] - b->y : 0);
    sc[2] = (int16_t)(area[2] + 1 < b->x + b->w ? area[2] + 1 - b->x : b->w);
    sc[3] = (int16_t)(area[3] + 1 < b->y + b->h ? area[3] + 1 - b->y : b->h);
}

static void bbox_of(const GpuHwVertex *v, int n, int bbox[4])
{
    bbox[0] = bbox[2] = v[0].x, bbox[1] = bbox[3] = v[0].y;
    for (int i = 1; i < n; ++i) {
        if (v[i].x < bbox[0]) bbox[0] = v[i].x;
        if (v[i].x > bbox[2]) bbox[2] = v[i].x;
        if (v[i].y < bbox[1]) bbox[1] = v[i].y;
        if (v[i].y > bbox[3]) bbox[3] = v[i].y;
    }
    --bbox[2], --bbox[3]; /* right and bottom edges are exclusive */
    if (bbox[2] < bbox[0]) bbox[2] = bbox[0];
    if (bbox[3] < bbox[1]) bbox[3] = bbox[1];
}

static bool hw_triangle(const GpuHwVertex v[3], const GpuHwStyle *s)
{
    if (!rec) return false;
    int bbox[4];
    bbox_of(v, 3, bbox);
    const int bi = buffer_for(s->area, bbox);
    if (bi == -2) return true;
    if (bi < 0) return false;
    const BufferRect *b = &buffers[bi];
    C3D_Tex *tex = NULL;
    int kind = KIND_FLAT, ou = 0, ov = 0, size = 256;
    if (s->textured) {
        int umin = v[0].u, umax = v[0].u, vmin = v[0].v, vmax = v[0].v;
        for (int i = 1; i < 3; ++i) {
            if (v[i].u < umin) umin = v[i].u;
            if (v[i].u > umax) umax = v[i].u;
            if (v[i].v < vmin) vmin = v[i].v;
            if (v[i].v > vmax) vmax = v[i].v;
        }
        if (!(tex = texture_for(s, umin, vmin, umax, vmax, &ou, &ov, &size))) return false;
        kind = s->raw ? KIND_TEX_RAW : KIND_TEX;
    }
    const float inv = 1.0f / (float)size;
    int16_t sc[4];
    scissor_of(b, s->area, sc);
    Cmd *c = begin(bi, kind, s->semi ? s->blend : OPAQUE, s->semi && s->textured, tex, sc, 3);
    if (!c) return true;
    float zs[3];
    depth_factors(v, 3, zs);
    for (int i = 0; i < 3; ++i) {
        const float z = zs[i];
        put((float)(v[i].x - b->x), (float)(v[i].y - b->y), z, (v[i].u - ou) * inv, 1.0f - (v[i].v - ov) * inv,
            v[i].r, v[i].g, v[i].b);
    }
    c->count += 3;
    return true;
}

static bool hw_rectangle(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t bl, const GpuHwStyle *s,
                         int u0, int v0)
{
    if (!rec || w <= 0 || h <= 0) return false;
    const int bbox[4] = {x, y, x + w - 1, y + h - 1};
    const int bi = buffer_for(s->area, bbox);
    if (bi == -2) return true;
    if (bi < 0) return false;
    const BufferRect *b = &buffers[bi];
    C3D_Tex *tex = NULL;
    int kind = KIND_FLAT, ou = 0, ov = 0, size = 256;
    if (s->textured) {
        if (!(tex = texture_for(s, u0, v0, u0 + w - 1, v0 + h - 1, &ou, &ov, &size))) return false;
        kind = s->raw ? KIND_TEX_RAW : KIND_TEX;
    }
    const float inv = 1.0f / (float)size;
    int16_t sc[4];
    scissor_of(b, s->area, sc);
    Cmd *c = begin(bi, kind, s->semi ? s->blend : OPAQUE, s->semi && s->textured, tex, sc, 6);
    if (!c) return true;
    const float x0 = (float)(x - b->x), y0 = (float)(y - b->y), x1 = x0 + (float)w, y1 = y0 + (float)h;
    const float s0 = (u0 - ou) * inv, s1 = (u0 + w - ou) * inv;
    const float t0 = 1.0f - (v0 - ov) * inv, t1 = 1.0f - (v0 + h - ov) * inv;
    put(x0, y0, 0, s0, t0, r, g, bl);
    put(x1, y0, 0, s1, t0, r, g, bl);
    put(x0, y1, 0, s0, t1, r, g, bl);
    put(x1, y0, 0, s1, t0, r, g, bl);
    put(x1, y1, 0, s1, t1, r, g, bl);
    put(x0, y1, 0, s0, t1, r, g, bl);
    c->count += 6;
    return true;
}

static bool hw_line(const GpuHwVertex v[2], const GpuHwStyle *s)
{
    if (!rec) return false;
    int bbox[4];
    bbox_of(v, 2, bbox);
    ++bbox[2], ++bbox[3];
    const int bi = buffer_for(s->area, bbox);
    if (bi == -2) return true;
    if (bi < 0) return false;
    const BufferRect *b = &buffers[bi];
    int16_t sc[4];
    scissor_of(b, s->area, sc);
    Cmd *c = begin(bi, KIND_FLAT, s->semi ? s->blend : OPAQUE, 0, NULL, sc, 6);
    if (!c) return true;
    const float ax = v[0].x - b->x + 0.5f, ay = v[0].y - b->y + 0.5f;
    const float bx = v[1].x - b->x + 0.5f, by = v[1].y - b->y + 0.5f;
    const bool wide = abs(v[1].x - v[0].x) >= abs(v[1].y - v[0].y);
    const float ox = wide ? 0.0f : 0.5f, oy = wide ? 0.5f : 0.0f;
    float zs[2];
    depth_factors(v, 2, zs);
    const float za = zs[0], zb = zs[1];
    put(ax - ox, ay - oy, za, 0, 0, v[0].r, v[0].g, v[0].b);
    put(bx - ox, by - oy, zb, 0, 0, v[1].r, v[1].g, v[1].b);
    put(ax + ox, ay + oy, za, 0, 0, v[0].r, v[0].g, v[0].b);
    put(bx - ox, by - oy, zb, 0, 0, v[1].r, v[1].g, v[1].b);
    put(bx + ox, by + oy, zb, 0, 0, v[1].r, v[1].g, v[1].b);
    put(ax + ox, ay + oy, za, 0, 0, v[0].r, v[0].g, v[0].b);
    c->count += 6;
    return true;
}

static bool hw_fill(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t bl)
{
    if (!rec || w <= 0 || h <= 0) return false;
    bool all = true, any = false;
    for (int bi = 0; bi < nbuffers; ++bi) {
        const BufferRect *b = &buffers[bi];
        if (!b->w || !overlaps(x, y, w, h, b->x, b->y, b->w, b->h)) continue;
        any = true;
        if (x < b->x || y < b->y || x + w > b->x + b->w || y + h > b->y + b->h) all = false;
        const int16_t sc[4] = {(int16_t)(x - b->x), (int16_t)(y - b->y), (int16_t)(x + w - b->x),
                               (int16_t)(y + h - b->y)};
        Cmd *c = begin(bi, KIND_FLAT, OPAQUE, 0, NULL, sc, 6);
        if (!c) continue;
        const float x0 = (float)sc[0], y0 = (float)sc[1], x1 = (float)sc[2], y1 = (float)sc[3];
        put(x0, y0, 0, 0, 0, r, g, bl);
        put(x1, y0, 0, 0, 0, r, g, bl);
        put(x0, y1, 0, 0, 0, r, g, bl);
        put(x1, y0, 0, 0, 0, r, g, bl);
        put(x1, y1, 0, 0, 0, r, g, bl);
        put(x0, y1, 0, 0, 0, r, g, bl);
        c->count += 6;
    }
    return any && all;
}

static void hw_written(const uint16_t *v, int x, int y, int w, int h)
{
    vram = v;
    static unsigned logged;
    for (int bi = 0; bi < nbuffers && logged < 60; ++bi)
        if (buffers[bi].w && wrapped_overlaps(x, y, w, h, buffers[bi].x, buffers[bi].y, buffers[bi].w, buffers[bi].h)) {
            fprintf(stderr, "gpu: field %lu write %d,%d %dx%d into buffer %d\n", (unsigned long)field, x, y, w, h, bi);
            ++logged;
        }
    textures_invalidate(x, y, w, h);
    if (!rec) return;
    /* A 24-bit picture's pixels take 1.5 halfwords each: its VRAM is wider than the buffer. */
    const bool rgb24 = gpu_display_rgb24();
    for (int bi = 0; bi < nbuffers; ++bi) {
        const BufferRect *b = &buffers[bi];
        if (x + w > VRAM_W || y + h > VRAM_H) continue; /* (a wrapping upload: none seen into a picture) */
        int bw = rgb24 ? b->w * 3 / 2 : b->w;
        if (b->x + bw > VRAM_W) bw = VRAM_W - b->x;
        if (!b->w || !overlaps(x, y, w, h, b->x, b->y, bw, b->h)) continue;
        const int x0 = x > b->x ? x : b->x, y0 = y > b->y ? y : b->y;
        const int x1 = x + w < b->x + bw ? x + w : b->x + bw, y1 = y + h < b->y + b->h ? y + h : b->y + b->h;
        const int cw = x1 - x0, ch = y1 - y0;
        const uint32_t bytes = (uint32_t)cw * ch * 2;
        if (cw > 1024 || ch > 512 || rec->nuploads == sizeof rec->uploads / sizeof *rec->uploads ||
            rec->arena_used + bytes > ARENA_BYTES) {
            if (!overflow_logged) fprintf(stderr, "gpu: uploads too big for a frame\n");
            overflow_logged = true;
            continue;
        }
        uint16_t *px = (uint16_t *)(rec->arena + rec->arena_used);
        for (int row = 0; row < ch; ++row) memcpy(px + row * cw, vram + (y0 + row) * VRAM_W + x0, (size_t)cw * 2);
        const int16_t sc[4] = {(int16_t)(x0 - b->x), (int16_t)(y0 - b->y), (int16_t)(x1 - b->x),
                               (int16_t)(y1 - b->y)};
        Cmd *c = begin(bi, KIND_UPLOAD, OPAQUE, 0, NULL, sc, 6);
        if (!c) continue;
        rec->uploads[rec->nuploads++] = (Upload){(uint8_t)bi, sc[0], sc[1], (int16_t)cw, (int16_t)ch, rec->arena_used};
        rec->arena_used += (bytes + 15) & ~15u;
        /* The staging texture holds the buffer's pixels at their place (1024x512, t from the top). */
        const float fx0 = sc[0], fy0 = sc[1], fx1 = sc[2], fy1 = sc[3];
        const float s0 = fx0 / 1024, s1 = fx1 / 1024, t0 = 1.0f - fy0 / 512, t1 = 1.0f - fy1 / 512;
        put(fx0, fy0, 0, s0, t0, 255, 255, 255);
        put(fx1, fy0, 0, s1, t0, 255, 255, 255);
        put(fx0, fy1, 0, s0, t1, 255, 255, 255);
        put(fx1, fy0, 0, s1, t0, 255, 255, 255);
        put(fx1, fy1, 0, s1, t1, 255, 255, 255);
        put(fx0, fy1, 0, s0, t1, 255, 255, 255);
        c->count += 6;
    }
}

static void hw_read(int x, int y, int w, int h)
{
    static unsigned logged;
    for (int bi = 0; bi < nbuffers && logged < 60; ++bi)
        if (buffers[bi].w && wrapped_overlaps(x, y, w, h, buffers[bi].x, buffers[bi].y, buffers[bi].w, buffers[bi].h)) {
            fprintf(stderr, "gpu: field %lu read %d,%d %dx%d from buffer %d\n", (unsigned long)field, x, y, w, h, bi);
            ++logged;
        }
    for (int bi = 0; bi < nbuffers && !read_logged; ++bi)
        if (buffers[bi].w && wrapped_overlaps(x, y, w, h, buffers[bi].x, buffers[bi].y, buffers[bi].w, buffers[bi].h)) {
            fprintf(stderr, "gpu: VRAM read from picture buffer %d (%d,%d %dx%d): stale there\n", bi, x, y, w, h);
            read_logged = true;
        }
}

static bool cmp_triangle(const GpuHwVertex v[3], const GpuHwStyle *s) { hw_triangle(v, s); return false; }
static bool cmp_rectangle(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, const GpuHwStyle *s, int u0,
                          int v0)
{
    hw_rectangle(x, y, w, h, r, g, b, s, u0, v0);
    return false;
}
static bool cmp_line(const GpuHwVertex v[2], const GpuHwStyle *s) { hw_line(v, s); return false; }
static bool cmp_fill(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b)
{
    hw_fill(x, y, w, h, r, g, b);
    return false;
}

static const GpuHw hooks = {hw_triangle, hw_rectangle, hw_line, hw_fill, hw_written, hw_read};
static const GpuHw compare_hooks = {cmp_triangle, cmp_rectangle, cmp_line, cmp_fill, hw_written, hw_read};

/* ---- replay (the host's thread) ------------------------------------------ */

typedef struct {
    C3D_RenderTarget *target[2];
    uint32_t gen;           /* the BufferRect generation its targets show */
    C3D_Tex staging;
    bool staging_init;
} HwBuffer;
static HwBuffer hwb[BUFFERS_MAX];
static DVLB_s *dvlb;
static shaderProgram_s program;
static int u_projection, u_eye;
static C3D_AttrInfo attr;
static bool active;
static double render_ms;
static unsigned frames_rendered, cmds_rendered;

/* Supersampling (tune aa): 1 none; 2 twice the lines (RGBA8, the transfer halves them); 4 twice both ways
 * (RGB565: four RGBA8 targets that size would not fit in VRAM). */
static int aa_x = 2, aa_y = 2;
static GPU_COLORBUF target_format = GPU_RB_RGB565;

static u32 transfer_flags(void)
{
    const u32 in = target_format == GPU_RB_RGB565 ? GX_TRANSFER_FMT_RGB565 : GX_TRANSFER_FMT_RGBA8;
    const u32 scale = aa_x == 2 ? GX_TRANSFER_SCALE_XY : aa_y == 2 ? GX_TRANSFER_SCALE_X : GX_TRANSFER_SCALE_NO;
    return GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(in) |
           GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(scale);
}

static void gte_depth(int sx, int sy, unsigned sz) { depth_put(sx, sy, sz); }

bool n3ds_gpu_init(void)
{
    if (n3ds_tune.soft_gpu) return false;
    aa_x = n3ds_tune.aa == 4 ? 2 : 1;
    aa_y = n3ds_tune.aa >= 2 ? 2 : 1;
    target_format = n3ds_tune.aa == 4 ? GPU_RB_RGB565 : GPU_RB_RGBA8;
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 16);
    dvlb = DVLB_ParseFile((u32 *)gpu_shbin, gpu_shbin_size);
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &dvlb->DVLE[0]);
    u_projection = shaderInstanceGetUniformLocation(program.vertexShader, "projection");
    u_eye = shaderInstanceGetUniformLocation(program.vertexShader, "eye");
    AttrInfo_Init(&attr);
    AttrInfo_AddLoader(&attr, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&attr, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&attr, 2, GPU_UNSIGNED_BYTE, 4);
    for (int i = 0; i < SETS; ++i) {
        sets[i].vbo = linearAlloc(sizeof(HwVertex) * VERTS_MAX);
        sets[i].cmds = malloc(sizeof(Cmd) * CMDS_MAX);
        sets[i].arena = malloc(ARENA_BYTES);
        if (!sets[i].vbo || !sets[i].cmds || !sets[i].arena) {
            fprintf(stderr, "gpu: out of memory for frame sets\n");
            return false;
        }
    }
    memset(block_hash, 0xFF, sizeof block_hash);
    blocks = calloc(640 + 320 + 64 + 16, sizeof *blocks);
    if (!blocks) return false;
    for (int cls = 0; cls < CLASSES; ++cls) {
        class_first[cls] = nblocks;
        const int size = class_size[cls];
        for (int k = 0; k < class_want[cls]; ++k) {
            if (linearSpaceFree() < (6u << 20) + (u32)size * size * 4) break;
            Block *e = &blocks[nblocks];
            if (!C3D_TexInit(&e->tex, (u16)size, (u16)size, GPU_RGBA8)) break;
            C3D_TexSetFilter(&e->tex, GPU_NEAREST, GPU_NEAREST);
            C3D_TexSetWrap(&e->tex, GPU_REPEAT, GPU_REPEAT);
            e->cls = (uint8_t)cls;
            e->next = -1;
            ++nblocks;
            ++class_count[cls];
        }
    }
    fprintf(stderr, "gpu: citro3d, texture blocks %d/%d/%d/%d, %lu bytes of linear memory left\n", class_count[0],
            class_count[1], class_count[2], class_count[3], (unsigned long)linearSpaceFree());
    rec = &sets[0];
    vram = gpu_vram();
    gte_depth_hook = gte_depth;
    gpu_hw = n3ds_tune.hw_compare ? &compare_hooks : &hooks;
    ship_scanout_off = !n3ds_tune.hw_compare;
    active = true;
    return true;
}

bool n3ds_gpu_active(void) { return active; }

/* Called while G waits for its next ask: the recorded frame handed over. */
void *n3ds_gpu_take(void)
{
    if (!active) return NULL;
    int dx, dy, dw, dh;
    gpu_display_rect(&dx, &dy, &dw, &dh);
    static int last[4];
    if (dx != last[0] || dy != last[1] || dw != last[2] || dh != last[3]) {
        if (dw != last[2] || dh != last[3] || field < 2000)
            fprintf(stderr, "gpu: field %lu display %d,%d %dx%d\n", (unsigned long)field, dx, dy, dw, dh);
        last[0] = dx, last[1] = dy, last[2] = dw, last[3] = dh;
    }
    int shown = buffer_containing(dx, dy, dx + (dw > 0 ? dw : 1) - 1, dy + (dh > 0 ? dh : 1) - 1);
    if (shown < 0 && dw >= 256 && dh >= 192) shown = buffer_add(dx, dy, dw, dh);
    if (shown >= 0) {
        BufferRect *b = &buffers[shown];
        b->mx = dx - b->x, b->my = dy - b->y, b->mw = dw, b->mh = dh;
    }
    FrameSet *done = rec;
    done->shown = shown;
    done->rgb24 = gpu_display_rgb24();
    done->rgb24_first = 0;
    if (done->rgb24 && shown >= 0 && done->nverts + 6 <= VERTS_MAX) {
        const BufferRect *b = &buffers[shown];
        const int px0 = b->mx * 2 / 3; /* (the display's x in halfwords: its first pixel) */
        const float x0 = (float)b->mx, y0 = (float)b->my, x1 = x0 + (float)b->mw, y1 = y0 + (float)b->mh;
        const float s0 = px0 / 1024.0f, s1 = (px0 + b->mw) / 1024.0f;
        const float t0 = 1.0f - b->my / 512.0f, t1 = 1.0f - (b->my + b->mh) / 512.0f;
        FrameSet *keep = rec;
        rec = done;
        done->rgb24_first = done->nverts;
        put(x0, y0, 0, s0, t0, 255, 255, 255);
        put(x1, y0, 0, s1, t0, 255, 255, 255);
        put(x0, y1, 0, s0, t1, 255, 255, 255);
        put(x1, y0, 0, s1, t0, 255, 255, 255);
        put(x1, y1, 0, s1, t1, 255, 255, 255);
        put(x0, y1, 0, s0, t1, 255, 255, 255);
        rec = keep;
    }
    memcpy(done->buffers, buffers, sizeof buffers);
    done->nbuffers = nbuffers;
    done->frame = field;
    GSPGPU_FlushDataCache(done->vbo, sizeof(HwVertex) * done->nverts);
    ++field;
    ++depth_stamp;
    rec = &sets[field % SETS];
    rec->ncmds = rec->nverts = rec->arena_used = rec->nuploads = 0;
    return done;
}

static void tile_upload(HwBuffer *h, const FrameSet *f, const Upload *u)
{
    if (!h->staging_init) {
        if (!C3D_TexInit(&h->staging, 1024, 512, GPU_RGBA8)) return;
        C3D_TexSetFilter(&h->staging, GPU_NEAREST, GPU_NEAREST);
        h->staging_init = true;
    }
    uint32_t *out = h->staging.data;
    const uint16_t *px = (const uint16_t *)(f->arena + u->at);
    if (f->rgb24) {
        /* Packed R, G, B bytes: the pixels wholly inside this upload, at their place in the picture. */
        const int b0 = u->x * 2, b1 = (u->x + u->w) * 2;
        for (int row = 0; row < u->h; ++row) {
            const uint8_t *bytes = (const uint8_t *)(px + row * u->w);
            for (int p = (b0 + 2) / 3; p * 3 + 3 <= b1 && p < 1024; ++p) {
                const uint8_t *c = bytes + (p * 3 - b0);
                out[tile_offset((unsigned)p, (unsigned)(u->y + row), 1024)] =
                    (uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 | 255u;
            }
        }
        return;
    }
    for (int row = 0; row < u->h; ++row)
        for (int col = 0; col < u->w; ++col) {
            const uint16_t c = px[row * u->w + col];
            const uint32_t r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
            out[tile_offset((unsigned)(u->x + col), (unsigned)(u->y + row), 1024)] =
                (r | r >> 5) << 24 | (g | g >> 5) << 16 | (b | b >> 5) << 8 | 255u;
        }
}

static void projection_for(const BufferRect *b, C3D_Mtx *m, float *px_scale)
{
    const float width = 320.0f, left = (400.0f - width) / 2;
    const float mw = (float)(b->mw > 0 ? b->mw : b->w), mh = (float)(b->mh > 0 ? b->mh : b->h);
    const float l = (float)b->mx - left * mw / width, r = l + 400.0f * mw / width;
    Mtx_OrthoTilt(m, l, r, (float)b->my + mh, (float)b->my, -1.0f, 1.0f, true);
    *px_scale = mw / width;
}

/* A command's scissor in the target (240 wide, 400 high: landscape x down from the top, y across from the right). */
static void scissor(const BufferRect *b, const Cmd *c)
{
    const float width = 320.0f, left = (400.0f - width) / 2;
    const float mw = (float)(b->mw > 0 ? b->mw : b->w), mh = (float)(b->mh > 0 ? b->mh : b->h);
    int sx0 = (int)(left + (c->sc[0] - b->mx) * width / mw), sx1 = (int)(left + (c->sc[2] - b->mx) * width / mw + 0.999f);
    int sy0 = (int)((c->sc[1] - b->my) * 240.0f / mh), sy1 = (int)((c->sc[3] - b->my) * 240.0f / mh + 0.999f);
    if (sx0 < 0) sx0 = 0;
    if (sy0 < 0) sy0 = 0;
    if (sx1 > 400) sx1 = 400;
    if (sy1 > 240) sy1 = 240;
    if (sx1 <= sx0 || sy1 <= sy0) { sx0 = sy0 = 0; sx1 = sy1 = 1; }
    C3D_SetScissor(GPU_SCISSOR_NORMAL, (240 - sy1) * aa_y, (400 - sx1) * aa_x, (240 - sy0) * aa_y, (400 - sx0) * aa_x);
}

static void blend(int semi)
{
    switch (semi) {
    case 0: /* B/2 + F/2 */
        C3D_BlendingColor(0x80808080);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_ALPHA, GPU_ONE_MINUS_CONSTANT_ALPHA, GPU_ONE, GPU_ZERO);
        break;
    case 1: /* B + F */
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ZERO);
        break;
    case 2: /* B - F */
        C3D_AlphaBlend(GPU_BLEND_REVERSE_SUBTRACT, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ZERO);
        break;
    case 3: /* B + F/4 */
        C3D_BlendingColor(0x40404040);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_ALPHA, GPU_ONE, GPU_ONE, GPU_ZERO);
        break;
    default:
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
        break;
    }
}

static void tex_env(int kind)
{
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    if (kind == KIND_FLAT) {
        C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    } else if (kind == KIND_TEX) {
        C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
        C3D_TexEnvFunc(env, C3D_RGB, GPU_MODULATE);
        C3D_TexEnvScale(env, C3D_RGB, GPU_TEVSCALE_2); /* (colour 128 is 1.0) */
        C3D_TexEnvSrc(env, C3D_Alpha, GPU_TEXTURE0, 0, 0);
        C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
    } else {
        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, 0, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    }
}

/* GPU state set only when it changes (citro3d sends what is set again with every draw). */
static struct { int alpha, blend; const C3D_Tex *tex; int16_t sc[4]; int sc_buffer; } state;

static void state_reset(void)
{
    state.alpha = state.blend = -2;
    state.tex = NULL;
    state.sc_buffer = -1;
}

static void set_alpha(int mode) /* -1 off, 0 not 0, 255/128 equal */
{
    if (mode == state.alpha) return;
    state.alpha = mode;
    if (mode < 0) C3D_AlphaTest(false, GPU_ALWAYS, 0);
    else if (mode == 0) C3D_AlphaTest(true, GPU_NOTEQUAL, 0);
    else C3D_AlphaTest(true, GPU_EQUAL, mode);
}

static void set_blend(int mode)
{
    if (mode == state.blend) return;
    state.blend = mode;
    blend(mode);
}

static void set_tex(C3D_Tex *tex)
{
    if (tex == state.tex) return;
    state.tex = tex;
    C3D_TexBind(0, tex);
}

static void replay_eye(const FrameSet *f, int eye, float eye_px)
{
    int target = -1, kind = -1;
    state_reset();
    for (uint32_t i = 0; i < f->ncmds; ++i) {
        const Cmd *c = &f->cmds[i];
        if (!c->count) continue;
        const BufferRect *b = &f->buffers[c->buffer];
        if (c->buffer != target) {
            target = c->buffer;
            C3D_FrameDrawOn(hwb[target].target[eye]);
            C3D_Mtx m;
            float scale;
            projection_for(b, &m, &scale);
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_projection, &m);
            C3D_FVUnifSet(GPU_VERTEX_SHADER, u_eye, (eye ? eye_px : -eye_px) * scale, 0, 0, 0);
        }
        if (c->kind == KIND_UPLOAD && (!hwb[c->buffer].staging_init || (f->rgb24 && c->buffer == f->shown)))
            continue; /* (a 24-bit picture: below) */
        if (c->kind != kind) tex_env(kind = c->kind);
        if (state.sc_buffer != c->buffer || memcmp(state.sc, c->sc, sizeof state.sc)) {
            state.sc_buffer = c->buffer;
            memcpy(state.sc, c->sc, sizeof state.sc);
            scissor(b, c);
        }
        if (c->kind == KIND_FLAT) {
            set_alpha(-1);
            set_blend(c->semi == OPAQUE ? -1 : c->semi);
            C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
        } else if (c->kind == KIND_UPLOAD) {
            set_tex(&hwb[c->buffer].staging);
            set_alpha(-1);
            set_blend(-1);
            C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
        } else {
            set_tex(c->tex);
            if (c->two_pass) {
                set_alpha(255);
                set_blend(-1);
                C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
                set_alpha(128);
                set_blend(c->semi);
                C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
            } else {
                set_alpha(0);
                set_blend(-1);
                C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
            }
        }
    }
    /* A 24-bit picture (a movie): its staging texture over the shown part, one quad. */
    if (f->rgb24 && f->shown >= 0 && hwb[f->shown].staging_init && f->rgb24_first) {
        const BufferRect *b = &f->buffers[f->shown];
        C3D_FrameDrawOn(hwb[f->shown].target[eye]);
        C3D_Mtx m;
        float scale;
        projection_for(b, &m, &scale);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_projection, &m);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, u_eye, 0, 0, 0, 0);
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
        tex_env(KIND_UPLOAD);
        set_tex(&hwb[f->shown].staging);
        set_alpha(-1);
        set_blend(-1);
        C3D_DrawArrays(GPU_TRIANGLES, (int)f->rgb24_first, 6);
    }
}

/* Draws a taken frame and shows its displayed buffer; slider 0..1. */
void n3ds_gpu_render(void *frame, float slider)
{
    FrameSet *f = frame;
    if (!f) return;
    const uint64_t t0 = svcGetSystemTick();
    const bool stereo = slider > 0.0f && n3ds_tune.stereo_strength > 0.0f;
    /* In 2D only the left eye is drawn. When the slider comes up, the right eye's pictures are stale: both are
     * drawn, but the left one is shown alone until the game has redrawn its buffers. */
    static bool right_stale = true;
    static int resync;
    if (!stereo) right_stale = true;
    else if (right_stale) right_stale = false, resync = 6;
    const bool show_right = stereo && !resync;
    if (resync && stereo) --resync;
    const float eye_px = stereo ? slider * n3ds_tune.stereo_strength * 0.5f : 0.0f;
    /* Nothing new and the same picture shown: the screen keeps the last transfer. */
    static int last_shown = -2;
    static float last_eye = -1;
    if (!f->ncmds && f->shown == last_shown && eye_px == last_eye) return;
    if (f->shown < 0 && !f->ncmds) return;
    last_shown = f->shown;
    last_eye = eye_px;
    const bool trace = false;
    if (trace) fprintf(stderr, "t frame %lu: %lu cmds %lu verts %lu uploads, shown %d\n", (unsigned long)f->frame,
                       (unsigned long)f->ncmds, (unsigned long)f->nverts, (unsigned long)f->nuploads, f->shown);
    C3D_FrameBegin(0);
    if (trace) fprintf(stderr, "t begun\n");
    for (int i = 0; i < f->nbuffers; ++i) {
        const bool fresh = hwb[i].gen != f->buffers[i].gen;
        hwb[i].gen = f->buffers[i].gen;
        for (int e = 0; e < 2; ++e) {
            if (!hwb[i].target[e]) {
                hwb[i].target[e] = C3D_RenderTargetCreate(240 * aa_y, 400 * aa_x, target_format, -1);
                if (!hwb[i].target[e]) fprintf(stderr, "gpu: no video memory for a target\n");
            } else if (!fresh) continue;
            if (hwb[i].target[e])
                C3D_RenderTargetClear(hwb[i].target[e], C3D_CLEAR_ALL, target_format == GPU_RB_RGB565 ? 0 : 0x000000FF, 0);
        }
    }
    for (uint32_t i = 0; i < f->nuploads; ++i) tile_upload(&hwb[f->uploads[i].buffer], f, &f->uploads[i]);
    for (int i = 0; i < f->nbuffers; ++i)
        if (hwb[i].staging_init) GSPGPU_FlushDataCache(hwb[i].staging.data, 1024 * 512 * 4);
    C3D_BindProgram(&program);
    C3D_SetAttrInfo(&attr);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf, f->vbo, sizeof(HwVertex), 3, 0x210);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    bool ok = true;
    for (int i = 0; i < f->nbuffers; ++i) ok = ok && hwb[i].target[0] && hwb[i].target[1];
    if (ok) {
        replay_eye(f, 0, eye_px);
        if (stereo) replay_eye(f, 1, eye_px);
    }
    gfxSet3D(show_right);
    if (f->shown >= 0 && ok) {
        C3D_RenderTargetSetOutput(hwb[f->shown].target[0], GFX_TOP, GFX_LEFT, transfer_flags());
        C3D_FrameDrawOn(hwb[f->shown].target[0]);
        if (show_right) {
            C3D_RenderTargetSetOutput(hwb[f->shown].target[1], GFX_TOP, GFX_RIGHT, transfer_flags());
            C3D_FrameDrawOn(hwb[f->shown].target[1]);
        }
    }
    if (trace) fprintf(stderr, "t replayed\n");
    C3D_FrameEnd(0);
    if (trace) fprintf(stderr, "t ended\n");
    render_ms += (svcGetSystemTick() - t0) * 1000.0 / SYSCLOCK_ARM11;
    ++frames_rendered;
    cmds_rendered += f->ncmds;
}

void n3ds_gpu_stats(double *ms, unsigned *frames, unsigned *cmds, unsigned *decoded)
{
    *ms = render_ms;
    *frames = frames_rendered;
    *cmds = cmds_rendered;
    *decoded = decodes;
    if (tex_misses) fprintf(stderr, "gpu: %u texture cache misses (primitives dropped)\n", tex_misses);
    if (n3ds_tune.profile)
        fprintf(stderr, "depth: %u projections, vertices hit %u none %u from-primitive %u\n", depth_puts,
                depth_stats[0], depth_stats[1], depth_stats[2]);
    memset(depth_stats, 0, sizeof depth_stats);
    depth_puts = 0;
    render_ms = 0;
    frames_rendered = cmds_rendered = decodes = tex_misses = 0;
}

/* Test runs: the cached 256 blocks as PPM (alpha 0 magenta), named by their page and CLUT. */
void n3ds_gpu_dump_textures(const char *dir)
{
    static uint8_t rgb[256 * 256 * 3];
    for (int i = 0; i < nblocks; ++i) {
        const Block *e = &blocks[i];
        if (!e->valid || e->cls != CLASSES - 1) continue;
        const uint32_t *px = e->tex.data;
        for (unsigned y = 0; y < 256; ++y)
            for (unsigned x = 0; x < 256; ++x) {
                const uint32_t c = px[tile_offset(x, y, 256)];
                uint8_t *o = rgb + (y * 256 + x) * 3;
                if (!(c & 255)) o[0] = 255, o[1] = 0, o[2] = 255;
                else o[0] = (uint8_t)(c >> 24), o[1] = (uint8_t)(c >> 16), o[2] = (uint8_t)(c >> 8);
            }
        char path[160];
        const unsigned long long k = e->key;
        snprintf(path, sizeof path, "%s/tex_p%llu_%llu_d%llu_c%llu_%llu.ppm", dir, (k & 15) << 6, ((k >> 4) & 1) << 8,
                 (k >> 5) & 3, ((k >> 7) & 63) << 4, (k >> 13) & 511);
        FILE *f = fopen(path, "wb");
        if (!f) continue;
        fprintf(f, "P6\n256 256\n255\n");
        fwrite(rgb, 1, sizeof rgb, f);
        fclose(f);
    }
}

/* Test runs: the top screen's framebuffers as they will be shown, written as PPM (left, then _r). */
void n3ds_gpu_shot(const char *path_left, const char *path_right, bool right)
{
    C3D_FrameSync();
    gspWaitForVBlank();
    gspWaitForVBlank();
    for (int e = 0; e < (right ? 2 : 1); ++e) {
        const uint8_t *fb = gfxGetFramebuffer(GFX_TOP, e ? GFX_RIGHT : GFX_LEFT, NULL, NULL);
        FILE *out = fopen(e ? path_right : path_left, "wb");
        if (!out) continue;
        fprintf(out, "P6\n400 240\n255\n");
        static uint8_t row[400 * 3];
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < 400; ++x) {
                const uint8_t *p = fb + (x * 240 + (239 - y)) * 3;
                row[x * 3] = p[2], row[x * 3 + 1] = p[1], row[x * 3 + 2] = p[0];
            }
            fwrite(row, 1, sizeof row, out);
        }
        fclose(out);
    }
}
