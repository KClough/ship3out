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
#include "scene_shbin.h"
#include "scene/scene.h"
#include "scene/scene_sprite.h"
#include "scene/scene_camera.h"
#include "scene/scene_pose.h"
#include <math.h>

/* ---- recording (G's thread) ---------------------------------------------- */

enum { KIND_FLAT, KIND_TEX, KIND_TEX_RAW, KIND_UPLOAD };
enum { OPAQUE = 255 };
enum { BUFFERS_MAX = 4, SETS = 3, VERTS_MAX = 90000, CMDS_MAX = 12000, ARENA_BYTES = 3 << 20 };
/* Texture blocks: 32..256 texels square at any 16-texel origin, by class. */
enum { CLASSES = 4, BLOCK_HASH = 4096 };
static const int class_size[CLASSES] = {32, 64, 128, 256};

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
    int movie;              /* the converted movie picture shown (n3ds_movie.c), 0 none */
    uint32_t movie_first;
    bool movie_gap;         /* before or after a converted movie: black (VRAM still holds the licence text) */
    uint32_t rgb24_first;   /* its quad's vertices in vbo (0: none) */
    uint32_t frame;
} FrameSet;

static FrameSet sets[SETS];
static FrameSet *rec;                /* the set G records into */
static BufferRect buffers[BUFFERS_MAX];
static int nbuffers;
static const uint16_t *vram;
static uint32_t field;               /* fields taken */
static uint32_t scene_stamp = 2;     /* race pictures built */
static bool overflow_logged, read_logged, screen_tex_logged;
static unsigned break_why[5];
static unsigned class_use[4]; /* texture lookups per second by block size */ /* new commands per second, by why the last one could not grow */

typedef struct {
    C3D_Tex *tex;                    /* its class's atlas, or its own texture (256) */
    uint16_t ax, ay;                 /* its square in the atlas */
    uint64_t key;                    /* page, colours, CLUT, window; origin and class on top */
    uint32_t used;                   /* the last field a frame using it was taken */
    uint32_t scene;                  /* the last race picture that uses it (scene_stamp) */
    int32_t next;                    /* hash chain */
    int16_t vx0, vy0, vx1, vy1;      /* the VRAM it was decoded from (page part; whole page with a window) */
    uint8_t cls;
    bool valid;
} Block;
static Block *blocks;
static int nblocks, class_first[CLASSES], class_count[CLASSES], class_clock[CLASSES];
/* Blocks of 32, 64 and 128 share one atlas per size, so consecutive draws from different blocks merge
 * (texture changes were 85-90% of draws). 256 keeps its own textures: it repeats past the page edge. */
/* 32 and 64 share one atlas (primitives alternate between them: separate atlases still split ~5000 draws a
 * second); 64 has an overflow atlas for when its share is all in use; 128 has its own. Azahar's peak use in a
 * race: 167 of 32, 131 of 64, 30 of 128. */
static C3D_Tex atlas_small, atlas_128, atlas_64_more;
static int more_first, more_count, more_clock; /* the 64 overflow blocks */
static C3D_Tex own_256[16];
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
    n3ds_logf("gpu: buffer %d at %d,%d %dx%d\n", slot, x, y, w, h);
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
        n3ds_logf("gpu: area %d,%d-%d,%d drawn in software\n", a[0], a[1], a[2], a[3]);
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
        if (!overflow_logged) n3ds_logf("gpu: frame too big (%lu vertices)\n", (unsigned long)rec->nverts);
        overflow_logged = true;
        return NULL;
    }
    if (rec->ncmds) {
        Cmd *l = &rec->cmds[rec->ncmds - 1];
        if (l->buffer == buffer && l->kind == kind && l->semi == semi && l->two_pass == two_pass && l->tex == tex &&
            !memcmp(l->sc, sc, sizeof l->sc))
            return l;
        /* why a new command (profile): 0 buffer, 1 kind, 2 blend, 3 texture, 4 scissor */
        if (l->buffer != buffer) ++break_why[0];
        else if (l->kind != kind) ++break_why[1];
        else if (l->semi != semi || l->two_pass != two_pass) ++break_why[2];
        else if (l->tex != tex) ++break_why[3];
        else ++break_why[4];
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
    const int aw = e->tex->width;
    uint32_t *out = e->tex->data;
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
            out[tile_offset((unsigned)(e->ax + x), (unsigned)(e->ay + y), (unsigned)aw)] = rgba_of(c);
        }
    }
    /* Each row of 8x8 tiles holds the block's tiles side by side: one flush per tile row. */
    for (int ty = 0; ty < size; ty += 8)
        GSPGPU_FlushDataCache(out + tile_offset(e->ax, (unsigned)(e->ay + ty), (unsigned)aw), (u32)size * 8 * 4);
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

static uint32_t block_sum(const Block *e)
{
    const int size = class_size[e->cls];
    uint32_t sum = 0;
    for (int ty = 0; ty < size; ty += 8) {
        const uint32_t *p = (const uint32_t *)e->tex->data + tile_offset(e->ax, (unsigned)(e->ay + ty), e->tex->width);
        for (int i = 0; i < size * 8; ++i) sum = (sum << 5 | sum >> 27) ^ p[i];
    }
    return sum;
}

/* Every fourth race picture one of the textures it uses is decoded from VRAM again: should one ever hold something else
 * (letters on the walls were seen once on the console, never found again), it is right again within seconds, and
 * the log says so. Called with tex_lock held. */
static unsigned healed, checked;
static void texture_check(void)
{
    static int at;
    static unsigned turn;
    if (++turn & 3) return;
    for (int n = 0; n < nblocks; ++n) {
        Block *e = &blocks[at];
        const int id = at;
        at = (at + 1) % nblocks;
        if (!e->valid || e->scene != scene_stamp || e->cls == CLASSES - 1) continue;
        const uint64_t k = e->key;
        const GpuHwStyle s = {.page_x = (int16_t)((k & 15) << 6), .page_y = (int16_t)((k >> 4 & 1) << 8),
                              .depth = (uint8_t)(k >> 5 & 3), .clut_x = (int16_t)((k >> 7 & 63) << 4),
                              .clut_y = (int16_t)(k >> 13 & 511), .u_keep = (uint8_t)(k >> 22),
                              .u_set = (uint8_t)(k >> 30), .v_keep = (uint8_t)(k >> 38), .v_set = (uint8_t)(k >> 46)};
        const uint32_t before = block_sum(e);
        decode_block(e, &s, (int)(k >> 54 & 15) << 4, (int)(k >> 58 & 15) << 4);
        ++checked;
        if (block_sum(e) != before && healed++ < 40)
            n3ds_logf("gpu: texture block %d (size %d, page %d,%d, colours %d,%d) held something else; restored\n", id,
                      class_size[e->cls], s.page_x, s.page_y, s.clut_x, s.clut_y);
        return;
    }
}

/* The texture block holding texels [umin, umax] x [vmin, vmax] (umax may pass 255: the page repeats). Sets its
 * origin and size, or returns NULL when every block of the size is still in use. */
typedef struct { int ou, ov, size; float sx, sy, s_scale, t_scale; float lo_u, hi_u, lo_v, hi_v; } TexPlace;

/* Texel (u, v) of the page to the block's texture coordinates; inside its own square when it is in an atlas. */
static inline void tex_coord(const TexPlace *p, float u, float v, float *s, float *t)
{
    if (u < p->lo_u) u = p->lo_u;
    if (u > p->hi_u) u = p->hi_u;
    if (v < p->lo_v) v = p->lo_v;
    if (v > p->hi_v) v = p->hi_v;
    *s = p->sx + (u - p->ou) * p->s_scale;
    *t = p->sy - (v - p->ov) * p->t_scale;
}

static void place_of(const Block *e, int ou, int ov, int size, TexPlace *p)
{
    const float w = e->tex->width, h = e->tex->height;
    p->ou = ou, p->ov = ov, p->size = size;
    p->s_scale = 1.0f / w, p->t_scale = 1.0f / h;
    p->sx = e->ax / w, p->sy = 1.0f - e->ay / h;
    if (e->cls == CLASSES - 1) {
        p->lo_u = p->lo_v = -1e9f, p->hi_u = p->hi_v = 1e9f; /* (repeats) */
    } else {
        const float inset = 1.0f / 64.0f;
        p->lo_u = ou + inset, p->hi_u = ou + size - inset;
        p->lo_v = ov + inset, p->hi_v = ov + size - inset;
    }
}

static C3D_Tex *texture_for_locked(const GpuHwStyle *s, int umin, int vmin, int umax, int vmax, TexPlace *place);
static int last = -1; /* the block texture_for found last */
/* The cache is shared by G's recording and the scene renderer on core 0. */
static LightLock tex_lock;
static C3D_Tex *texture_for(const GpuHwStyle *s, int umin, int vmin, int umax, int vmax, TexPlace *place)
{
    LightLock_Lock(&tex_lock);
    C3D_Tex *t = texture_for_locked(s, umin, vmin, umax, vmax, place);
    LightLock_Unlock(&tex_lock);
    return t;
}

/* Free to hold another texture: no frame on its way to the GPU uses it, nor the race picture the GPU may still
 * draw while the next one is built (even if VRAM has changed under it: its picture is still read). */
static inline bool block_free(const Block *b)
{
    if (b->scene + 2 > scene_stamp && b->used + 30 > field) return false;
    return !b->valid || b->used + SETS + 1 <= field;
}

static C3D_Tex *texture_for_locked(const GpuHwStyle *s, int umin, int vmin, int umax, int vmax, TexPlace *place)
{
    int ou_, ov_, size_;
    int *ou = &ou_, *ov = &ov_, *size = &size_;
    int cls = 0;
    *ou = umin & ~15, *ov = vmin & ~15;
    while (cls < CLASSES - 1 && (umax >= *ou + class_size[cls] || vmax >= *ov + class_size[cls])) ++cls;
    if (umax >= *ou + 256 || vmax >= *ov + 256) *ou = 0, *ov = 0; /* (all of the page, repeating) */
    *size = class_size[cls];
    const uint64_t key = tex_key(s) | (uint64_t)(*ou >> 4) << 54 | (uint64_t)(*ov >> 4) << 58 | (uint64_t)cls << 62;
    ++class_use[cls];
    if (last >= 0 && blocks[last].valid && blocks[last].key == key) {
        blocks[last].used = field;
        place_of(&blocks[last], *ou, *ov, *size, place);
        return blocks[last].tex;
    }
    for (int32_t i = block_hash[hash_of(key)]; i >= 0; i = blocks[i].next)
        if (blocks[i].key == key) {
            blocks[i].used = field;
            last = i;
            place_of(&blocks[i], *ou, *ov, *size, place);
            return blocks[i].tex;
        }
    /* A free block of the class: not used by a frame still on its way to the GPU. */
    int victim = -1;
    for (int n = 0; n < class_count[cls]; ++n) {
        const int i = class_first[cls] + class_clock[cls];
        class_clock[cls] = (class_clock[cls] + 1) % class_count[cls];
        if (block_free(&blocks[i])) { victim = i; break; }
    }
    if (victim < 0 && cls == 1)
        for (int n = 0; n < more_count; ++n) {
            const int i = more_first + more_clock;
            more_clock = (more_clock + 1) % more_count;
            if (block_free(&blocks[i])) { victim = i; break; }
        }
    if (victim < 0) { ++tex_misses; return NULL; }
    if (!screen_tex_logged) {
        const int width = s->depth == 0 ? 64 : s->depth == 1 ? 128 : 256;
        for (int b = 0; b < nbuffers; ++b)
            if (buffers[b].w && overlaps(s->page_x, s->page_y, width, 256, buffers[b].x, buffers[b].y, buffers[b].w,
                                         buffers[b].h)) {
                n3ds_logf("gpu: texture page %d,%d lies in buffer %d (shows no picture)\n", s->page_x,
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
    place_of(e, *ou, *ov, *size, place);
    return e->tex;
}

static void textures_invalidate(int x, int y, int w, int h)
{
    LightLock_Lock(&tex_lock);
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
    LightLock_Unlock(&tex_lock);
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
    int kind = KIND_FLAT;
    TexPlace place = {0};
    if (s->textured) {
        int umin = v[0].u, umax = v[0].u, vmin = v[0].v, vmax = v[0].v;
        for (int i = 1; i < 3; ++i) {
            if (v[i].u < umin) umin = v[i].u;
            if (v[i].u > umax) umax = v[i].u;
            if (v[i].v < vmin) vmin = v[i].v;
            if (v[i].v > vmax) vmax = v[i].v;
        }
        if (!(tex = texture_for(s, umin, vmin, umax, vmax, &place))) return false;
        kind = s->raw ? KIND_TEX_RAW : KIND_TEX;
    }
    int16_t sc[4];
    scissor_of(b, s->area, sc);
    Cmd *c = begin(bi, kind, s->semi ? s->blend : OPAQUE, s->semi && s->textured, tex, sc, 3);
    if (!c) return true;
    float zs[3];
    depth_factors(v, 3, zs);
    for (int i = 0; i < 3; ++i) {
        const float z = zs[i];
        float ts = 0, tt = 0;
        if (tex) tex_coord(&place, v[i].u, v[i].v, &ts, &tt);
        put((float)(v[i].x - b->x), (float)(v[i].y - b->y), z, ts, tt, v[i].r, v[i].g, v[i].b);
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
    int kind = KIND_FLAT;
    TexPlace place = {0};
    if (s->textured) {
        if (!(tex = texture_for(s, u0, v0, u0 + w - 1, v0 + h - 1, &place))) return false;
        kind = s->raw ? KIND_TEX_RAW : KIND_TEX;
    }
    int16_t sc[4];
    scissor_of(b, s->area, sc);
    Cmd *c = begin(bi, kind, s->semi ? s->blend : OPAQUE, s->semi && s->textured, tex, sc, 6);
    if (!c) return true;
    const float x0 = (float)(x - b->x), y0 = (float)(y - b->y), x1 = x0 + (float)w, y1 = y0 + (float)h;
    float s0 = 0, s1 = 0, t0 = 0, t1 = 0;
    if (tex) {
        tex_coord(&place, (float)u0, (float)v0, &s0, &t0);
        tex_coord(&place, (float)(u0 + w), (float)(v0 + h), &s1, &t1);
    }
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

/* Texels written into VRAM so far: a race picture is only drawn while the textures it was sent with are there. */
static volatile uint32_t vram_writes;
static unsigned written_most;
uint32_t n3ds_gpu_vram_writes(void) { return vram_writes; }

static void hw_written(const uint16_t *v, int x, int y, int w, int h)
{
    vram = v;
    vram_writes += (uint32_t)(w * h);
    if ((unsigned)(w * h) > written_most) written_most = (unsigned)(w * h);
    static unsigned logged;
    for (int bi = 0; bi < nbuffers && logged < 60; ++bi)
        if (buffers[bi].w && wrapped_overlaps(x, y, w, h, buffers[bi].x, buffers[bi].y, buffers[bi].w, buffers[bi].h)) {
            n3ds_logf("gpu: field %lu write %d,%d %dx%d into buffer %d\n", (unsigned long)field, x, y, w, h, bi);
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
            if (!overflow_logged) n3ds_logf("gpu: uploads too big for a frame\n");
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
            n3ds_logf("gpu: field %lu read %d,%d %dx%d from buffer %d\n", (unsigned long)field, x, y, w, h, bi);
            ++logged;
        }
    for (int bi = 0; bi < nbuffers && !read_logged; ++bi)
        if (buffers[bi].w && wrapped_overlaps(x, y, w, h, buffers[bi].x, buffers[bi].y, buffers[bi].w, buffers[bi].h)) {
            n3ds_logf("gpu: VRAM read from picture buffer %d (%d,%d %dx%d): stale there\n", bi, x, y, w, h);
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
    C3D_Tex tex[2];                 /* each eye's picture, drawn at twice the screen's size (render_w x render_h) */
    bool tex_init[2];
    C3D_RenderTarget *target[2];
    uint32_t gen;           /* the BufferRect generation its targets show */
    int map[4];             /* the shown part its targets were drawn for: a new one clears them */
    bool unused_staging; /* (one staging texture for all buffers now: shared_staging) */
} HwBuffer;
static HwBuffer hwb[BUFFERS_MAX];
static DVLB_s *dvlb;
static shaderProgram_s program;
static int u_projection, u_eye;
static C3D_AttrInfo attr;
static bool active;
static double render_ms;
static unsigned frames_rendered, cmds_rendered;
static unsigned draw_calls, tex_binds, pictures; /* per-second counts: draws sent, texture changes, display flips */

/* Each buffer is drawn into a texture at render_w x render_h (aa 2: 640x480, twice the 320x240 it fills on the
 * screen), and a present pass draws it onto the screen filtered: every screen pixel averages 2x2 drawn ones. A
 * 320x240 menu is then an exact 2x drawing shown 1:1; the transfer's own scaler (aa 4 before) hung the console. */
static int render_w = 640, render_h = 480, tex_w = 1024, tex_h = 512;
static C3D_RenderTarget *screen[2];
/* 2D: the top screen's 800x240 mode, twice the columns. Its picture takes the memory of the two eyes' pictures,
 * and has as many pixels to fill as they do together. */
static C3D_RenderTarget *screen_wide;
static HwVertex *present_vbo;

static bool screens_init(void)
{
    bool new3ds = false;
    APT_CheckNew3DS(&new3ds);
    for (int e = 0; e < 2; ++e) {
        screen[e] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
        if (!screen[e]) return false;
    }
    if (!n3ds_tune.sharp || !new3ds) return true; /* (an Old 2DS has no such mode) */
    /* The two eyes' memory given back, then one block for both uses. */
    const size_t eye = 240 * 400 * 4;
    for (int e = 0; e < 2; ++e) vramFree(screen[e]->frameBuf.colorBuf);
    screen_wide = C3D_RenderTargetCreate(240, 800, GPU_RB_RGBA8, -1);
    uint8_t *both = screen_wide ? screen_wide->frameBuf.colorBuf : NULL;
    for (int e = 0; e < 2; ++e) {
        void *pixels = both ? both + e * eye : vramAlloc(eye);
        if (!pixels) return false;
        C3D_FrameBufColor(&screen[e]->frameBuf, pixels, GPU_RB_RGBA8);
    }
    return true;
}

#define SCREEN_TRANSFER_FLAGS                                                                                   \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |                           \
     GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |              \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

static void gte_depth(int sx, int sy, unsigned sz) { depth_put(sx, sy, sz); }

static bool scene_init(void);

bool n3ds_gpu_init(void)
{
    if (n3ds_tune.soft_gpu) return false;
    LightLock_Init(&tex_lock);
    if (n3ds_tune.aa == 1) render_w = 320, render_h = 240, tex_w = 512, tex_h = 256;
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 16);
    if (!screens_init()) { n3ds_logf("gpu: no video memory for the screen\n"); return false; }
    if (n3ds_tune.renderer && !scene_init()) n3ds_logf("gpu: no scene renderer\n");
    /* The present quad: the picture's 4:3 part of the top screen, from the buffer texture's drawn corner. */
    present_vbo = linearAlloc(sizeof(HwVertex) * 12);
    {
        const float s1 = (float)render_w / tex_w, t1 = 1.0f - (float)render_h / tex_h;
        const HwVertex q[6] = {
            {40, 0, 0, 1, 0, 1, 255, 255, 255, 255},   {360, 0, 0, 1, s1, 1, 255, 255, 255, 255},
            {40, 240, 0, 1, 0, t1, 255, 255, 255, 255}, {360, 0, 0, 1, s1, 1, 255, 255, 255, 255},
            {360, 240, 0, 1, s1, t1, 255, 255, 255, 255}, {40, 240, 0, 1, 0, t1, 255, 255, 255, 255},
        };
        memcpy(present_vbo, q, sizeof q);
        /* The scene renderer's widescreen picture: 800 of the texture's columns over the whole screen. */
        const float w1 = (float)render_w * 1.25f / tex_w;
        const HwVertex wq[6] = {
            {0, 0, 0, 1, 0, 1, 255, 255, 255, 255},   {400, 0, 0, 1, w1, 1, 255, 255, 255, 255},
            {0, 240, 0, 1, 0, t1, 255, 255, 255, 255}, {400, 0, 0, 1, w1, 1, 255, 255, 255, 255},
            {400, 240, 0, 1, w1, t1, 255, 255, 255, 255}, {0, 240, 0, 1, 0, t1, 255, 255, 255, 255},
        };
        memcpy(present_vbo + 6, wq, sizeof wq);
        GSPGPU_FlushDataCache(present_vbo, sizeof q + sizeof wq);
    }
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
            n3ds_logf("gpu: out of memory for frame sets\n");
            return false;
        }
    }
    memset(block_hash, 0xFF, sizeof block_hash);
    blocks = calloc(160 + 384 + 64 + 16 + 128, sizeof *blocks);
    if (!blocks) return false;
    {
        /* class, atlas, slots, slot columns, first row */
        static const struct { int cls; C3D_Tex *tex; int n, per_row, y0; } pools[] = {
            {1, &atlas_small, 160, 16, 0},   /* 64s: rows 0-639 */
            {0, &atlas_small, 384, 32, 640}, /* 32s: rows 640-1023 */
            {2, &atlas_128, 64, 8, 0},
        };
        bool small_ok = C3D_TexInit(&atlas_small, 1024, 1024, GPU_RGBA8);
        bool big_ok = C3D_TexInit(&atlas_128, 1024, 1024, GPU_RGBA8);
        for (int cls = 0; cls < CLASSES - 1; ++cls) {
            class_first[cls] = nblocks;
            for (size_t p = 0; p < sizeof pools / sizeof *pools; ++p) {
                if (pools[p].cls != cls || !(pools[p].tex == &atlas_small ? small_ok : big_ok)) continue;
                const int size = class_size[cls];
                for (int k = 0; k < pools[p].n; ++k) {
                    Block *e = &blocks[nblocks++];
                    e->tex = pools[p].tex;
                    e->ax = (uint16_t)(k % pools[p].per_row * size);
                    e->ay = (uint16_t)(pools[p].y0 + k / pools[p].per_row * size);
                    e->cls = (uint8_t)cls;
                    e->next = -1;
                    ++class_count[cls];
                }
            }
        }
        class_first[CLASSES - 1] = nblocks;
        for (int k = 0; k < 16; ++k) {
            const int size = 256;
            if (linearSpaceFree() < (6u << 20) + (u32)size * size * 4) break;
            if (!C3D_TexInit(&own_256[k], (u16)size, (u16)size, GPU_RGBA8)) break;
            C3D_TexSetFilter(&own_256[k], GPU_NEAREST, GPU_NEAREST);
            C3D_TexSetWrap(&own_256[k], GPU_REPEAT, GPU_REPEAT);
            Block *e = &blocks[nblocks++];
            e->tex = &own_256[k];
            e->cls = CLASSES - 1;
            e->next = -1;
            ++class_count[CLASSES - 1];
        }
        more_first = nblocks;
        if (C3D_TexInit(&atlas_64_more, 1024, 512, GPU_RGBA8))
            for (int k = 0; k < 128; ++k) {
                Block *e = &blocks[nblocks++];
                e->tex = &atlas_64_more;
                e->ax = (uint16_t)(k % 16 * 64), e->ay = (uint16_t)(k / 16 * 64);
                e->cls = 1;
                e->next = -1;
                ++more_count;
            }
        C3D_Tex *atl[] = {&atlas_small, &atlas_128, &atlas_64_more};
        for (int i = 0; i < 3; ++i) {
            C3D_TexSetFilter(atl[i], GPU_NEAREST, GPU_NEAREST);
            C3D_TexSetWrap(atl[i], GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        }
    }
    n3ds_logf("gpu: citro3d, texture blocks %d/%d/%d/%d, %lu bytes of linear memory left\n", class_count[0],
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

/* Room for G to record another field into the same set (the picture thread is still drawing the last one). */
bool n3ds_gpu_can_defer(void)
{
    return active && rec->nverts < VERTS_MAX / 2 && rec->ncmds < CMDS_MAX / 2 && rec->arena_used < ARENA_BYTES / 2 &&
           rec->nuploads < 256;
}

/* Called while G waits for its next ask: the recorded frame handed over. */
void *n3ds_gpu_take(void)
{
    if (!active) return NULL;
    int dx, dy, dw, dh;
    gpu_display_rect(&dx, &dy, &dw, &dh);
    static int last[4];
    if (dx != last[0] || dy != last[1] || dw != last[2] || dh != last[3]) {
        if (dw != last[2] || dh != last[3])
            n3ds_logf( "gpu: field %lu display %d,%d %dx%d\n", (unsigned long)field, dx, dy, dw, dh);
        last[0] = dx, last[1] = dy, last[2] = dw, last[3] = dh;
    }
    int shown = buffer_containing(dx, dy, dx + (dw > 0 ? dw : 1) - 1, dy + (dh > 0 ? dh : 1) - 1);
    if (shown < 0 && dw >= 256 && dh >= 192) shown = buffer_add(dx, dy, dw, dh);
    if (shown >= 0) {
        BufferRect *b = &buffers[shown];
        b->mx = dx - b->x, b->my = dy - b->y, b->mw = dw, b->mh = dh;
    }
    static int flip_x = -1, flip_y = -1;
    if (dx != flip_x || dy != flip_y) ++pictures, flip_x = dx, flip_y = dy;
    FrameSet *done = rec;
    done->shown = shown;
    done->rgb24 = gpu_display_rgb24();
    done->rgb24_first = 0;
    int mvx, mvy, mvw, mvh;
    done->movie = done->rgb24 && shown >= 0 && done->nverts + 12 <= VERTS_MAX ? n3ds_movie_due(&mvx, &mvy, &mvw, &mvh) : 0;
    done->movie_gap = done->rgb24 && shown >= 0 && !done->movie && n3ds_movie_native();
    if (done->movie) {
        const float x0 = (float)(buffers[shown].mx + mvx), y0 = (float)(buffers[shown].my + mvy);
        const float x1 = x0 + (float)mvw, y1 = y0 + (float)mvh, s1 = mvw / 512.0f, t1 = 1.0f - mvh / 256.0f;
        done->movie_first = done->nverts;
        put(x0, y0, 0, 0, 1, 255, 255, 255);
        put(x1, y0, 0, s1, 1, 255, 255, 255);
        put(x0, y1, 0, 0, t1, 255, 255, 255);
        put(x1, y0, 0, s1, 1, 255, 255, 255);
        put(x1, y1, 0, s1, t1, 255, 255, 255);
        put(x0, y1, 0, 0, t1, 255, 255, 255);
    }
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

/* One staging texture for all buffers' uploads (only one buffer receives them at a time: loading screens,
 * movies); one per buffer took 2 MB each of main memory. */
static C3D_Tex shared_staging;
static bool shared_staging_init;

/* Converted movies: the picture on display, read by the GPU as it is on the card. Two, as the GPU may still be
 * reading the last one. */
static C3D_Tex movie_tex[2];
static int movie_now = -1, movie_held;
static void movie_load(int picture)
{
    static bool init;
    if (!init) {
        for (int i = 0; i < 2; ++i) {
            if (!C3D_TexInit(&movie_tex[i], 512, 256, GPU_ETC1)) return;
            C3D_TexSetFilter(&movie_tex[i], GPU_NEAREST, GPU_NEAREST);
        }
        init = true;
    }
    if (picture == movie_held) return;
    const int to = movie_now == 0;
    if (!n3ds_movie_picture(picture, movie_tex[to].data)) return; /* (late: the last one stays) */
    GSPGPU_FlushDataCache(movie_tex[to].data, movie_tex[to].size);
    movie_now = to, movie_held = picture;
}

static void tile_upload(HwBuffer *h, const FrameSet *f, const Upload *u)
{
    (void)h;
    if (!shared_staging_init) {
        if (!C3D_TexInit(&shared_staging, 1024, 512, GPU_RGBA8)) return;
        C3D_TexSetFilter(&shared_staging, GPU_NEAREST, GPU_NEAREST);
        shared_staging_init = true;
    }
    uint32_t *out = shared_staging.data;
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

/* The shown width, snapped to the console's own widths (a 319-pixel display is a 320 one): a 320x240 menu is
 * then an exact 2x drawing. */
static float shown_w(const BufferRect *b)
{
    static const int widths[] = {256, 320, 368, 384, 512, 640};
    const int w = b->mw > 0 ? b->mw : b->w;
    for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
        if (abs(w - widths[i]) <= 4) return (float)widths[i];
    return (float)w;
}

static float shown_h(const BufferRect *b) { return (float)(b->mh > 0 ? b->mh : b->h); }

/* Buffer pixels to the texture: the shown part fills its render_w x render_h corner (top rows first). */
static void projection_for(const BufferRect *b, C3D_Mtx *m, float *px_scale)
{
    const float mw = shown_w(b), mh = shown_h(b);
    const float r = b->mx + mw * tex_w / render_w, bottom = b->my + mh * tex_h / render_h;
    Mtx_Ortho(m, (float)b->mx, r, bottom, (float)b->my, -1.0f, 1.0f, true);
    *px_scale = mw / 320.0f; /* buffer pixels per screen pixel, for the eyes' offset */
}

/* A command's scissor in the texture's pixels. */
static void scissor(const BufferRect *b, const Cmd *c)
{
    const float mw = shown_w(b), mh = shown_h(b);
    const float kx = render_w / mw, ky = render_h / mh;
    int x0 = (int)((c->sc[0] - b->mx) * kx), x1 = (int)((c->sc[2] - b->mx) * kx + 0.999f);
    int y0 = (int)((c->sc[1] - b->my) * ky), y1 = (int)((c->sc[3] - b->my) * ky + 0.999f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > tex_w) x1 = tex_w;
    if (y1 > tex_h) y1 = tex_h;
    if (x1 <= x0 || y1 <= y0) { x0 = y0 = 0; x1 = y1 = 1; }
    C3D_SetScissor(GPU_SCISSOR_NORMAL, (u32)x0, (u32)(tex_h - y1), (u32)x1, (u32)(tex_h - y0));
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
    ++tex_binds;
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
        if (c->kind == KIND_UPLOAD && (!shared_staging_init || (f->rgb24 && c->buffer == f->shown)))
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
            ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
        } else if (c->kind == KIND_UPLOAD) {
            set_tex(&shared_staging);
            set_alpha(-1);
            set_blend(-1);
            ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
        } else {
            set_tex(c->tex);
            if (c->two_pass) {
                set_alpha(255);
                set_blend(-1);
                ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
                set_alpha(128);
                set_blend(c->semi);
                ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
            } else {
                set_alpha(0);
                set_blend(-1);
                ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
            }
        }
    }
    /* A 24-bit picture (a movie): its staging texture over the shown part, one quad. */
    const bool movie = f->movie && movie_now >= 0;
    if (f->movie_gap || (f->movie && !movie)) {
        C3D_RenderTargetClear(hwb[f->shown].target[eye], C3D_CLEAR_ALL, 0, 0);
    } else if (f->rgb24 && f->shown >= 0 && (movie || (shared_staging_init && f->rgb24_first))) {
        const BufferRect *b = &f->buffers[f->shown];
        /* The rest of the target black: the two buffers' leftovers beside the picture flickered. */
        C3D_RenderTargetClear(hwb[f->shown].target[eye], C3D_CLEAR_ALL, 0, 0);
        C3D_FrameDrawOn(hwb[f->shown].target[eye]);
        C3D_Mtx m;
        float scale;
        projection_for(b, &m, &scale);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_projection, &m);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, u_eye, 0, 0, 0, 0);
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
        tex_env(KIND_UPLOAD);
        set_tex(movie ? &movie_tex[movie_now] : &shared_staging);
        set_alpha(-1);
        set_blend(-1);
        ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)(movie ? f->movie_first : f->rgb24_first), 6);
    }
}

/* ---- the scene renderer (tune renderer = 1) --------------------------------
 * Races drawn from ship3out's scene stream instead of the PS1 GPU commands: real 3D with a depth buffer and
 * the console's own projection, so the picture can later be drawn at any rate, widescreen and with two cameras.
 * Spike: the first world view's track faces, untextured, in the corners' colours. */
enum { SCENE_VERTS_MAX = 44000 };
static DVLB_s *scene_dvlb;
static shaderProgram_s scene_program;
static int u_scene_projection, u_scene_eye;
static HwVertex *scene_vbo, *scene_vbos[2]; /* one is built while the GPU draws the other */
static C3D_RenderTarget *scene_target[2];
static const DecodedScene *scene_next; /* the decoded scene the next render draws, or NULL */
static float scene_frac = -1;
static int last_shown_buffer = -1;     /* (test shots: the PS1 buffer last shown) */
enum { SCENE_WRITES_MAX = 2048 }; /* (texels; a race writes 2 at a time) */
static unsigned scene_stale; /* race pictures whose textures were gone */
static unsigned scene_triangles, scene_frames, scene_repeats, scene_fail[4];
static int scene_failed[2]; /* 1: no picture memory, 2: no depth buffer */
static void *scene_depth;   /* one depth buffer for both eyes (each eye clears it before drawing) */

void n3ds_gpu_scene(const void *scene) { scene_next = scene, scene_frac = -1; }

/* Race steps (tune steps): the last two steps' live poses and camera, and where between them the next picture
 * is (0..1; -1: the scene as it is). */
static SceneRaceMotion motion_prev, motion_cur;
static bool motion_pair, scene_steps_live;
static uint32_t scene_writes, scene_writes_most; /* vram_writes when it was sent; the most written since, a second */
void n3ds_gpu_scene_at(const void *scene, float frac, uint32_t writes)
{
    scene_next = scene, scene_frac = frac, scene_writes = writes;
}
void n3ds_gpu_motion_sample(const void *scene)
{
    const DecodedScene *s = scene;
    if (!s->motion.head.type || s->motion.steps < 2) { motion_pair = false, motion_cur.head.type = 0; return; }
    motion_prev = motion_cur;
    motion_pair = motion_prev.head.type && motion_prev.steps == s->motion.steps &&
                  (motion_prev.phase + 1) % s->motion.steps == s->motion.phase;
    motion_cur = s->motion;
}

/* b's pose moved towards a's by f. A pose's rotation and airbrakes are relative to its own 25 Hz update's, so when
 * the step before belongs to the update before, it is first made relative to this one's: mixed as they were, every
 * second step had the ship turned too far while steering. */
static void lerp_pose(SceneRacePose *out, const SceneRacePose *b, const SceneRacePose *a, float f)
{
    if (!a->ship || a->ship != b->ship) return;
    float turn[9];
    if (!memcmp(a->basis, b->basis, sizeof a->basis)) memcpy(turn, a->rotation, sizeof turn);
    else {
        float off[3][3]; /* a's rotation itself, less b's basis */
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 3; ++k) {
                float n = 0;
                for (int j = 0; j < 3; ++j) n += (a->rotation[r * 3 + j] - (r == j ? 4096 : 0)) * a->basis[j * 3 + k];
                off[r][k] = n * (1.0f / 4096) + a->basis[r * 3 + k] - b->basis[r * 3 + k];
            }
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 3; ++k) {
                float n = 0;
                for (int j = 0; j < 3; ++j) n += off[r][j] * b->basis[k * 3 + j];
                turn[r * 3 + k] = (r == k ? 4096 : 0) + n * (1.0f / 4096);
            }
    }
    for (int k = 0; k < 3; ++k) out->position[k] = b->position[k] + (int32_t)lroundf((float)(a->position[k] - b->position[k]) * f);
    for (int k = 0; k < 9; ++k) out->rotation[k] = b->rotation[k] + (turn[k] - b->rotation[k]) * f;
    for (int k = 0; k < 3; ++k) out->floor_normal[k] = b->floor_normal[k] + (a->floor_normal[k] - b->floor_normal[k]) * f;
    for (int k = 0; k < 2; ++k) {
        const int past = a->brake_turn[k] + a->brake_basis[k] - b->brake_basis[k];
        out->brake_turn[k] = (int16_t)(b->brake_turn[k] + lroundf((float)(past - b->brake_turn[k]) * f));
    }
}

/* Between the last two steps at frac: live poses and cameras moved between them, and every phase-weighted blend
 * (pose_model's, the effects', the shadows') given a fine phase, a step ahead (as ship3out's own steps). */
static void motion_between(DecodedScene *s, float f)
{
    scene_steps_live = s->step_phase && s->step_phase == s->motion.phase;
    if (!s->motion.head.type || s->motion.steps < 2 || f < 0) return;
    if (motion_pair) {
        SceneRaceMotion *m = &s->motion;
        const SceneRaceMotion *a = &motion_prev, *b = &motion_cur;
        const float back = 1.0f - f; /* at f the picture is that far back from the last step */
        for (int p = 0; p < SCENE_RACE_PLAYERS; ++p) {
            SceneRacePlayer *o = &m->player[p];
            const SceneRacePlayer *pa = &a->player[p], *pb = &b->player[p];
            lerp_pose(&o->pose, &pb->pose, &pa->pose, back);
            if (pa->view && pa->view == pb->view) {
                for (int k = 0; k < 3; ++k) o->camera[k] = (int32_t)lroundf((float)pb->camera[k] + (float)(pa->camera[k] - pb->camera[k]) * back);
                for (int k = 0; k < 9; ++k) o->camera_rotation[k] = pb->camera_rotation[k] + (pa->camera_rotation[k] - pb->camera_rotation[k]) * back;
            }
        }
        for (int i = 0; i < SCENE_SHIP_COUNT; ++i) lerp_pose(&m->opponent[i], &b->opponent[i], &a->opponent[i], back);
        for (int i = 0; i < SCENE_RACE_WEAPONS; ++i)
            if (a->weapon[i].owner && a->weapon[i].owner == b->weapon[i].owner)
                for (int k = 0; k < 3; ++k)
                    m->weapon[i].position[k] = b->weapon[i].position[k] +
                        (int32_t)lroundf((float)(a->weapon[i].position[k] - b->weapon[i].position[k]) * back);
    }
    enum { FINE = 64 };
    const float phase = (float)s->motion.phase + f;
    s->motion.steps *= FINE;
    s->motion.phase = (uint32_t)lroundf(phase * FINE);
    if (s->motion.phase > s->motion.steps) s->motion.phase = s->motion.steps;
    /* Phase 0 means "at the PAL update", where pose_model takes the update's own pose, not the live one: the ship
     * jumped a step ahead of its camera whenever a late picture fell exactly on a step. */
    if (motion_pair && !s->motion.phase) s->motion.phase = 1;
}

static C3D_RenderTarget *scene_target_for(int eye);

static bool scene_init(void)
{
    scene_dvlb = DVLB_ParseFile((u32 *)scene_shbin, scene_shbin_size);
    shaderProgramInit(&scene_program);
    shaderProgramSetVsh(&scene_program, &scene_dvlb->DVLE[0]);
    u_scene_projection = shaderInstanceGetUniformLocation(scene_program.vertexShader, "projection");
    u_scene_eye = shaderInstanceGetUniformLocation(scene_program.vertexShader, "eye");
    for (int i = 0; i < 2; ++i)
        if (!(scene_vbos[i] = linearAlloc(sizeof(HwVertex) * SCENE_VERTS_MAX))) return false;
    scene_vbo = scene_vbos[0];
    /* Targets only for the scene renderer: they take 3 MB of VRAM the PS1 path's pictures need otherwise. */
    if (n3ds_tune.renderer) scene_target_for(0), scene_target_for(1);
    return true;
}

static C3D_RenderTarget *scene_target_for(int eye)
{
    if (scene_target[eye] || scene_failed[eye]) return scene_target[eye];
    /* Drawn straight onto the screen's own target (400x240, native): no picture to shrink, a quarter of the
     * pixels, and only a 190 KB depth buffer of VRAM (a 1024x512 picture per eye left the menus none). */
    if (!screen[eye]) { scene_failed[eye] = 1; return NULL; }
    if (!scene_depth) {
        const size_t bytes = 240 * (screen_wide ? 800 : 400) * 3;
        if ((scene_depth = vramAlloc(bytes))) n3ds_logf("gpu: scene depth buffer in VRAM\n");
        else if ((scene_depth = linearAlloc(bytes))) n3ds_logf("gpu: scene depth buffer in main memory (slow)\n");
        if (!scene_depth) { scene_failed[eye] = 2; return NULL; }
        if (screen_wide) C3D_FrameBufDepth(&screen_wide->frameBuf, scene_depth, GPU_RB_DEPTH24);
    }
    C3D_FrameBufDepth(&screen[eye]->frameBuf, scene_depth, GPU_RB_DEPTH24); /* (16 bits: 30 units apart at a sign's distance) */
    scene_target[eye] = screen[eye];
    n3ds_logf("gpu: scene draws on screen %d, %lu bytes of VRAM free\n", eye, (unsigned long)vramSpaceFree());
    return scene_target[eye];
}

/* The view's camera space: world plus its translation, halved, rotated (4.12), z offset by half its distance;
 * y's aspect goes into the projection. As ship3out's r_track.vert and r_world.c form it. */
static inline void scene_camera(const SceneView *v, const float rot[9], const int32_t xyz[3], float out[3])
{
    float p[3];
    for (int a = 0; a < 3; ++a) p[a] = 0.5f * (float)((int64_t)xyz[a] + v->position[a]);
    for (int a = 0; a < 3; ++a) out[a] = rot[a * 3] * p[0] + rot[a * 3 + 1] * p[1] + rot[a * 3 + 2] * p[2];
    out[2] += (float)(v->distance >> 1);
}

/* Display pixels left of the picture in widescreen: an eighth of its width each side (4:3 -> 16:10). */
static inline float scene_margin(const DecodedScene *s)
{
    return n3ds_tune.wide ? (s->field.display[2] > 0 ? s->field.display[2] : 512) / 8.0f : 0.0f;
}

/* x' = ofx + screen*x/z, y' = ofy + screen*y*aspect/z in the display's pixels, onto the 400x240 screen (the
 * display plus its widescreen margins across it, or a 4:3 middle), turned for the screen's sideways target;
 * w = z; depth from a perspective matrix's z row. */
static void scene_screen_span(const DecodedScene *s, float *w, float *xs)
{
    const float mw = s->field.display[2] > 0 ? s->field.display[2] : 512;
    *w = mw + 2 * scene_margin(s);
    *xs = n3ds_tune.wide ? 1.0f : 0.8f; /* 4:3: 320 of the 400 columns */
}

static void scene_projection_for(const DecodedScene *s, const SceneView *v, C3D_Mtx *m)
{
    const float mh = s->field.display[3] > 0 ? s->field.display[3] : 256;
    const float ofx = (float)(v->geometry[0] + v->offset[0] - s->field.display[0]) + scene_margin(s);
    const float ofy = (float)(v->geometry[1] + v->offset[1] - s->field.display[1]);
    const float screen = (float)v->screen, aspect = v->aspect * (1.0f / 256);
    float w, xs;
    scene_screen_span(s, &w, &xs);
    C3D_Mtx depth;
    Mtx_Persp(&depth, 1.0f, 1.0f, 8.0f, 65536.0f, true);
    Mtx_Zeros(m);
    /* Clip x across the screen (r[1] after the turn), clip y down it (r[0]); as Mtx_OrthoTilt turns them. */
    m->r[1].x = -2 * screen * xs / w;
    m->r[1].z = -xs * (2 * ofx / w - 1);
    m->r[0].y = -2 * screen * aspect / mh;
    m->r[0].z = 1 - 2 * ofy / mh;
    m->r[2] = depth.r[2];
    m->r[3] = depth.r[3];
}

/* A PS1 texture page and CLUT, as the scene's draws carry them, in the texture cache's terms. */
static void scene_style(uint16_t tpage, uint16_t clut, GpuHwStyle *st)
{
    memset(st, 0, sizeof *st);
    st->textured = true;
    st->page_x = (int16_t)((tpage & 15) * 64);
    st->page_y = (int16_t)(((tpage >> 4) & 1) * 256);
    st->blend = (uint8_t)((tpage >> 5) & 3);
    st->depth = (uint8_t)((tpage >> 7) & 3);
    st->clut_x = (int16_t)((clut & 63) * 16);
    st->clut_y = (int16_t)((clut >> 6) & 511);
    st->u_keep = st->v_keep = 0xFF;
}

/* Runs of the scene's vertices sharing a texture and blend, in three lists drawn in turn: the sky (behind
 * everything, no depth), opaque faces, then semi-transparent ones (depth tested, not written). */
typedef struct { C3D_Tex *tex; int16_t semi; uint8_t raw; uint32_t first, count; } SceneCmd;
/* Drawn in this order: sky, overlays behind the world, opaque, semi-transparent, overlays in front (the HUD). */
enum { SCENE_CMDS_MAX = 4096, LIST_SKY = 0, LIST_BACK, LIST_OPAQUE, LIST_SEMI, LIST_FRONT, LISTS };
static SceneCmd scene_cmds[LISTS][SCENE_CMDS_MAX];
static unsigned scene_ncmds[LISTS];
static int scene_pass = -1;       /* the list the draws being built go to (sky, back, front), or -1: by blend */
static bool scene_raw;            /* the texture's colours unmodulated (overlays) */
static uint32_t scene_n;          /* vertices written */
static bool scene_full;

/* Room for `verts` more vertices under (tex, semi); NULL when the frame's buffers are full. */
static SceneCmd *scene_begin(C3D_Tex *tex, int semi, uint32_t verts)
{
    if (scene_n + verts > SCENE_VERTS_MAX) { scene_full = true; return NULL; }
    const int list = scene_pass >= 0 ? scene_pass : semi != OPAQUE ? LIST_SEMI : LIST_OPAQUE;
    SceneCmd *c = scene_ncmds[list] ? &scene_cmds[list][scene_ncmds[list] - 1] : NULL;
    if (c && c->tex == tex && c->semi == semi && c->raw == scene_raw && c->first + c->count == scene_n) return c;
    /* (a run may not continue past another list's vertices: start a new one) */
    if (scene_ncmds[list] == SCENE_CMDS_MAX) { scene_full = true; return NULL; }
    c = &scene_cmds[list][scene_ncmds[list]++];
    *c = (SceneCmd){tex, (int16_t)semi, scene_raw, scene_n, 0};
    return c;
}

static inline void scene_put(const float p[3], float s, float t, const float rgb[3])
{
    scene_vbo[scene_n++] = (HwVertex){p[0], p[1], p[2], 1.0f, s, t, (uint8_t)rgb[0], (uint8_t)rgb[1],
                                      (uint8_t)rgb[2], 255};
}

/* A quad (corners 0 1 / 2 3, as the PS1 draws them) or a triangle (0 1 2) with its texture coordinates found. */
static void scene_quad_with(C3D_Tex *tex, const float st[4][2], int semi, int corners, const float p[4][3],
                            const float rgb[4][3])
{
    static const uint8_t order[6] = {0, 1, 2, 1, 3, 2};
    const int n = corners == 4 ? 6 : 3;
    SceneCmd *c = scene_begin(tex, semi, (uint32_t)n);
    if (!c) return;
    for (int j = 0; j < n; ++j) {
        const int k = order[j];
        scene_put(p[k], st[k][0], st[k][1], rgb[k]);
    }
    c->count += (uint32_t)n;
}

/* One texture lookup for all of a quad's corners; false when the cache has no room. */
static bool scene_lookup(const GpuHwStyle *st, int corners, const float uv[4][2], C3D_Tex **tex, float out[4][2])
{
    float umin = uv[0][0], umax = umin, vmin = uv[0][1], vmax = vmin;
    for (int i = 1; i < corners; ++i) {
        if (uv[i][0] < umin) umin = uv[i][0];
        if (uv[i][0] > umax) umax = uv[i][0];
        if (uv[i][1] < vmin) vmin = uv[i][1];
        if (uv[i][1] > vmax) vmax = uv[i][1];
    }
    /* Remembered by page, colours and texel box while the block still holds them. */
    enum { PLACE_MEMO = 4096 };
    static struct { uint64_t want, key; int32_t block; TexPlace place; } *memo;
    if (!memo && (memo = malloc(sizeof *memo * PLACE_MEMO)))
        for (int i = 0; i < PLACE_MEMO; ++i) memo[i].block = -1;
    const uint64_t want = (uint64_t)(st->page_x >> 6) | (uint64_t)(st->page_y >> 8) << 4 | (uint64_t)st->depth << 5 |
                          (uint64_t)(st->clut_x >> 4) << 7 | (uint64_t)st->clut_y << 13 | (uint64_t)(uint8_t)umin << 22 |
                          (uint64_t)(uint8_t)vmin << 30 | (uint64_t)(uint8_t)umax << 38 | (uint64_t)(uint8_t)vmax << 46;
    TexPlace place;
    __typeof__(memo) m = memo ? &memo[hash_of(want * 31 + 7)] : NULL;
    if (m && m->want == want && m->block >= 0 && blocks[m->block].valid && blocks[m->block].key == m->key) {
        blocks[m->block].used = field;
        *tex = blocks[m->block].tex;
        place = m->place;
        last = m->block; /* (callers remember the block found, as after texture_for_locked) */
    } else {
        if (!(*tex = texture_for_locked(st, (int)umin, (int)vmin, (int)umax, (int)vmax, &place))) return false;
        if (m) m->want = want, m->block = last, m->key = blocks[last].key, m->place = place;
    }
    blocks[last].scene = scene_stamp;
    for (int i = 0; i < corners; ++i) tex_coord(&place, uv[i][0], uv[i][1], &out[i][0], &out[i][1]);
    return true;
}

static inline bool scene_quad_in_front(int corners, const float p[4][3])
{
    if (scene_pass == LIST_BACK || scene_pass == LIST_FRONT) return true;
    const float near = scene_pass == LIST_SKY ? 1.0f : 8.0f;
    for (int k = 0; k < corners; ++k)
        if (p[k][2] > near) return true;
    return false;
}

/* The side of a triangle the eye (at the origin) sees: the PS1's NCLIP, without dividing by z. */
static inline bool scene_faces_eye(const float a[3], const float b[3], const float c[3])
{
    return a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0]) > 0;
}

/* cull: seen from one side only (SCENE_DRAW_CULL). A sign's back lies on its front: drawn too, they fought. */
static void scene_quad(const GpuHwStyle *st, bool textured, int semi, bool cull, int corners, const float p[4][3],
                       const float uv[4][2], const float rgb[4][3])
{
    if (!scene_quad_in_front(corners, p)) return;
    bool first = true, second = corners == 4;
    if (cull) {
        first = scene_faces_eye(p[0], p[1], p[2]);
        second = second && scene_faces_eye(p[1], p[3], p[2]);
        if (!first && !second) return;
    }
    C3D_Tex *tex = NULL;
    float stc[4][2] = {{0}};
    if (textured && !scene_lookup(st, corners, uv, &tex, stc)) return;
    if (corners == 4 && first != second) {
        static const uint8_t half[2][3] = {{0, 1, 2}, {1, 3, 2}};
        float tp[4][3], tst[4][2], tc[4][3];
        for (int k = 0; k < 3; ++k) {
            const int i = half[second][k];
            memcpy(tp[k], p[i], sizeof tp[k]), memcpy(tst[k], stc[i], sizeof tst[k]), memcpy(tc[k], rgb[i], sizeof tc[k]);
        }
        scene_quad_with(tex, tst, semi, 3, tp, tc);
        return;
    }
    scene_quad_with(tex, stc, semi, corners, p, rgb);
}

/* The picture's edges as planes in the scene's camera space (both eyes', a little wider): x against z * left and
 * z * right, y against z * top and z * bottom, each moved out by `pad`. */
static struct { float left, right, top, bottom, pad; } scene_edge;
enum { OFF_LEFT = 1, OFF_RIGHT = 2, OFF_TOP = 4, OFF_BOTTOM = 8, OFF_NEAR = 16 };

static void scene_edges(const DecodedScene *s, const SceneView *v)
{
    const float mw = s->field.display[2] > 0 ? s->field.display[2] : 512, mh = s->field.display[3] > 0 ? s->field.display[3] : 256;
    const float screen = (float)v->screen, aspect = v->aspect ? v->aspect * (1.0f / 256) : 1.0f, m = scene_margin(s);
    const float ofx = (float)(v->geometry[0] + v->offset[0] - s->field.display[0]);
    const float ofy = (float)(v->geometry[1] + v->offset[1] - s->field.display[1]);
    const float eye = fabsf(n3ds_tune.stereo_strength) * 0.5f * mw / 320.0f, more = eye + 2; /* (display pixels) */
    scene_edge.left = (-m - ofx - more) / screen, scene_edge.right = (mw + m - ofx + more) / screen;
    scene_edge.top = (-ofy - 2) / (screen * aspect), scene_edge.bottom = (mh - ofy + 2) / (screen * aspect);
    scene_edge.pad = eye * fabsf(n3ds_tune.stereo_plane) * 0.5f / screen + 1;
}

/* The edges a point is outside of: a face whose points share one is not in the picture. */
static inline unsigned scene_off(const float p[3], float near)
{
    const float z = p[2];
    return (p[0] < z * scene_edge.left - scene_edge.pad ? OFF_LEFT : 0) |
           (p[0] > z * scene_edge.right + scene_edge.pad ? OFF_RIGHT : 0) |
           (p[1] < z * scene_edge.top - scene_edge.pad ? OFF_TOP : 0) |
           (p[1] > z * scene_edge.bottom + scene_edge.pad ? OFF_BOTTOM : 0) | (z <= near ? OFF_NEAR : 0);
}

static inline void scene_vertex(const float p[3], const float st[2], const uint8_t *rgb)
{
    HwVertex *v = &scene_vbo[scene_n++];
    v->x = p[0], v->y = p[1], v->z = p[2], v->w = 1.0f, v->s = st[0], v->t = st[1];
    v->r = rgb[0], v->g = rgb[1], v->b = rgb[2], v->a = 255;
}

/* A face of the world as the records give it (colours `stride` bytes apart), its points already in camera space
 * and known to be in the picture. Its texture coordinates are remembered by page, palette and corners. */
typedef struct { uint32_t material; uint16_t uv[4]; int32_t block; uint64_t key; float st[4][2]; } FaceMemo;
static void scene_face(uint32_t tpage, uint32_t clut, unsigned flags, int corners, const uint16_t uv[4],
                       const uint8_t *color, unsigned stride, const float *const p[4])
{
    bool first = true, second = corners == 4;
    if (flags & SCENE_DRAW_CULL) {
        first = scene_faces_eye(p[0], p[1], p[2]);
        second = second && scene_faces_eye(p[1], p[3], p[2]);
        if (!first && !second) return;
    }
    static const float none[4][2];
    const float (*st)[2] = none;
    C3D_Tex *tex = NULL;
    if (flags & SCENE_DRAW_TEXTURED) {
        enum { FACES = 4096 };
        static FaceMemo *memo, spare;
        if (!memo && (memo = malloc(sizeof *memo * FACES)))
            for (int i = 0; i < FACES; ++i) memo[i].block = -1;
        const uint32_t material = (tpage & 0x1FF) | (clut & 0x7FFF) << 9 | (uint32_t)(corners == 4) << 24;
        uint32_t h = (material ^ (uint32_t)uv[0] << 16) * 0x9E3779B1u;
        h = (h ^ h >> 15 ^ uv[1] ^ (uint32_t)uv[2] << 16) * 0x85EBCA77u;
        if (corners == 4) h ^= uv[3] * 0xC2B2AE3Du;
        FaceMemo *m = memo ? &memo[(h ^ h >> 16) & (FACES - 1)] : &spare;
        if (memo && m->block >= 0 && m->material == material && m->uv[0] == uv[0] && m->uv[1] == uv[1] &&
            m->uv[2] == uv[2] && (corners == 3 || m->uv[3] == uv[3]) && blocks[m->block].valid &&
            blocks[m->block].key == m->key) {
            blocks[m->block].used = field, blocks[m->block].scene = scene_stamp;
            tex = blocks[m->block].tex;
        } else {
            GpuHwStyle style;
            scene_style((uint16_t)tpage, (uint16_t)clut, &style);
            float at[4][2];
            for (int k = 0; k < corners; ++k) at[k][0] = (float)(uv[k] & 255), at[k][1] = (float)(uv[k] >> 8);
            m->block = -1;
            if (!scene_lookup(&style, corners, at, &tex, m->st)) return;
            m->material = material, m->block = last, m->key = blocks[last].key;
            for (int k = 0; k < corners; ++k) m->uv[k] = uv[k];
        }
        st = m->st;
    }
    SceneCmd *c = scene_begin(tex, flags & SCENE_DRAW_SEMI ? (int)(tpage >> 5 & 3) : OPAQUE, 6);
    if (!c) return;
    const uint32_t from = scene_n;
    if (first) for (int k = 0; k < 3; ++k) scene_vertex(p[k], st[k], color + k * stride);
    if (second) {
        scene_vertex(p[1], st[1], color + stride);
        scene_vertex(p[3], st[3], color + 3 * stride);
        scene_vertex(p[2], st[2], color + 2 * stride);
    }
    c->count += scene_n - from;
}

/* Each track tile's texture place, remembered while its cache block still holds it. */
typedef struct { uint64_t key; int32_t block; uint64_t version; float st[4][2]; } TileMemo;
static TileMemo *tile_memo;

/* A track strip face: 4x4 tiles, each with its own texture from the face's bank. */
static void scene_strip(const DecodedScene *s, const SceneDraw *d, const float c[4][3])
{
    if (!s->track_banks || !s->bank_present[d->bank]) return;
    if (!tile_memo) {
        tile_memo = malloc(sizeof *tile_memo * SCENE_TRACK_BANKS * SCENE_TRACK_TILES);
        if (!tile_memo) return;
        for (int i = 0; i < SCENE_TRACK_BANKS * SCENE_TRACK_TILES; ++i) tile_memo[i].block = -1;
    }
    const SceneTextureTile *tiles = s->track_banks[d->bank];
    unsigned every = ~0u, any = 0;
    for (int k = 0; k < 4; ++k) {
        const unsigned off = scene_off(c[k], 8.0f);
        every &= off, any |= off;
    }
    if (every) return;
    float g[5][5][3];
    uint8_t col[5][5][3], off[5][5];
    for (int y = 0; y < 5; ++y) {
        /* The face's sides, then across: its own corners exactly, so neighbours meet. */
        float side[2][6];
        for (int k = 0; k < 2; ++k)
            for (int a = 0; a < 6; ++a) {
                const float from = a < 3 ? c[k][a] : d->color[k][a - 3], to = a < 3 ? c[k + 2][a] : d->color[k + 2][a - 3];
                side[k][a] = y == 4 ? to : from + (to - from) * (y * 0.25f);
            }
        for (int x = 0; x < 5; ++x) {
            for (int a = 0; a < 3; ++a) {
                g[y][x][a] = x == 4 ? side[1][a] : side[0][a] + (side[1][a] - side[0][a]) * (x * 0.25f);
                col[y][x][a] = (uint8_t)(x == 4 ? side[1][a + 3] : side[0][a + 3] + (side[1][a + 3] - side[0][a + 3]) * (x * 0.25f));
            }
            off[y][x] = any ? (uint8_t)scene_off(g[y][x], 8.0f) : 0;
        }
    }
    for (int ty = 0; ty < 4; ++ty)
        for (int tx = 0; tx < 4; ++tx) {
            if (off[ty][tx] & off[ty][tx + 1] & off[ty + 1][tx] & off[ty + 1][tx + 1]) continue;
            const int index = ty * 4 + tx;
            TileMemo *m = &tile_memo[d->bank * SCENE_TRACK_TILES + index];
            if (m->version != s->track_bank_version + 1 || m->block < 0 || !blocks[m->block].valid ||
                blocks[m->block].key != m->key) {
                const SceneTextureTile *t = &tiles[index];
                GpuHwStyle st;
                scene_style(t->tpage, t->clut, &st);
                float uv[4][2];
                for (int k = 0; k < 4; ++k) uv[k][0] = (float)(t->uv[k] & 255), uv[k][1] = (float)(t->uv[k] >> 8);
                C3D_Tex *tex;
                m->block = -1;
                if (!scene_lookup(&st, 4, uv, &tex, m->st)) continue;
                m->block = last;
                m->key = blocks[last].key;
                m->version = s->track_bank_version + 1;
            }
            blocks[m->block].used = field, blocks[m->block].scene = scene_stamp;
            SceneCmd *run = scene_begin(blocks[m->block].tex, OPAQUE, 6);
            if (!run) return;
            scene_vertex(g[ty][tx], m->st[0], col[ty][tx]);
            scene_vertex(g[ty][tx + 1], m->st[1], col[ty][tx + 1]);
            scene_vertex(g[ty + 1][tx], m->st[2], col[ty + 1][tx]);
            scene_vertex(g[ty][tx + 1], m->st[1], col[ty][tx + 1]);
            scene_vertex(g[ty + 1][tx + 1], m->st[3], col[ty + 1][tx + 1]);
            scene_vertex(g[ty + 1][tx], m->st[2], col[ty + 1][tx]);
            run->count += 6;
        }
}

/* A circuit triangle, or a sky quad: the draw's own texture and colours. */
static void scene_polygon(const SceneDraw *d, const float c[4][3])
{
    const int corners = d->corners == 4 ? 4 : 3;
    unsigned off = ~0u;
    for (int k = 0; k < corners; ++k) off &= scene_off(c[k], scene_pass == LIST_SKY ? 1.0f : 8.0f);
    if (off) return;
    const float *const p[4] = {c[0], c[1], c[2], c[3]};
    scene_face(d->tpage, d->clut, d->flags, corners, d->uv, d->color[0], sizeof d->color[0], p);
}

/* The view's model instances (walls, scenery, ships), posed as ship3out's pose_model does without
 * interpolation: world models are halved and moved by the camera, the others rotated too; resolved ones are
 * already in camera space with the aspect applied. */
static unsigned scene_instances, scene_skipped;
static float sky_zlo, sky_zhi;
static void scene_models(const DecodedScene *s, const DecodedView *dv, const SceneView *v, const float rot[9],
                         const ResolvedView *live_view)
{
    static float cam[SCENE_MODEL_VERTICES][3];
    static uint8_t off[SCENE_MODEL_VERTICES];
    const float inv_aspect = v->aspect ? 256.0f / (float)v->aspect : 1.0f;
    const double blend = scene_camera_blend(s, 1.0);
    for (size_t at = dv->remastered.instances_first; at < dv->remastered.instances_end && !scene_full;) {
        const SceneInstance *in = (const void *)(s->remastered.instances + at);
        at += in->head.bytes;
        if (in->mesh >= s->model_count) continue;
        const DecodedModel *model = &s->models[in->mesh];
        const bool resolved = in->mode == SCENE_MODEL_RESOLVED;
        /* A ship's parts (four a ship) and its two status shells follow its live pose at a race step. */
        const uint32_t part = in->owner - SCENE_OWNER_SHIP, shell = in->owner - SCENE_OWNER_SHIP_EFFECT;
        const uint32_t ship = shell < SCENE_SHIP_COUNT * 2 ? shell / 2 : part / 4;
        const SceneRacePose *live = ship < SCENE_SHIP_COUNT ? scene_live_pose(&s->motion, ship) : NULL;
        ModelPose pose;
        pose_model(&pose, s, v, in, live, live_view, blend, ship < SCENE_SHIP_COUNT);
        const int16_t(*pt)[3] = s->points + pose.first;
        const int16_t(*old)[3] = pose.previous != UINT32_MAX && pose.blend < 1 ? s->points + pose.previous : NULL;
        /* The pose and the camera as one matrix. */
        float cm[3][4];
        for (int a = 0; a < 3; ++a)
            for (int k = 0; k < 4; ++k) {
                if (resolved) cm[a][k] = pose.row[a][k] * (a == 1 ? inv_aspect : 1.0f);
                else cm[a][k] = rot[a * 3] * pose.row[0][k] + rot[a * 3 + 1] * pose.row[1][k] + rot[a * 3 + 2] * pose.row[2][k];
            }
        if (!resolved) cm[2][3] += (float)(v->distance >> 1);
        if (n3ds_tune.motion_trace && live && ship < SCENE_SHIP_COUNT && s->motion.player[0].pose.ship == ship + 1 &&
            part == ship * 4)
            n3ds_logf("motion f %.3f phase %lu/%lu ship %.1f %.1f %.1f camera %ld %ld %ld turn %.3f %.3f\n", scene_frac,
                      (unsigned long)s->motion.phase, (unsigned long)s->motion.steps, cm[0][3], cm[1][3], cm[2][3],
                      (long)v->position[0], (long)v->position[1], (long)v->position[2],
                      atan2f(cm[0][2], cm[2][2]) * 57.29578f, atan2f(cm[1][0], cm[1][1]) * 57.29578f); /* yaw, roll on screen */
        unsigned every = ~0u;
        for (unsigned i = 0; i < model->count; ++i) {
            float x = pt[i][0], y = pt[i][1], z = pt[i][2];
            if (old) x = old[i][0] + (x - old[i][0]) * pose.blend, y = old[i][1] + (y - old[i][1]) * pose.blend,
                     z = old[i][2] + (z - old[i][2]) * pose.blend;
            cam[i][0] = cm[0][3] + cm[0][0] * x + cm[0][1] * y + cm[0][2] * z;
            cam[i][1] = cm[1][3] + cm[1][0] * x + cm[1][1] * y + cm[1][2] * z;
            cam[i][2] = cm[2][3] + cm[2][0] * x + cm[2][1] * y + cm[2][2] * z;
            every &= off[i] = (uint8_t)scene_off(cam[i], 8.0f);
        }
        if (every) { ++scene_skipped; continue; }
        ++scene_instances;
        const SceneModelFace *face = (const void *)(in + 1);
        const size_t faces = (in->head.bytes - sizeof *in) / sizeof *face;
        for (size_t f = 0; f < faces; ++f, ++face) {
            const uint8_t *at = face->indices;
            const int corners = face->corners == 4 ? 4 : 3;
            if (off[at[0]] & off[at[1]] & off[at[2]] & (corners == 4 ? off[at[3]] : 0xFF)) continue;
            if (r_screen_material(face)) continue;
            const float *const p[4] = {cam[at[0]], cam[at[1]], cam[at[2]], corners == 4 ? cam[at[3]] : cam[at[2]]};
            scene_face(face->tpage, face->clut, face->flags, corners, face->uv, face->color[0], sizeof face->color[0], p);
        }
    }
}

/* ---- Effects: engine glows, exhaust, sparks, weapons; as ship3out's emit_effects (r_world.c) places them, at
 * the PAL pose (no interpolation, wall stand-off, flare occlusion or soft volumes yet). Their camera space has
 * the aspect in y already: y is divided by it for the scene's projection. */
typedef struct { float rotation[3][3], translation[3], origin[2], magnify; } SceneFxProjection;

static SceneFxProjection scene_fx_projection(const SceneEffectCamera *camera, const SceneView *v, float pixel)
{
    SceneFxProjection p;
    for (int a = 0; a < 3; ++a) {
        p.translation[a] = (float)camera->translation[a];
        for (int k = 0; k < 3; ++k) p.rotation[a][k] = camera->rotation[3 * a + k] * (1.0f / 4096);
    }
    for (int a = 0; a < 2; ++a) p.origin[a] = (camera->geometry[a] * (1.0f / 65536) - v->geometry[a]) * pixel;
    p.magnify = camera->screen * pixel;
    return p;
}


static void scene_fx_billboard(float xy[4][2], const SceneEffect *e, float roll_delta, float aspect_delta)
{
    const float turn = (e->billboard.turn - e->billboard.captured_roll) * (3.14159265f / 2048) - roll_delta;
    const float w = (float)(e->billboard.width >> 2), h = (float)(e->billboard.height >> 2);
    const float sine = sinf(turn), cosine = cosf(turn);
    const float aspect = (e->billboard.captured_aspect + aspect_delta) * (1.0f / 256);
    const float a = cosine * w, b = sine * w * aspect, c = cosine * h * aspect, d = sine * h;
    xy[0][0] = -a - d, xy[0][1] = c - b;
    xy[1][0] = a - d, xy[1][1] = b + c;
    xy[2][0] = d - a, xy[2][1] = -b - c;
    xy[3][0] = a + d, xy[3][1] = b - c;
}

static void scene_fx_corner(float out[3], const SceneFxProjection *view, const SceneEffect *e, const float p[3],
                            int k, const float *offset, const int32_t (*pixels)[2], float pixel, float depth_scale)
{
    float z = p[2] * depth_scale;
    if ((e->space & SCENE_EFFECT_DECAL) && z > 1.0f) z -= fminf(8.0f, (z - 1.0f) * 0.02f);
    for (int a = 0; a < 2; ++a) {
        float n = p[a] * view->magnify + p[2] * view->origin[a];
        if (offset) n += offset[a] * view->magnify;
        else if (pixels) n += pixels[k][a] * (p[2] * pixel);
        else if (e->kind == SCENE_EFFECT_FAN) n += e->sprite.offset[k][a] * view->magnify;
        out[a] = z == p[2] * depth_scale ? n * depth_scale : n * (z / p[2]);
    }
    out[2] = z;
}

static unsigned scene_effect_count;

/* ship3out's stand_off: moves an effect of this size out along the plane's normal until at most a third of it
 * is past the surface (planes in the effects' camera space, from scene_wall_plane). */
static void fx_stand_off(float shift[3], const float centre[3], const RWallPlane *plane, float size, float standoff)
{
    const float *n = plane->normal;
    const float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(length > 0)) return;
    float inside = -plane->distance;
    for (int a = 0; a < 3; a++) inside += n[a] * (centre[a] + shift[a]);
    inside /= length;
    if (inside >= standoff || inside <= -size) return;
    for (int a = 0; a < 3; a++) shift[a] += n[a] / length * (standoff - inside);
}

/* The surfaces this frame's effects touch (SCENE_CONTACT), as camera-space planes the camera is inside of. */
static RWallPlane fx_contact[R_KEYED_CONTACTS];
static uint32_t fx_contact_key[R_KEYED_CONTACTS];
static unsigned fx_contacts;

static void fx_contacts_for(const DecodedView *dv, const SceneView *v, const float raw[9])
{
    fx_contacts = 0;
    for (unsigned i = 0; i < dv->remastered.contact_count && i < R_KEYED_CONTACTS; ++i) {
        const RWallPlane plane = scene_wall_plane(&dv->remastered.contacts[i].plane, v, raw);
        if (!(plane.distance < 0)) continue;
        fx_contact[fx_contacts] = plane;
        fx_contact_key[fx_contacts++] = dv->remastered.contacts[i].key;
    }
}

/* Each ship's road glow (the engine's light on the floor under it) and glints, as ship3out's road_lighting and
 * road_glint: the glow is a diamond fading linearly from its centre, added to the floor faces it lists. */
typedef struct { float w[3], ab[2]; } GlowCorner;

static int glow_clip(GlowCorner *out, const GlowCorner *in, int n, float ca, float cb, float c0)
{
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const GlowCorner *a = &in[i], *b = &in[(i + 1) % n];
        const float da = ca * a->ab[0] + cb * a->ab[1] + c0, db = ca * b->ab[0] + cb * b->ab[1] + c0;
        if (da >= 0) out[m++] = *a;
        if ((da >= 0) != (db >= 0)) {
            const float t = da / (da - db);
            GlowCorner c;
            for (int q = 0; q < 3; ++q) c.w[q] = a->w[q] + t * (b->w[q] - a->w[q]);
            for (int q = 0; q < 2; ++q) c.ab[q] = a->ab[q] + t * (b->ab[q] - a->ab[q]);
            out[m++] = c;
        }
    }
    return m;
}

/* A floor point in world units from the camera, to the scene's camera space, a little towards the eye so a
 * decal drawn over its face doesn't fight it. */
static void scene_floor_point(const float w[3], const float rot[9], const SceneView *v, float p[3])
{
    float h[3];
    for (int a = 0; a < 3; ++a) h[a] = 0.5f * w[a];
    for (int a = 0; a < 3; ++a) p[a] = rot[a * 3] * h[0] + rot[a * 3 + 1] * h[1] + rot[a * 3 + 2] * h[2];
    p[2] += (float)(v->distance >> 1);
    const float z = p[2];
    if (z > 1.0f) {
        const float pull = (z - fminf(8.0f, (z - 1.0f) * 0.02f)) / z;
        for (int a = 0; a < 3; ++a) p[a] *= pull;
    }
}

static unsigned scene_glow_faces, scene_glow_seen, scene_glow_sampled, scene_glow_receivers;

static void scene_road_glows(const DecodedScene *s, const DecodedView *dv, const SceneView *v, const float rot[9])
{
    if (dv->view.view >= SCENE_VIEWS_MAX) return;
    const RRoadSample *sample = &s->remastered.road_samples[s->remastered.road_sample][dv->view.view];
    if (!sample->glows) return;
    for (unsigned ship = 0; ship < SCENE_SHIP_COUNT && !scene_full; ++ship) {
        if (!(sample->glows & (1u << ship))) continue;
        ++scene_glow_sampled;
        const SceneRoadGlow *g = &sample->glow[ship];
        float u[3], w[3], uu = 0, uw = 0, ww = 0, center[3], across[3], along[3];
        for (int a = 0; a < 3; ++a) {
            center[a] = (float)((int64_t)g->center[a] + v->position[a]);
            u[a] = g->across[a] * (1.0f / 4096), w[a] = g->along[a] * (1.0f / 4096);
            uu += u[a] * u[a], uw += u[a] * w[a], ww += w[a] * w[a];
        }
        const float det = uu * ww - uw * uw;
        if (det < 0.01f) continue;
        const float scale = 1.0f / (1280 * det);
        for (int a = 0; a < 3; ++a) {
            across[a] = (ww * u[a] - uw * w[a]) * scale;
            along[a] = (uu * w[a] - uw * u[a]) * scale;
        }
        const float rgb[3] = {g->rgb[0], g->rgb[1], g->rgb[2]};
        for (size_t i = dv->first; i < dv->sky_first && i < s->draw_count && !scene_full; ++i) {
            const SceneDraw *d = &s->draws[i];
            if (d->mesh >= SCENE_MESH_BATCH || !(d->flags & SCENE_DRAW_FLOOR) || (d->flags & SCENE_DRAW_SEMI)) continue;
            const unsigned face = d->mesh / 2;
            bool receives = false;
            for (int k = 0; k < 4; ++k)
                if (face - g->first[k] < g->count[k]) receives = true;
            if (!receives) continue;
            ++scene_glow_receivers;
            static const int ring[4] = {0, 1, 3, 2};
            GlowCorner quad[4];
            float lo[2] = {INFINITY, INFINITY}, hi[2] = {-INFINITY, -INFINITY};
            for (int k = 0; k < 4; ++k) {
                const int32_t *xyz = s->meshes[d->mesh].xyz[ring[k]];
                GlowCorner *c = &quad[k];
                float dl[3];
                for (int a = 0; a < 3; ++a) c->w[a] = (float)((int64_t)xyz[a] + v->position[a]), dl[a] = c->w[a] - center[a];
                c->ab[0] = dl[0] * across[0] + dl[1] * across[1] + dl[2] * across[2];
                c->ab[1] = dl[0] * along[0] + dl[1] * along[1] + dl[2] * along[2];
                for (int q = 0; q < 2; ++q) lo[q] = fminf(lo[q], c->ab[q]), hi[q] = fmaxf(hi[q], c->ab[q]);
            }
            if (lo[0] >= 1 || hi[0] <= -1 || lo[1] >= 1 || hi[1] <= -1) continue;
            bool drew = false;
            /* Each quadrant of the diamond is one linear ramp: clip the face to it and shade its corners. */
            for (int quadrant = 0; quadrant < 4 && !scene_full; ++quadrant) {
                const float sa = quadrant & 1 ? -1.0f : 1.0f, sb = quadrant & 2 ? -1.0f : 1.0f;
                if (sa > 0 ? hi[0] <= 0 : lo[0] >= 0) continue;
                if (sb > 0 ? hi[1] <= 0 : lo[1] >= 0) continue;
                GlowCorner poly[2][12];
                memcpy(poly[0], quad, sizeof quad);
                int n = 4, from = 0;
                n = glow_clip(poly[1], poly[0], n, sa, 0, 0), from = 1;
                if (n >= 3) n = glow_clip(poly[0], poly[1], n, 0, sb, 0), from = 0;
                if (n >= 3) n = glow_clip(poly[1], poly[0], n, -sa, -sb, 1), from = 1;
                if (n < 3 || n > 12) continue;
                SceneCmd *cmd = scene_begin(NULL, 1, (uint32_t)(n - 2) * 3);
                if (!cmd) return;
                float p[12][3], col[12][3];
                for (int k = 0; k < n; ++k) {
                    const GlowCorner *c = &poly[from][k];
                    scene_floor_point(c->w, rot, v, p[k]);
                    const float f = fmaxf(0.0f, 1.0f - sa * c->ab[0] - sb * c->ab[1]);
                    for (int a = 0; a < 3; ++a) col[k][a] = rgb[a] * f;
                }
                for (int k = 1; k + 1 < n; ++k) {
                    scene_put(p[0], 0, 0, col[0]);
                    scene_put(p[k], 0, 0, col[k]);
                    scene_put(p[k + 1], 0, 0, col[k + 1]);
                }
                cmd->count += (uint32_t)(n - 2) * 3;
                drew = true;
            }
            scene_glow_faces += drew;
        }
    }
}

/* One run of effect records (the PAL scene's, or a race step's own block), as ship3out's emit_effects: at a race
 * step, things the PAL camera recorded are carried into the live camera, exhaust stays on its ship's live pose,
 * and keyed effects move between their last two records by the step's phase. */
static void scene_effects_run(const DecodedScene *s, const DecodedView *dv, const SceneView *v, const float rot[9],
                              const float raw[9], const ResolvedView *live_view, const DecodedEffect *effects,
                              size_t first, size_t end, const SceneEffectCamera *cameras, size_t camera_count,
                              bool block, const SceneEffect **glint, float *core_radius)
{
    const unsigned vi = dv->view.view < SCENE_VIEWS_MAX ? dv->view.view : 0;
    const RStepContacts *floors = &s->remastered.private_floors[block][vi];
    size_t floor_at = 0;
    const SceneWallPlane *last_wall = NULL;
    RWallPlane wall = {0};
    const float pixel = 1.0f / v->screen, inv_aspect = v->aspect ? 256.0f / (float)v->aspect : 1.0f;
    const SceneView *now = &s->views[vi].view, *past = &s->previous_views[vi].view;
    /* Positive camera roll turns billboards the other way; read it from the basis that places them. */
    const float rs = raw[1], rc = raw[4], rs0 = now->rotation[1], rc0 = now->rotation[4];
    const float roll_delta = rs == rs0 && rc == rc0 ? 0 : atan2f(rs * rc0 - rc * rs0, rc * rc0 + rs * rs0);
    const bool stepped = s->motion.steps > 1;
    const float phase = stepped ? (float)s->motion.phase / s->motion.steps : 0;
    const float t = (float)scene_camera_blend(s, 1.0);
    float now_offset[3], past_offset[3];
    for (int a = 0; a < 3; ++a) {
        now_offset[a] = (float)((int64_t)v->position[a] - now->position[a]);
        past_offset[a] = (float)((int64_t)v->position[a] - past->position[a]);
    }
    const bool steps_live = scene_steps_live;
    uint32_t current = UINT32_MAX, scene_camera_at = UINT32_MAX;
    SceneFxProjection cam = {0}, world = {0}, socket = {0};
    for (size_t i = first; i < end && !scene_full; ++i) {
        const DecodedEffect *rec = &effects[i];
        const SceneEffect *e = &rec->draw;
        const bool fresh = block || (e->space & SCENE_EFFECT_STEPPED);
        if (fresh && !block && steps_live) continue;
        if (e->kind == SCENE_EFFECT_ROAD_GLOW) { ++scene_glow_seen; continue; }
        if (e->kind == SCENE_EFFECT_ROAD_GLINT) {
            const unsigned id = e->motion_key & 0x0fffffffu;
            if (id < SCENE_SHIP_COUNT * SCENE_ROAD_GLINTS) glint[id] = e;
            continue;
        }
        if (e->corners < 2 || e->corners > 4) continue;
        if (current != rec->camera) {
            if (rec->camera >= camera_count) continue;
            current = rec->camera;
            scene_camera_at = UINT32_MAX;
            cam = scene_fx_projection(&cameras[current], v, pixel);
        }
        const uint32_t group = e->motion_key & (15u << 28);
        const unsigned layer = (e->motion_key >> 20) & 255u, ship = layer / SCENE_EXHAUST_LAYERS;
        const unsigned sub = layer % SCENE_EXHAUST_LAYERS;
        const bool billboard = e->kind == SCENE_EFFECT_BILLBOARD, sprite = e->kind >= SCENE_EFFECT_PIXELS;
        const float input_scale = e->space & SCENE_EFFECT_HALF ? 0.5f : 1.0f;
        const float depth_scale = e->space & SCENE_EFFECT_HALF ? 1.0f : 0.5f;
        const bool plasma = group == SCENE_EFFECT_KEY_PLASMA;
        const bool moving_weapon = group == SCENE_EFFECT_KEY_WEAPON || plasma;
        const float weight = fresh ? 1 : stepped && moving_weapon ? 1 + phase : stepped && e->motion_key ? phase : t;
        const DecodedEffect *old = weight != 1 && e->motion_key ? scene_previous_effect(s, vi, e->motion_key) : NULL;
        if (old && (old->draw.kind != e->kind || old->draw.corners != e->corners || old->draw.space != e->space))
            old = NULL;
        /* The walls and floors it may stand off (below). */
        const bool supplemental = group == SCENE_EFFECT_KEY_PARTICLE && (e->motion_key & SCENE_EFFECT_PRIVATE);
        if (supplemental)
            while (floor_at < floors->count && floors->planes[floor_at].key < e->motion_key) ++floor_at;
        const bool has_floor = supplemental && floor_at < floors->count && floors->planes[floor_at].key == e->motion_key;
        const uint32_t key = plasma ? (e->motion_key & ~63u) | SCENE_PLASMA_WALLS :
            e->motion_key && !supplemental && group != SCENE_EFFECT_KEY_EXHAUST ? e->motion_key : 0;
        bool keyed = false;
        for (unsigned q = 0; key && q < fx_contacts && !keyed; ++q) keyed = fx_contact_key[q] == key;
        const bool engine = group == SCENE_EFFECT_KEY_EXHAUST && ship < SCENE_SHIP_COUNT;
        /* A fresh record was drawn at its own step's pose already. */
        const SceneRacePose *exhaust = group == SCENE_EFFECT_KEY_EXHAUST && !fresh ? scene_live_pose(&s->motion, ship) : NULL;
        const bool wing_strip = engine && (sub == SCENE_EXHAUST_TIP0 || sub == SCENE_EXHAUST_TIP1);
        const bool socketed = e->space & SCENE_EFFECT_SOCKET;
        const bool wall_effect = e->space & SCENE_EFFECT_WALL;
        const bool moving_camera = socketed || fresh || live_view || exhaust || wall_effect || keyed || billboard ||
                                   (weight != 1 && e->motion_key);
        if (socketed) {
            if (!socket.magnify) {
                /* Hull depth is in half units: the lens bias back in full units. */
                socket.translation[2] = stepped ? 2.0f * (float)(v->distance >> 1) : (float)v->distance;
                socket.magnify = 1;
                for (int a = 0; a < 3; ++a) {
                    const float scale = a == 1 ? v->aspect * (1.0f / (256 * 4096)) : 1.0f / 4096;
                    for (int k = 0; k < 3; ++k) socket.rotation[a][k] = raw[a * 3 + k] * scale;
                }
            }
        } else if (moving_camera && scene_camera_at != current) {
            scene_camera_at = current;
            world = cam;
            for (int a = 0; a < 3; ++a) {
                const float scale = a == 1 ? v->aspect * (1.0f / (256 * 4096)) : 1.0f / 4096;
                const float old_scale = a == 1 ? now->aspect * (1.0f / (256 * 4096)) : 1.0f / 4096;
                for (int k = 0; k < 3; ++k)
                    world.rotation[a][k] = live_view ? world.rotation[a][k] + raw[a * 3 + k] * scale -
                                                           now->rotation[a * 3 + k] * old_scale
                                                     : raw[a * 3 + k] * scale;
            }
            world.translation[2] += (float)((v->distance >> 1) - (now->distance >> 1));
            world.magnify += (float)(v->screen - now->screen) * pixel;
        }
        const SceneFxProjection *proj = socketed ? &socket : moving_camera ? &world : &cam;
        float shape[4][2];
        int32_t sized[4][2];
        const int32_t (*pixels)[2] = e->kind == SCENE_EFFECT_PIXELS ? e->sprite.offset : NULL;
        /* Only the hot fan pulses with PAL page parity: its rim moves between the two records. */
        const bool pulse = stepped && old && engine && sub == SCENE_EXHAUST_HOT && e->kind == SCENE_EFFECT_FAN;
        if (pulse)
            for (int k = 0; k < e->corners; ++k)
                for (int a = 0; a < 2; ++a) {
                    const float before = old->draw.sprite.offset[k][a];
                    shape[k][a] = before + (e->sprite.offset[k][a] - before) * weight;
                }
        if (billboard) scene_fx_billboard(shape, e, roll_delta, (float)(v->aspect - now->aspect));
        float p[3] = {0}, c[4][3], front_z = INFINITY, radius_sq = 0;
        const bool volume = e->space & SCENE_EFFECT_VOLUME;
        bool behind = false;
        for (int k = 0; k < e->corners; ++k) {
            if (!sprite || !k) {
                const int32_t *pt = billboard ? e->billboard.anchor : sprite ? e->sprite.anchor : e->xyz[k];
                /* Only an exhaust ribbon's very first ring turns with the hull; the wake stays in the world. */
                const bool wing_head = !wing_strip || ((e->motion_key & 0xfffffu) < 4 && k < 2);
                const bool attached = exhaust && (!stepped || wing_head);
                const int32_t *before = !old || attached ? NULL :
                    billboard ? old->draw.billboard.anchor : sprite ? old->draw.sprite.anchor : old->draw.xyz[k];
                if (moving_camera) {
                    float rel[3], shift[3];
                    for (int a = 0; a < 3; ++a) shift[a] = now_offset[a];
                    if (attached && (s->motion.phase || exhaust->pitch_fraction)) {
                        /* A PAL vertex rigidly carried to its ship's step pose. */
                        for (int a = 0; a < 3; ++a) {
                            double d = (double)exhaust->position[a] + v->position[a] - pt[a];
                            for (int j = 0; j < 3; ++j)
                                d += exhaust->rotation[a * 3 + j] * (1.0 / 4096) *
                                     ((double)pt[j] - now->position[j] - exhaust->origin[j]);
                            shift[a] = (float)d;
                        }
                    }
                    for (int a = 0; a < 3; ++a) {
                        rel[a] = pt[a] + shift[a];
                        if (before) {
                            const float from = before[a] + past_offset[a];
                            rel[a] = from + (rel[a] - from) * weight;
                        }
                    }
                    for (int a = 0; a < 3; ++a) {
                        const float *m = proj->rotation[a];
                        p[a] = (m[0] * rel[0] + m[1] * rel[1] + m[2] * rel[2]) * input_scale + proj->translation[a];
                    }
                } else {
                    for (int a = 0; a < 3; ++a) {
                        const float *m = proj->rotation[a];
                        p[a] = (m[0] * pt[0] + m[1] * pt[1] + m[2] * pt[2]) * input_scale + proj->translation[a];
                    }
                }
                if (e->kind == SCENE_EFFECT_SIZED) {
                    if (p[2] * depth_scale < 1.0f) { behind = true; break; }
                    const int32_t z = p[2] >= (float)INT32_MAX ? INT32_MAX : (int32_t)p[2];
                    scene_sprite_offsets(sized, &e->sprite.scale, z, v->screen, -1);
                    pixels = (const int32_t (*)[2])sized;
                }
            }
            scene_fx_corner(c[k], proj, e, p, k, billboard || pulse ? shape[k] : NULL, pixels, pixel, depth_scale);
            const float z = c[k][2];
            if (volume && z > 1.0f && (billboard || pixels)) {
                const float x = billboard ? shape[k][0] * proj->magnify * depth_scale : pixels[k][0] * z * pixel;
                const float y = billboard ? shape[k][1] * proj->magnify * depth_scale : pixels[k][1] * z * pixel;
                front_z = z;
                radius_sq = fmaxf(radius_sq, x * x + y * y);
            }
        }
        if (behind || (sprite && c[0][2] < 1.0f)) continue;
        if ((e->space & SCENE_EFFECT_FLARE) && e->kind == SCENE_EFFECT_FAN && group == SCENE_EFFECT_KEY_EXHAUST &&
            layer % SCENE_EXHAUST_LAYERS == SCENE_EXHAUST_FLARE && ship < SCENE_SHIP_COUNT && p[2] > 0) {
            /* The flare's full-brightness base is the engine core's width: it sizes the road glints. */
            const float width = fabsf((float)e->sprite.offset[1][0] - e->sprite.offset[0][0]);
            core_radius[ship] = 0.5f * width * proj->magnify / p[2];
        }
        /* A particle past its native size floor keeps shrinking with distance. */
        if (front_z != INFINITY && radius_sq > 0 && (e->space & SCENE_EFFECT_PARTICLE) && e->shrink_depth > 0) {
            const float far = front_z / (depth_scale * (float)e->shrink_depth);
            if (far > 1) {
                float centre[2] = {0, 0};
                for (int k = 0; k < e->corners; ++k)
                    for (int a = 0; a < 2; ++a) centre[a] += c[k][a] / e->corners;
                for (int k = 0; k < e->corners; ++k)
                    for (int a = 0; a < 2; ++a) c[k][a] = centre[a] + (c[k][a] - centre[a]) / far;
            }
        }
        /* Stand-off: an effect touching walls or floors moves out along their normals until at most a third of
         * it is past them, by at most 150 units (ship3out's Unreal-style offset). */
        if (wall_effect && (!last_wall || memcmp(last_wall, &e->wall, sizeof *last_wall))) {
            last_wall = &e->wall;
            wall = scene_wall_plane(last_wall, v, raw);
        }
        const bool walled = wall_effect && wall.distance < 0;
        if (walled || keyed || has_floor) {
            float centre[3] = {0, 0, 0}, shift[3] = {0, 0, 0}, size_sq = 0;
            for (int k = 0; k < e->corners; ++k)
                for (int a = 0; a < 3; ++a) centre[a] += c[k][a] / e->corners;
            for (int k = 0; k < e->corners; ++k) {
                float d_sq = 0;
                for (int a = 0; a < 3; ++a) d_sq += (c[k][a] - centre[a]) * (c[k][a] - centre[a]);
                size_sq = fmaxf(size_sq, d_sq);
            }
            const float size = sqrtf(size_sq);
            if (walled) fx_stand_off(shift, centre, &wall, size, size / 3);
            for (unsigned t = 0; keyed && t < fx_contacts; ++t)
                if (fx_contact_key[t] == key) fx_stand_off(shift, centre, &fx_contact[t], size, size / 3);
            if (has_floor) {
                do {
                    const RWallPlane plane = scene_wall_plane(&floors->planes[floor_at++].plane, v, raw);
                    if (plane.distance < 0) fx_stand_off(shift, centre, &plane, size, size / 3);
                } while (floor_at < floors->count && floors->planes[floor_at].key == e->motion_key);
            }
            const float moved = sqrtf(shift[0] * shift[0] + shift[1] * shift[1] + shift[2] * shift[2]);
            const float keep = moved > 150.0f ? 150.0f / moved : 1;
            for (int k = 0; k < e->corners; ++k)
                for (int a = 0; a < 3; ++a) c[k][a] += shift[a] * keep;
        }
        if (plasma) {
            /* A flying core clears the whole road plane under it. */
            const uint32_t fkey = (e->motion_key & ~63u) | SCENE_PLASMA_FLOOR;
            for (unsigned t = 0; t < fx_contacts; ++t) {
                if (fx_contact_key[t] != fkey) continue;
                const float *n = fx_contact[t].normal;
                const float length_sq = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
                if (!(length_sq > 0)) continue;
                const float x = n[0] / proj->magnify, y = n[1] / proj->magnify;
                const float z = n[2] - x * proj->origin[0] - y * proj->origin[1];
                float lowest = INFINITY;
                for (int k = 0; k < e->corners; ++k)
                    lowest = fminf(lowest, x * c[k][0] + y * c[k][1] + z * c[k][2] - fx_contact[t].distance);
                if (lowest >= 0) continue;
                const float lift = -lowest / length_sq, dz = n[2] * lift;
                const float dx = n[0] * lift * proj->magnify + proj->origin[0] * dz;
                const float dy = n[1] * lift * proj->magnify + proj->origin[1] * dz;
                for (int k = 0; k < e->corners; ++k) c[k][0] += dx, c[k][1] += dy, c[k][2] += dz;
            }
            if (c[0][2] < 1.0f) continue;
        }
        for (int k = 0; k < e->corners; ++k) c[k][1] *= inv_aspect;
        /* Flares: ship3out depth tests only their light's centre, which may be 64 GTE units behind its own
         * engine; here the whole flare comes that much towards the eye, so its hull doesn't hide it. */
        if (e->space & SCENE_EFFECT_FLARE)
            for (int k = 0; k < e->corners; ++k) {
                const float z = c[k][2];
                if (z <= 1.0f) continue;
                const float pull = fmaxf(z - 64.0f * depth_scale, 1.0f) / z;
                for (int a = 0; a < 3; ++a) c[k][a] *= pull;
            }
        float rgb[4][3], uv[4][2];
        for (int k = 0; k < e->corners; ++k) {
            for (int a = 0; a < 3; ++a)
                rgb[k][a] = old ? old->draw.color[k][a] + (e->color[k][a] - old->draw.color[k][a]) * fminf(weight, 1.0f)
                                : e->color[k][a];
            uv[k][0] = (float)(e->uv[k] & 255), uv[k][1] = (float)(e->uv[k] >> 8);
        }
        GpuHwStyle st;
        scene_style(e->tpage, e->clut, &st);
        const int semi = (e->flags & SCENE_DRAW_SEMI) ? st.blend : OPAQUE;
        ++scene_effect_count;
        if (e->kind == SCENE_EFFECT_LINE) {
            /* One source pixel wide, as ship3out's effect_line (clipped at z = 1 first). */
            for (int k = 1; k < e->corners; ++k) {
                float a[3], b[3], ca[3], cb[3];
                memcpy(a, c[k - 1], sizeof a), memcpy(b, c[k], sizeof b);
                memcpy(ca, rgb[k - 1], sizeof ca), memcpy(cb, rgb[k], sizeof cb);
                if (a[2] < 1.0f && b[2] < 1.0f) continue;
                if (a[2] < 1.0f || b[2] < 1.0f) {
                    float *n = a[2] < 1.0f ? a : b, *nc = n == a ? ca : cb;
                    const float *f = n == a ? b : a, *fc = n == a ? cb : ca;
                    const float t = (1.0f - n[2]) / (f[2] - n[2]);
                    for (int q = 0; q < 2; ++q) n[q] += t * (f[q] - n[q]);
                    for (int q = 0; q < 3; ++q) nc[q] += t * (fc[q] - nc[q]);
                    n[2] = 1.0f;
                }
                const float dx = b[0] / b[2] - a[0] / a[2], dy = (b[1] - 0) / b[2] - a[1] / a[2];
                const float length = sqrtf(dx * dx + dy * dy);
                if (length == 0.0f) continue;
                const float scale = 0.5f * pixel / length, x = -dy * scale, y = dx * scale;
                const float q[4][3] = {{a[0] - x * a[2], a[1] - y * a[2], a[2]}, {a[0] + x * a[2], a[1] + y * a[2], a[2]},
                                       {b[0] - x * b[2], b[1] - y * b[2], b[2]}, {b[0] + x * b[2], b[1] + y * b[2], b[2]}};
                const float qc[4][3] = {{ca[0], ca[1], ca[2]}, {ca[0], ca[1], ca[2]}, {cb[0], cb[1], cb[2]}, {cb[0], cb[1], cb[2]}};
                scene_quad(&st, false, semi, false, 4, q, uv, qc);
            }
            continue;
        }
        scene_quad(&st, (e->flags & SCENE_DRAW_TEXTURED) != 0, semi, (e->flags & SCENE_DRAW_CULL) != 0, e->corners == 4 ? 4 : 3, c, uv, rgb);
    }
}

static void scene_effects(const DecodedScene *s, const DecodedView *dv, const SceneView *v, const float rot[9],
                          const float raw[9], const ResolvedView *live_view)
{
    if (!v->screen) return;
    fx_contacts_for(dv, v, raw);
    const SceneEffect *glint[SCENE_SHIP_COUNT * SCENE_ROAD_GLINTS] = {0};
    float core_radius[SCENE_SHIP_COUNT] = {0};
    const float inv_aspect = v->aspect ? 256.0f / (float)v->aspect : 1.0f;
    const unsigned vi = dv->view.view < SCENE_VIEWS_MAX ? dv->view.view : 0;
    if (s->effects)
        scene_effects_run(s, dv, v, rot, raw, live_view, s->effects, dv->effects_first,
                          dv->effects_end < s->effect_count ? dv->effects_end : s->effect_count, s->effect_cameras,
                          s->effect_camera_count, false, glint, core_radius);
    /* A race step's own effects, in place of the PAL scene's stepped ones. */
    if (scene_steps_live && s->step_effects)
        scene_effects_run(s, dv, v, rot, raw, live_view, s->step_effects, s->step_first[vi],
                          s->step_end[vi] < s->step_effect_count ? s->step_end[vi] : s->step_effect_count,
                          s->step_effect_cameras, s->step_effect_camera_count, true, glint, core_radius);
    /* Road glints: the engines' bright dots on the floor, added; no bigger than twice the engine core. */
    if (dv->view.view >= SCENE_VIEWS_MAX) return;
    const RRoadSample *sample = &s->remastered.road_samples[s->remastered.road_sample][dv->view.view];
    for (unsigned id = 0; id < SCENE_SHIP_COUNT * SCENE_ROAD_GLINTS && !scene_full; ++id) {
        const SceneEffect *e = glint[id];
        const float radius = core_radius[id / SCENE_ROAD_GLINTS];
        if (!e || radius <= 0) continue;
        float rel[3], p[3];
        for (int a = 0; a < 3; ++a) rel[a] = (float)((int64_t)e->glint.center[a] + v->position[a]) * 0.5f;
        for (int a = 0; a < 3; ++a) p[a] = rot[a * 3] * rel[0] + rot[a * 3 + 1] * rel[1] + rot[a * 3 + 2] * rel[2];
        p[2] += (float)(v->distance >> 1);
        if (p[2] < 1.0f) continue;
        const float extent = fminf(sample->glint_pixels[id] / (float)v->screen, 2 * radius) * p[2];
        float c[4][3], uv[4][2], rgb[4][3];
        for (int k = 0; k < 4; ++k) {
            c[k][0] = p[0] + (k & 1 ? extent : -extent);
            c[k][1] = p[1] + (k & 2 ? extent : -extent) * inv_aspect;
            c[k][2] = p[2];
            uv[k][0] = (float)(e->uv[k] & 255), uv[k][1] = (float)(e->uv[k] >> 8);
            for (int a = 0; a < 3; ++a) rgb[k][a] = e->color[0][a];
        }
        GpuHwStyle st;
        scene_style(e->tpage, e->clut, &st);
        scene_quad(&st, true, 1, false, 4, c, uv, rgb);
        ++scene_effect_count;
    }
}

/* ---- Ship shadows: each ship's shadow texture projected onto the track faces it lists, as ship3out's
 * r_track_shadows + road_shadows do it, darkening by subtraction; the faces are drawn again, clipped to the
 * shadow's square and pulled a little towards the eye. ---- */
typedef struct { float w[3], uv[2]; } ShadowCorner;

static int shadow_clip(ShadowCorner *out, const ShadowCorner *in, int n, int axis, float edge, bool above)
{
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const ShadowCorner *a = &in[i], *b = &in[(i + 1) % n];
        const float da = above ? edge - a->uv[axis] : a->uv[axis] - edge;
        const float db = above ? edge - b->uv[axis] : b->uv[axis] - edge;
        if (da >= 0) out[m++] = *a;
        if ((da >= 0) != (db >= 0)) {
            const float t = da / (da - db);
            ShadowCorner c;
            for (int q = 0; q < 3; ++q) c.w[q] = a->w[q] + t * (b->w[q] - a->w[q]);
            for (int q = 0; q < 2; ++q) c.uv[q] = a->uv[q] + t * (b->uv[q] - a->uv[q]);
            out[m++] = c;
        }
    }
    return m;
}

static unsigned scene_shadow_faces;

static void scene_shadows(const DecodedScene *s, const DecodedView *dv, const SceneView *v, const float rot[9])
{
    for (unsigned ship = 0; ship < SCENE_SHIP_COUNT && !scene_full; ++ship) {
        const SceneShadow *sh = &dv->shadows[ship];
        if (!sh->head.type) continue;
        float center[3], axis[2][3], normal[3], row[2][4], plane[4];
        /* At a race step the shadow follows its ship's live pose, or moves between its PAL endpoints (ship3out's
         * r_track_shadows). */
        const SceneRacePose *live = scene_live_pose(&s->motion, ship);
        const bool live_step = live && (s->motion.phase || live->pitch_fraction);
        const SceneShadow *old = &s->previous_views[dv->view.view < SCENE_VIEWS_MAX ? dv->view.view : 0].shadows[ship];
        const float blend = s->motion.steps > 1 ? (float)s->motion.phase / s->motion.steps : 1.0f;
        if (live_step) scene_shadow_axes(axis, sh, live);
        for (int a = 0; a < 3; ++a) {
            center[a] = (float)((int64_t)sh->center[a] + v->position[a]);
            if (live_step) {
                center[a] += (float)((int64_t)live->position[a] - live->origin[a]);
                normal[a] = live->floor_normal[a];
                continue;
            }
            axis[0][a] = (float)sh->across[a], axis[1][a] = (float)sh->aft[a], normal[a] = sh->normal[a];
            if (!live && blend < 1 && s->previous && old->head.type) {
                center[a] -= (float)((int64_t)sh->center[a] - old->center[a]) * (1 - blend);
                axis[0][a] -= (axis[0][a] - old->across[a]) * (1 - blend);
                axis[1][a] -= (axis[1][a] - old->aft[a]) * (1 - blend);
                normal[a] -= (normal[a] - old->normal[a]) * (1 - blend);
            }
        }
        bool ok = true;
        for (int u = 0; u < 2 && ok; ++u) {
            const float *other = axis[u ^ 1], *along = axis[u];
            float *r = row[u];
            r[0] = other[1] * normal[2] - other[2] * normal[1];
            r[1] = other[2] * normal[0] - other[0] * normal[2];
            r[2] = other[0] * normal[1] - other[1] * normal[0];
            const float scale = r[0] * along[0] + r[1] * along[1] + r[2] * along[2];
            if (scale > -1 && scale < 1) { ok = false; break; }
            const float inverse = 0.5f / scale;
            r[3] = 0.5f;
            for (int a = 0; a < 3; ++a) r[a] *= inverse, r[3] -= r[a] * center[a];
        }
        if (!ok) continue;
        for (int a = 0; a < 3; ++a) {
            const int b = (a + 1) % 3, c = (a + 2) % 3;
            plane[a] = axis[0][b] * axis[1][c] - axis[0][c] * axis[1][b];
        }
        if (plane[0] * normal[0] + plane[1] * normal[1] + plane[2] * normal[2] < 0)
            for (int a = 0; a < 3; ++a) plane[a] = -plane[a];
        plane[3] = -(plane[0] * center[0] + plane[1] * center[1] + plane[2] * center[2]);
        /* The shadow's texels: corner 0 at uv 0, corner 1 at uv 1. */
        const float lo[2] = {(float)(sh->uv[0] & 255), (float)(sh->uv[0] >> 8)};
        const float hi[2] = {(float)(sh->uv[1] & 255), (float)(sh->uv[1] >> 8)};
        GpuHwStyle st;
        scene_style(sh->tpage, sh->clut, &st);
        TexPlace place;
        C3D_Tex *tex = texture_for_locked(&st, (int)fminf(lo[0], hi[0]), (int)fminf(lo[1], hi[1]),
                                          (int)fmaxf(lo[0], hi[0]), (int)fmaxf(lo[1], hi[1]), &place);
        if (!tex) continue;
        const float ramp = s->motion.steps > 1 ? (float)s->motion.phase / s->motion.steps : 0;
        float rgb[3];
        for (int c = 0; c < 3; ++c) rgb[c] = sh->rgb[c] + (sh->next_rgb[c] - sh->rgb[c]) * ramp;
        for (size_t i = dv->first; i < dv->sky_first && i < s->draw_count && !scene_full; ++i) {
            const SceneDraw *d = &s->draws[i];
            if (d->mesh >= SCENE_MESH_BATCH) continue;
            const unsigned face = d->mesh / 2;
            bool receives = false;
            for (int k = 0; k < SCENE_SHADOW_SECTIONS; ++k)
                if (face - sh->first[k] < sh->count[k]) receives = true;
            if (!receives) continue;
            /* The face's corners around (0 1 3 2), in world units from the camera, with the shadow's uv. */
            static const int ring[4] = {0, 1, 3, 2};
            ShadowCorner poly[2][12];
            int n = 4, above = 0;
            for (int k = 0; k < 4; ++k) {
                const int32_t *xyz = s->meshes[d->mesh].xyz[ring[k]];
                ShadowCorner *c = &poly[0][k];
                for (int a = 0; a < 3; ++a) c->w[a] = (float)((int64_t)xyz[a] + v->position[a]);
                for (int u = 0; u < 2; ++u) c->uv[u] = row[u][0] * c->w[0] + row[u][1] * c->w[1] + row[u][2] * c->w[2] + row[u][3];
                if (plane[0] * c->w[0] + plane[1] * c->w[1] + plane[2] * c->w[2] + plane[3] > 0) ++above;
            }
            if (above == 4) continue;
            int from = 0;
            for (int u = 0; u < 2 && n >= 3; ++u) {
                n = shadow_clip(poly[from ^ 1], poly[from], n, u, 0.0f, false), from ^= 1;
                if (n >= 3) n = shadow_clip(poly[from ^ 1], poly[from], n, u, 1.0f, true), from ^= 1;
            }
            if (n < 3) continue;
            SceneCmd *cmd = scene_begin(tex, 2, (uint32_t)(n - 2) * 3);
            if (!cmd) return;
            float p[12][3], stc[12][2];
            for (int k = 0; k < n; ++k) {
                const ShadowCorner *c = &poly[from][k];
                float h[3];
                for (int a = 0; a < 3; ++a) h[a] = 0.5f * c->w[a];
                for (int a = 0; a < 3; ++a) p[k][a] = rot[a * 3] * h[0] + rot[a * 3 + 1] * h[1] + rot[a * 3 + 2] * h[2];
                p[k][2] += (float)(v->distance >> 1);
                /* Towards the eye (the same picture place, a little less depth): above its face, no fighting. */
                const float z = p[k][2];
                if (z > 1.0f) {
                    const float pull = (z - fminf(8.0f, (z - 1.0f) * 0.02f)) / z;
                    for (int a = 0; a < 3; ++a) p[k][a] *= pull;
                }
                tex_coord(&place, lo[0] + (hi[0] - lo[0]) * c->uv[0], lo[1] + (hi[1] - lo[1]) * c->uv[1], &stc[k][0], &stc[k][1]);
            }
            for (int k = 1; k + 1 < n; ++k) {
                scene_put(p[0], stc[0][0], stc[0][1], rgb);
                scene_put(p[k], stc[k][0], stc[k][1], rgb);
                scene_put(p[k + 1], stc[k + 1][0], stc[k + 1][1], rgb);
            }
            cmd->count += (uint32_t)(n - 2) * 3;
            ++scene_shadow_faces;
        }
    }
}

/* The sky's quads: their own rotation and translation (aspect applied) and lens; moved into the view's camera
 * space so the one projection draws them (x = (x*sky + (sky_geo - geo)*z)/screen, y likewise over aspect). */
static void scene_sky(const DecodedScene *s, const DecodedView *dv, const SceneView *v, const float *live_rot)
{
    if (!dv->has_sky) return;
    const SceneSky *sky = &dv->sky;
    float m[3][4];
    const float screen = (float)v->screen, aspect = v->aspect ? v->aspect / 256.0f : 1.0f;
    float kx = sky->screen / screen, ky = sky->screen / (screen * aspect);
    if (live_rot) {
        /* A live eye turns the backdrop with it (ship3out's sky_live_camera), at the view's own lens; its y
         * carries the aspect, which the projection adds again. */
        sky_live_camera(m, sky, v, live_rot);
        for (int k = 0; k < 4; ++k) m[1][k] /= aspect;
        kx = ky = 1.0f;
    } else {
        for (int a = 0; a < 3; ++a) {
            for (int k = 0; k < 3; ++k) m[a][k] = sky->rotation[a * 3 + k] * (1.0f / 4096);
            m[a][3] = (float)sky->translation[a];
        }
    }
    const float dx = (float)(sky->geometry[0] - v->geometry[0]) / screen;
    const float dy = (float)(sky->geometry[1] - v->geometry[1]) / (screen * aspect);
    scene_pass = LIST_SKY;
    for (size_t i = dv->sky_first; i < dv->end && i < s->draw_count && !scene_full; ++i) {
        const SceneDraw *d = &s->draws[i];
        const SceneMesh *mesh = &s->meshes[d->mesh];
        float c[4][3];
        for (int k = 0; k < 4; ++k) {
            float p[3];
            for (int a = 0; a < 3; ++a)
                p[a] = m[a][0] * mesh->xyz[k][0] + m[a][1] * mesh->xyz[k][1] + m[a][2] * mesh->xyz[k][2] + m[a][3];
            c[k][0] = p[0] * kx + dx * p[2];
            c[k][1] = p[1] * ky + dy * p[2];
            c[k][2] = p[2];
            if (i == dv->sky_first && !k) sky_zlo = sky_zhi = p[2];
            if (p[2] < sky_zlo) sky_zlo = p[2];
            if (p[2] > sky_zhi) sky_zhi = p[2];
        }
        scene_polygon(d, c);
    }
    scene_pass = -1;
}

/* A quad or triangle of display pixels (overlays and HUD digits), in the order ship3out's corners give. */
static void scene_flat_quad(const GpuHwStyle *st, bool textured, bool semi, int corners, const float xy[4][2],
                            const float uv[4][2], const float rgb[4][3])
{
    float p[4][3];
    for (int k = 0; k < corners; ++k) p[k][0] = xy[k][0], p[k][1] = xy[k][1], p[k][2] = 0;
    /* The far edge's coordinate is the first texel past the glyph. Scaled to 240 lines the last line's sample comes
     * within the GPU's vertex rounding (1/16 pixel) of it and took a few pixels of the glyph below in the font:
     * the edges are drawn in by an eighth of a texel. */
    float in[4][2];
    if (textured && corners == 4) {
        for (int a = 0; a < 2; ++a) {
            float lo = uv[0][a], hi = lo;
            for (int k = 1; k < 4; ++k) lo = uv[k][a] < lo ? uv[k][a] : lo, hi = uv[k][a] > hi ? uv[k][a] : hi;
            const float edge = hi - lo >= 1 ? 0.125f : 0;
            for (int k = 0; k < 4; ++k)
                in[k][a] = uv[k][a] == hi ? hi - edge : uv[k][a] == lo ? lo + edge : uv[k][a];
        }
        uv = in;
    }
    scene_quad(st, textured, semi ? st->blend : OPAQUE, false, corners, p, uv, rgb);
}

/* Widescreen: HUD groups anchored left or right move out to the screen's edges. */
static float scene_layout_shift(const DecodedScene *s, unsigned layout)
{
    const float m = scene_margin(s);
    switch (layout) {
    case SCENE_LAYOUT_TOP_LEFT: case SCENE_LAYOUT_BOTTOM_LEFT: return -m;
    case SCENE_LAYOUT_TOP_RIGHT: case SCENE_LAYOUT_BOTTOM_RIGHT: return m;
    default: return 0;
    }
}

/* The race HUD's digits: a clock, lap time or speed from its glyphs (ship3out's emit_hud_digits, at PAL). */
static void scene_digits(const DecodedScene *s, const DecodedView *dv, const SceneHudDigits *d)
{
    const uint32_t value = d->value;
    uint8_t codes[SCENE_HUD_DIGIT_LIMIT];
    unsigned n, first = 0;
    if (d->format == SCENE_HUD_TIME || d->format == SCENE_HUD_LAP) {
        const uint32_t seconds = value / 100 % 60;
        codes[0] = value / 6000 % 10, codes[1] = 10, codes[2] = seconds / 10, codes[3] = seconds % 10;
        n = 4;
        if (d->format == SCENE_HUD_LAP) codes[4] = 11, codes[5] = value / 10 % 10, codes[6] = value % 10, n = 7;
    } else if (d->format == SCENE_HUD_FRACTION) {
        codes[0] = value / 10 % 10, codes[1] = value % 10;
        n = 2;
    } else {
        uint32_t whole = value / 100 > 99999u ? 99999u : value / 100;
        first = SCENE_HUD_DIGIT_LIMIT - 3;
        codes[first] = 11, codes[first + 1] = value / 10 % 10, codes[first + 2] = value % 10;
        do {
            codes[--first] = whole % 10;
            whole /= 10;
        } while (whole || first > SCENE_HUD_DIGIT_LIMIT - 6);
        n = SCENE_HUD_DIGIT_LIMIT;
    }
    GpuHwStyle st;
    scene_style(d->tpage, d->clut, &st);
    float x = dv->view.offset[0] - s->field.display[0] + d->x - 1 + scene_layout_shift(s, d->layout);
    const float y = dv->view.offset[1] - s->field.display[1] + d->y;
    for (unsigned i = first; i < n; ++i) {
        const uint8_t *g = d->glyph[codes[i]];
        float xy[4][2], uv[4][2], rgb[4][3];
        for (int k = 0; k < 4; ++k) {
            const bool right = k & 1, bottom = k & 2;
            xy[k][0] = x + (right ? g[2] * 2 + 1 : 0);
            xy[k][1] = y + (bottom ? d->height : 0);
            uv[k][0] = (float)(uint8_t)(g[0] + (right ? g[2] + 1 : 0));
            uv[k][1] = (float)(uint8_t)(g[1] + (bottom ? d->height : 0));
            rgb[k][0] = rgb[k][1] = rgb[k][2] = 128;
        }
        scene_flat_quad(&st, true, (d->flags & SCENE_DRAW_SEMI) != 0, 4, xy, uv, rgb);
        x += g[2] * 2 + 2;
    }
}

/* The view's overlays of one bucket, last submitted first (the ordering table's head). Overlays anchored to a
 * point in the world (markers over ships) are left out for now. */
static unsigned scene_overlay_count;
static void scene_overlays(const DecodedScene *s, const DecodedView *dv, unsigned bucket)
{
    scene_pass = bucket == SCENE_OVERLAY_BACK ? LIST_BACK : LIST_FRONT;
    const float margin = scene_margin(s), wide_w = s->field.display[2] > 0 ? s->field.display[2] : 512;
    for (size_t i = dv->remastered.overlays_end; i > dv->remastered.overlays_first && !scene_full;) {
        const ROverlay *rec = &s->remastered.overlays[--i];
        scene_raw = false;
        if (rec->head.type == SCENE_HUD_DIGITS) {
            if (bucket == SCENE_OVERLAY_FRONT) scene_digits(s, dv, &rec->digits);
            continue;
        }
        const SceneOverlay *o = &rec->draw;
        if (o->bucket != bucket || rec->camera != UINT32_MAX) continue;
        ++scene_overlay_count;
        const bool field = o->space & SCENE_OVERLAY_FIELD;
        const float x = (field ? 0 : dv->view.offset[0] - s->field.display[0]) + scene_layout_shift(s, o->layout);
        const float y = field ? 0 : dv->view.offset[1] - s->field.display[1];
        const bool textured = o->flags & SCENE_DRAW_TEXTURED, filtered = o->space & SCENE_OVERLAY_FILTERED;
        scene_raw = textured && ((o->space & SCENE_OVERLAY_RAW) || filtered);
        GpuHwStyle st;
        scene_style(o->tpage, o->clut, &st);
        float xy[4][2], uv[4][2], rgb[4][3];
        for (int k = 0; k < o->corners && k < 4; ++k) {
            xy[k][0] = x + o->xy[k][0], xy[k][1] = y + o->xy[k][1];
            /* Fades, the pause's dimming and borders cover the widescreen picture, not its 4:3 middle. */
            if (o->layout == SCENE_LAYOUT_SCREEN && wide_w > 0) xy[k][0] = xy[k][0] * (1 + 2 * margin / wide_w) - margin;
            uv[k][0] = (float)(o->uv[k] & 255), uv[k][1] = (float)(o->uv[k] >> 8);
            for (int a = 0; a < 3; ++a) rgb[k][a] = filtered ? 128 : o->color[k][a];
        }
        scene_flat_quad(&st, textured, (o->flags & SCENE_DRAW_SEMI) != 0, o->corners, xy, uv, rgb);
    }
    scene_raw = false;
    scene_pass = -1;
}

static void scene_flush_list(int list)
{
    int kind = -1;
    for (unsigned i = 0; i < scene_ncmds[list]; ++i) {
        const SceneCmd *c = &scene_cmds[list][i];
        if (!c->count) continue;
        const int k = !c->tex ? KIND_FLAT : c->raw ? KIND_TEX_RAW : KIND_TEX;
        if (k != kind) tex_env(kind = k);
        if (!c->tex) {
            set_alpha(-1);
            set_blend(c->semi == OPAQUE ? -1 : c->semi);
            ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
            continue;
        }
        set_tex(c->tex);
        if (c->semi == OPAQUE) {
            set_alpha(0);
            set_blend(-1);
            ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
        } else {
            /* The texels without the STP bit opaque, those with it blended (as the console). */
            set_alpha(255);
            set_blend(-1);
            ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
            set_alpha(128);
            set_blend(c->semi);
            ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, (int)c->first, (int)c->count);
        }
    }
}

static double scene_build_ms, scene_phase_ms[4]; /* sky, track, models, overlays */
static inline void scene_lap(uint64_t *t, int phase)
{
    const uint64_t now = svcGetSystemTick();
    scene_phase_ms[phase] += (now - *t) * 1000.0 / SYSCLOCK_ARM11;
    *t = now;
}
/* The picture's vertices and draw lists (both eyes use them, moved sideways in the shader). Before
 * C3D_FrameBegin, so the GPU is still drawing the last picture meanwhile. */
static bool scene_build(const DecodedScene *s)
{
    const int eye = 0;
    static unsigned logged;
    if (logged < 6 && eye == 0) {
        ++logged;
        n3ds_logf("scene: %u views, display %d,%d %dx%d, %zu draws, %zu instances (%zu bytes), %zu models\n",
                  (unsigned)s->view_count, s->field.display[0], s->field.display[1], s->field.display[2],
                  s->field.display[3], s->draw_count, s->remastered.model_instances, s->remastered.instance_bytes,
                  s->model_count);
        for (unsigned i = 0; i < s->view_count; ++i)
            n3ds_logf("  view %u: screen %ld draws %zu-%zu-%zu pos %ld,%ld,%ld dist %ld aspect %ld geo %d,%d sky %d"
                      " inst %zu-%zu classic %zu-%zu\n", i,
                      (long)s->views[i].view.screen, s->views[i].first, s->views[i].sky_first, s->views[i].end,
                      (long)s->views[i].view.position[0], (long)s->views[i].view.position[1],
                      (long)s->views[i].view.position[2], (long)s->views[i].view.distance,
                      (long)s->views[i].view.aspect, s->views[i].view.geometry[0], s->views[i].view.geometry[1],
                      s->views[i].has_sky, s->views[i].remastered.instances_first,
                      s->views[i].remastered.instances_end, s->views[i].classic.instances_first,
                      s->views[i].classic.instances_end);
    }
    if (!s->view_count) { ++scene_fail[0]; return false; }
    const DecodedView *dv = &s->views[0];
    /* At a race step the camera is the live one there (ship3out's scene_camera_sample), its rotation finer than
     * the PAL view's; the PAL view's retained poses are carried into it (resolved_camera_delta). */
    static SceneView live_scratch;
    const SceneView *v;
    const float *live_rot = scene_camera_sample(s, 0, 1.0, &live_scratch, &v);
    if (!v->screen) { ++scene_fail[1]; return false; }
    C3D_RenderTarget *t = scene_target_for(eye);
    if (!t) { ++scene_fail[2]; return false; }
    if (eye == 0) ++scene_frames;
    /* The vertices are built once a frame (both eyes draw the same ones, moved sideways in the shader). */
    {
        scene_vbo = scene_vbos[scene_vbo == scene_vbos[0]];
        const uint64_t b0 = svcGetSystemTick();
        N3DS_AT(1);
        LightLock_Lock(&tex_lock);
        N3DS_AT(1);
        ++scene_stamp;
        float rot[9], raw[9];
        for (int i = 0; i < 9; ++i) raw[i] = live_rot ? live_rot[i] : (float)v->rotation[i], rot[i] = raw[i] * (1.0f / 4096);
        ResolvedView live_view[2];
        if (live_rot) {
            resolved_camera_delta(&live_view[0], &dv->view, v, live_rot);
            if (s->previous && s->motion.steps > 1)
                resolved_camera_delta(&live_view[1], &s->previous_views[0].view, v, live_rot);
            else live_view[1] = live_view[0];
        }
        const ResolvedView *lv = live_rot ? live_view : NULL;
        scene_n = 0;
        memset(scene_ncmds, 0, sizeof scene_ncmds);
        scene_full = false;
        scene_edges(s, v);
        uint64_t lap = svcGetSystemTick();
        scene_sky(s, dv, v, live_rot);
        scene_lap(&lap, 0);
        for (size_t i = dv->first; i < dv->sky_first && i < s->draw_count && !scene_full; ++i) {
            const SceneDraw *d = &s->draws[i];
            const SceneMesh *mesh = &s->meshes[d->mesh];
            const int corners = d->corners == 3 ? 3 : 4;
            float c[4][3];
            bool front = false;
            for (int k = 0; k < corners; ++k) {
                scene_camera(v, rot, mesh->xyz[k], c[k]);
                if (c[k][2] > 8.0f) front = true;
            }
            if (!front) continue;
            if (d->mesh < SCENE_MESH_BATCH) scene_strip(s, d, c);
            else scene_polygon(d, c);
        }
        scene_lap(&lap, 1);
        scene_models(s, dv, v, rot, lv);
        scene_pass = -1;
        scene_effects(s, dv, v, rot, raw, lv);
        scene_shadows(s, dv, v, rot);
        scene_road_glows(s, dv, v, rot);
        scene_lap(&lap, 2);
        scene_overlays(s, dv, SCENE_OVERLAY_BACK);
        scene_overlays(s, dv, SCENE_OVERLAY_FRONT);
        texture_check();
        scene_lap(&lap, 3);
        LightLock_Unlock(&tex_lock);
        scene_triangles = scene_n / 3;
        GSPGPU_FlushDataCache(scene_vbo, sizeof(HwVertex) * scene_n);
        scene_build_ms += (svcGetSystemTick() - b0) * 1000.0 / SYSCLOCK_ARM11;
    }
    return true;
}

static bool scene_draw(const DecodedScene *s, int eye, float eye_px, bool wide)
{
    static SceneView live_scratch;
    const SceneView *v;
    scene_camera_sample(s, 0, 1.0, &live_scratch, &v);
    C3D_RenderTarget *t = scene_target_for(eye);
    if (!t) return false;
    if (wide) t = screen_wide;
    const uint32_t clear = v->clear_on ? (uint32_t)v->clear[0] << 24 | (uint32_t)v->clear[1] << 16 |
                                             (uint32_t)v->clear[2] << 8 | 0xFF : 0xFF;
    /* The eyes share the depth buffer: the left eye's commands must reach the GPU before the right eye's clear
     * (citro3d queues a clear at once, but a target's draws only when the command list is split). */
    N3DS_AT(1);
    if (eye) C3D_FrameSplit(0);
    N3DS_AT(1);
    C3D_RenderTargetClear(t, C3D_CLEAR_ALL, clear, 0);
    C3D_FrameDrawOn(t);
    C3D_BindProgram(&scene_program);
    C3D_SetAttrInfo(&attr);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf, scene_vbo, sizeof(HwVertex), 3, 0x210);
    C3D_Mtx m;
    scene_projection_for(s, v, &m);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_scene_projection, &m);
    /* The eye's camera moved sideways by e*(z - P)/screen: its pictures differ by e*(1 - P/z) display pixels,
     * as the PS1 path's (eye_px in screen pixels at full depth, P the stereo plane in half units). */
    const float mw = s->field.display[2] > 0 ? s->field.display[2] : 512;
    const float e = (eye ? eye_px : -eye_px) * mw / 320.0f, plane = n3ds_tune.stereo_plane * 0.5f;
    const float screen = (float)v->screen;
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u_scene_eye, -e * plane / screen, e / screen, 0, 0);
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    C3D_CullFace(GPU_CULL_NONE);
    state_reset();
    /* Overlays in the display's pixels. */
    C3D_Mtx flat;
    {
        const float mh = s->field.display[3] > 0 ? s->field.display[3] : 256;
        float w, xs;
        scene_screen_span(s, &w, &xs);
        const float left = -scene_margin(s) - (w / xs - w) / 2;
        Mtx_OrthoTilt(&flat, left, left + w / xs, mh, 0.0f, -1.0f, 1.0f, true);
    }
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    scene_flush_list(LIST_SKY);
    if (scene_ncmds[LIST_BACK]) {
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_scene_projection, &flat);
        scene_flush_list(LIST_BACK);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_scene_projection, &m);
    }
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    scene_flush_list(LIST_OPAQUE);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_COLOR);
    scene_flush_list(LIST_SEMI);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_scene_projection, &flat);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u_scene_eye, 0, 0, 0, 0);
    scene_flush_list(LIST_FRONT);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    blend(-1);
    state_reset();
    C3D_BindProgram(&program);
    return true;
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
    const bool wide = screen_wide && !show_right;
    const float eye_px = stereo ? slider * n3ds_tune.stereo_strength * 0.5f : 0.0f;
    /* Nothing new and the same picture shown: the screen keeps the last transfer. */
    static int last_shown = -2;
    static float last_eye = -1;
    static int last_movie;
    static bool last_gap;
    if (!f->movie) movie_held = 0, movie_now = -1;
    if (!scene_next && !f->ncmds && f->shown == last_shown && eye_px == last_eye && f->movie == last_movie &&
        f->movie_gap == last_gap) return;
    if (!scene_next && f->shown < 0 && !f->ncmds) return;
    /* The game moves things 25 times a second but sends a scene every field: a scene with the same camera and
     * the same model poses as the last one drawn is not drawn again (the screen keeps it). */
    if (scene_next && !f->ncmds && eye_px == last_eye &&
        !(((const DecodedScene *)scene_next)->motion.steps > 1 && ((const DecodedScene *)scene_next)->motion.head.type)) {
        const DecodedScene *sc = scene_next;
        uint32_t h = 2166136261u;
        if (sc->view_count) {
            const SceneView *v = &sc->views[0].view;
            const uint8_t *p = (const uint8_t *)v->position;
            for (size_t i = 0; i < sizeof v->position; ++i) h = (h ^ p[i]) * 16777619u;
            p = (const uint8_t *)v->rotation;
            for (size_t i = 0; i < sizeof v->rotation; ++i) h = (h ^ p[i]) * 16777619u;
        }
        const uint8_t *p = sc->remastered.instances;
        for (size_t i = 0; p && i < sc->remastered.instance_bytes; i += 4) h = (h ^ *(const uint32_t *)(p + i)) * 16777619u;
        /* The overlays too: a fade or a menu moves over a still picture (left out, a race's fade to black stopped
         * part way and stayed up while the menus loaded). */
        if (sc->view_count && sc->remastered.overlays) {
            const DecodedView *dv = &sc->views[0];
            p = (const uint8_t *)&sc->remastered.overlays[dv->remastered.overlays_first];
            const size_t bytes = (dv->remastered.overlays_end - dv->remastered.overlays_first) * sizeof *sc->remastered.overlays;
            for (size_t i = 0; i + 4 <= bytes; i += 4) h = (h ^ *(const uint32_t *)(p + i)) * 16777619u;
        }
        static uint32_t last_hash;
        static bool have_last;
        if (have_last && h == last_hash) {
            scene_next = NULL;
            ++scene_repeats;
            return;
        }
        last_hash = h, have_last = true;
    }
    last_shown = f->shown;
    last_movie = f->movie;
    last_gap = f->movie_gap;
    last_eye = eye_px;
    const bool trace = false;
    if (trace) n3ds_logf("t frame %lu: %lu cmds %lu verts %lu uploads, shown %d\n", (unsigned long)f->frame,
                       (unsigned long)f->ncmds, (unsigned long)f->nverts, (unsigned long)f->nuploads, f->shown);
    const DecodedScene *sc = scene_next;
    scene_next = NULL;
    /* Leaving a race the menus' fonts are loaded over the track's textures while the last race picture may still
     * be asked for (the slider moved, a turn late): it would be drawn with letters on the walls. */
    if (sc) {
        const uint32_t since = vram_writes - scene_writes;
        if (since > scene_writes_most) scene_writes_most = since;
        if (since > SCENE_WRITES_MAX) {
            ++scene_stale;
            sc = NULL;
            if (!f->ncmds) return;
        }
    }
    bool scene_built = false;
    SceneRaceMotion keep;
    if (sc && scene_program.vertexShader) {
        /* (The decoded scene is the host's own: its motion is moved here for this picture and put back.) */
        DecodedScene *ms = (DecodedScene *)sc;
        keep = ms->motion;
        motion_between(ms, scene_frac);
        scene_built = scene_build(sc);
    }
    N3DS_AT(1);
    C3D_FrameBegin(0);
    N3DS_AT(1);
    if (f->movie) movie_load(f->movie);
    if (trace) n3ds_logf("t begun\n");
    for (int i = 0; i < f->nbuffers; ++i) {
        const BufferRect *b = &f->buffers[i];
        const int map[4] = {b->mx, b->my, b->mw, b->mh};
        /* A new display size or place: what the old one drew beside the new picture would stay (it flickered
         * in the margins between the two buffers during the intro). */
        const bool fresh = hwb[i].gen != b->gen || memcmp(hwb[i].map, map, sizeof map);
        hwb[i].gen = b->gen;
        memcpy(hwb[i].map, map, sizeof map);
        for (int e = 0; e < (stereo ? 2 : 1); ++e) {
            HwBuffer *h = &hwb[i];
            if (!h->target[e]) {
                /* VRAM when there is room, else main memory (the GPU draws into either). */
                /* RGB565: the console's pictures are 15-bit, and four RGBA8 ones (8 MB) did not fit. */
                h->tex_init[e] = C3D_TexInitVRAM(&h->tex[e], (u16)tex_w, (u16)tex_h, GPU_RGB565) ||
                                 C3D_TexInit(&h->tex[e], (u16)tex_w, (u16)tex_h, GPU_RGB565);
                if (h->tex_init[e]) {
                    C3D_TexSetFilter(&h->tex[e], GPU_LINEAR, GPU_LINEAR);
                    C3D_TexSetWrap(&h->tex[e], GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
                    h->target[e] = C3D_RenderTargetCreateFromTex(&h->tex[e], GPU_TEXFACE_2D, 0, -1);
                }
                if (!h->target[e]) {
                    static bool logged;
                    if (!logged) n3ds_logf("gpu: no memory for buffer %d's eye %d picture\n", i, e);
                    logged = true;
                    continue;
                }
            } else if (!fresh) continue;
            C3D_RenderTargetClear(h->target[e], C3D_CLEAR_ALL, 0, 0);
        }
    }
    /* A 24-bit picture whose uploads cover another area than the last one's (licence screen -> movie): black
     * staging, so rows the new picture never uploads don't show the old one's leftovers. */
    static int staging_box[4] = {-1, -1, -1, -1};
    bool staging_cleared = false;
    if (f->rgb24 && f->nuploads && shared_staging_init) {
        int box[4] = {1 << 30, 1 << 30, -1, -1};
        for (uint32_t i = 0; i < f->nuploads; ++i) {
            const Upload *u = &f->uploads[i];
            if (u->x < box[0]) box[0] = u->x;
            if (u->y < box[1]) box[1] = u->y;
            if (u->x + u->w > box[2]) box[2] = u->x + u->w;
            if (u->y + u->h > box[3]) box[3] = u->y + u->h;
        }
        if (memcmp(box, staging_box, sizeof box)) {
            memset(shared_staging.data, 0, 1024 * 512 * 4);
            memcpy(staging_box, box, sizeof box);
            staging_cleared = true;
            n3ds_logf("staging cleared for 24-bit box %d,%d-%d,%d\n", box[0], box[1], box[2], box[3]);
        }
    }
    for (uint32_t i = 0; i < f->nuploads; ++i) tile_upload(&hwb[f->uploads[i].buffer], f, &f->uploads[i]);
    if (shared_staging_init && (f->nuploads || staging_cleared))
        GSPGPU_FlushDataCache(shared_staging.data, 1024 * 512 * 4);
    C3D_BindProgram(&program);
    C3D_SetAttrInfo(&attr);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf, f->vbo, sizeof(HwVertex), 3, 0x210);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    bool ok = true;
    for (int i = 0; i < f->nbuffers; ++i) ok = ok && hwb[i].target[0] && (!stereo || hwb[i].target[1]);
    if (ok) {
        replay_eye(f, 0, eye_px);
        if (stereo) replay_eye(f, 1, eye_px);
    }
    /* A race scene: drawn from ship3out's scene, shown instead of the PS1 buffer. */
    bool scene_shown = false;
    if (sc && scene_program.vertexShader) {
        scene_shown = scene_built && scene_draw(sc, 0, eye_px, wide);
        if (scene_shown && show_right) scene_draw(sc, 1, eye_px, false);
        ((DecodedScene *)sc)->motion = keep;
        if (n3ds_tune.render_delay) svcSleepThread(n3ds_tune.render_delay * 1000000LL);
    }
    if (gfxIsWide() && !wide) gfxSetWide(false);
    gfxSet3D(show_right);
    if (wide && !gfxIsWide()) gfxSetWide(true);
    C3D_RenderTarget *out = wide ? screen_wide : screen[0];
    if (f->shown >= 0) last_shown_buffer = f->shown;
    if (scene_shown || (f->shown >= 0 && ok)) {
        /* The present pass: each eye's picture onto its screen target, filtered 2:1. */
        C3D_BufInfo *pb = C3D_GetBufInfo();
        BufInfo_Init(pb);
        BufInfo_Add(pb, present_vbo, sizeof(HwVertex), 3, 0x210);
        C3D_Mtx m;
        Mtx_OrthoTilt(&m, 0.0f, 400.0f, 240.0f, 0.0f, -1.0f, 1.0f, true);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_projection, &m);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, u_eye, 0, 0, 0, 0);
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
        tex_env(KIND_UPLOAD);
        C3D_AlphaTest(false, GPU_ALWAYS, 0);
        blend(-1);
        /* (The scene drew on the screens itself.) */
        for (int e = 0; e < (show_right ? 2 : 1) && !scene_shown; ++e) {
            C3D_RenderTargetClear(e ? screen[1] : out, C3D_CLEAR_ALL, 0x000000FF, 0);
            C3D_FrameDrawOn(e ? screen[1] : out);
            C3D_TexBind(0, &hwb[f->shown].tex[e]);
            ++draw_calls, C3D_DrawArrays(GPU_TRIANGLES, 0, 6);
        }
        C3D_RenderTargetSetOutput(out, GFX_TOP, GFX_LEFT, SCREEN_TRANSFER_FLAGS);
        C3D_RenderTargetSetOutput(show_right ? screen[1] : NULL, GFX_TOP, GFX_RIGHT, SCREEN_TRANSFER_FLAGS);
    }
    if (trace) n3ds_logf("t replayed\n");
    N3DS_AT(1);
    C3D_FrameEnd(0);
    N3DS_AT(1);
    if (trace) n3ds_logf("t ended\n");
    render_ms += (svcGetSystemTick() - t0) * 1000.0 / SYSCLOCK_ARM11;
    ++frames_rendered;
    cmds_rendered += f->ncmds;
}

void n3ds_gpu_counts(unsigned *pics, unsigned *draws, unsigned *binds)
{
    const bool scene_lines = n3ds_tune.renderer && n3ds_tune.profile;
    if (scene_lines)
        n3ds_logf("scene instances %u (behind %u) overlays %u cmds %u/%u/%u/%u/%u full %d sky z %.0f..%.0f\n",
                  scene_instances, scene_skipped, scene_overlay_count, scene_ncmds[0], scene_ncmds[1], scene_ncmds[2],
                  scene_ncmds[3], scene_ncmds[4], scene_full, sky_zlo, sky_zhi);
    if (scene_lines && scene_frames)
        n3ds_logf("scene build %.2f ms a frame: sky %.2f track %.2f models %.2f overlays %.2f\n",
                  scene_build_ms / scene_frames, scene_phase_ms[0] / scene_frames, scene_phase_ms[1] / scene_frames,
                  scene_phase_ms[2] / scene_frames, scene_phase_ms[3] / scene_frames);
    scene_build_ms = 0;
    memset(scene_phase_ms, 0, sizeof scene_phase_ms);
    scene_instances = scene_skipped = scene_overlay_count = 0;
    if (scene_lines) {
        n3ds_logf("vram written %lu texels so far, largest write %u, most since a picture was sent %lu; race pictures left out %u; textures checked %u, restored %u\n",
                  (unsigned long)vram_writes, written_most, (unsigned long)scene_writes_most, scene_stale, checked, healed);
        scene_writes_most = 0;
        written_most = 0;
        n3ds_logf("scene gpu %.2f ms drawing, %.2f ms processing (last frame), %s\n", C3D_GetDrawingTime(),
                  C3D_GetProcessingTime(), gfxIs3D() ? "3D" : gfxIsWide() ? "2D 800" : "2D 400");
        n3ds_logf("scene repeats skipped %u, effects %u, shadow faces %u, glow faces %u (seen %u sampled %u "
                  "receivers %u)\n", scene_repeats, scene_effect_count, scene_shadow_faces, scene_glow_faces,
                  scene_glow_seen, scene_glow_sampled, scene_glow_receivers);
        scene_effect_count = scene_shadow_faces = scene_glow_faces = 0;
        scene_glow_seen = scene_glow_sampled = scene_glow_receivers = 0;
        scene_repeats = 0;
        n3ds_logf("scene frames %u triangles %u, not drawn: no view %u no screen %u no target %u (failed %d %d, "
                  "linear %lu KB, VRAM %lu KB free)\n", scene_frames, scene_triangles, scene_fail[0], scene_fail[1],
                  scene_fail[2], scene_failed[0], scene_failed[1], (unsigned long)(linearSpaceFree() >> 10),
                  (unsigned long)(vramSpaceFree() >> 10));
    }
    scene_frames = 0;
    memset(scene_fail, 0, sizeof scene_fail);
    *pics = pictures, *draws = draw_calls, *binds = tex_binds;
    pictures = draw_calls = tex_binds = 0;
    if (n3ds_tune.profile)
        n3ds_logf("cmd breaks: buffer %u kind %u blend %u texture %u scissor %u\n", break_why[0], break_why[1],
                  break_why[2], break_why[3], break_why[4]);
    memset(break_why, 0, sizeof break_why);
    if (n3ds_tune.profile) {
        unsigned live[CLASSES] = {0};
        for (int i = 0; i < nblocks; ++i)
            if (blocks[i].valid && blocks[i].used + SETS + 1 > field) ++live[blocks[i].cls];
        n3ds_logf("block sizes used: 32 %u 64 %u 128 %u 256 %u | live 32 %u/%d 64 %u/%d 128 %u/%d\n", class_use[0],
                  class_use[1], class_use[2], class_use[3], live[0], class_count[0], live[1],
                  class_count[1] + more_count, live[2], class_count[2]);
    }
    memset(class_use, 0, sizeof class_use);
}

void n3ds_gpu_stats(double *ms, unsigned *frames, unsigned *cmds, unsigned *decoded)
{
    *ms = render_ms;
    *frames = frames_rendered;
    *cmds = cmds_rendered;
    *decoded = decodes;
    if (tex_misses) n3ds_logf("gpu: %u texture cache misses (primitives dropped)\n", tex_misses);
    if (n3ds_tune.profile)
        n3ds_logf("depth: %u projections, vertices hit %u none %u from-primitive %u\n", depth_puts,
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
        const uint32_t *px = e->tex->data;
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
/* Test runs: a 640x480 picture from an RGB565 render texture (tiled, top rows first) as PPM. */
static void dump_picture(const C3D_Tex *tex, const char *path)
{
    if (!tex || !tex->data) return;
    FILE *out = fopen(path, "wb");
    if (!out) return;
    fprintf(out, "P6\n%d %d\n255\n", render_w, render_h);
    static uint8_t row[1024 * 3];
    const uint16_t *px = tex->data;
    for (int y = 0; y < render_h; ++y) {
        for (int x = 0; x < render_w; ++x) {
            const uint16_t c = px[tile_offset((unsigned)x, (unsigned)y, (unsigned)tex->width)];
            row[x * 3] = (uint8_t)((c >> 11) << 3), row[x * 3 + 1] = (uint8_t)(((c >> 5) & 63) << 2),
            row[x * 3 + 2] = (uint8_t)((c & 31) << 3);
        }
        fwrite(row, 1, (size_t)render_w * 3, out);
    }
    fclose(out);
}

void n3ds_gpu_shot(const char *path_left, const char *path_right, bool right)
{
    C3D_FrameSync();
    gspWaitForVBlank();
    gspWaitForVBlank();
    if (n3ds_tune.renderer == 2) {
        /* Scene compare: the scene's picture and the PS1 buffer's, beside the screen shot. */
        char path[160];
        snprintf(path, sizeof path, "%.*s_scene.ppm", (int)(strlen(path_left) - 4), path_left);
        snprintf(path, sizeof path, "%.*s_gp0.ppm", (int)(strlen(path_left) - 4), path_left);
        if (last_shown_buffer >= 0 && hwb[last_shown_buffer].target[0]) dump_picture(&hwb[last_shown_buffer].tex[0], path);
    }
    for (int e = 0; e < (right ? 2 : 1); ++e) {
        const uint8_t *fb = gfxGetFramebuffer(GFX_TOP, e ? GFX_RIGHT : GFX_LEFT, NULL, NULL);
        FILE *out = fopen(e ? path_right : path_left, "wb");
        if (!out) continue;
        const int columns = gfxIsWide() ? 800 : 400;
        fprintf(out, "P6\n%d 240\n255\n", columns);
        static uint8_t row[800 * 3];
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < columns; ++x) {
                const uint8_t *p = fb + (x * 240 + (239 - y)) * 3;
                row[x * 3] = p[2], row[x * 3 + 1] = p[1], row[x * 3 + 2] = p[0];
            }
            fwrite(row, 1, (size_t)columns * 3, out);
        }
        fclose(out);
    }
}
