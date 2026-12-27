/* The PS1 GPU's primitives on the DS 3D hardware.
 *
 * Primitives arrive from src/gpu.c already decoded, in PS1 screen space.
 * Each becomes one DS triangle or quad under an orthographic projection; a
 * per-primitive depth that falls with submission order reproduces the PS1's
 * painter's order through the depth buffer. PS1 texture pages are copied to
 * DS texture VRAM unchanged (4- and 8-bit texels have the same layout) and
 * CLUTs become DS palettes, both cached and invalidated by VRAM writes.
 *
 * Add and subtract use intensity-weighted alpha. Exact PS1 blending,
 * modulation above 1.0, texture windows and per-texel STP are not supported. */
#include <nds.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ds3d.h"
/* ARM code, not Thumb: the 32 by 32 to 64 bit multiplies here are single
 * instructions in ARM mode and library calls in Thumb. */
#pragma GCC target ("arm")

#ifdef SHIP_DS3D
/* Only word accesses: LCDC VRAM does not support byte stores. */
uint32_t *const ship_scene_point_revision = (uint32_t *)VRAM_F;
uint32_t *const ds_end_flags = (uint32_t *)VRAM_I;
#endif

enum { MAX_POLYS = 2040, SLOTS = 16, SLOT_BYTES = 32 * 1024 };

static int area_x0, area_y0, area_w = 320, area_h = 240, off_x, off_y;
static unsigned poly_n, frame_no;
/* The projection loaded: 0 none, 1 the 2D one, 2 a perspective one. */
static int proj_kind;
static int32_t proj_key[6];
/* Depth of the 2D primitives, in 1/32768ths of the depth range: the entry of
 * the ordering table they hang from sets it, falling by a step for each so
 * that the PS1's drawing order still decides among them. */
static int slot = -1;
static int32_t depth_2d = 32767, zsf4 = 0x155;
static unsigned hw_faces;
static uint32_t last_teximage = 1, last_pltt = ~0u;
/* Bumped when a texture page or palette that a display list may name moves. */
static uint32_t tex_gen;
/* A display list may still be going to the geometry FIFO by DMA: wait for it
 * before the CPU writes a command itself. */
/* Timing for the DS_STATS report; without it the build does no timing. */
#if defined(DS3D_TIMING) && !defined(DS_STATS)
#define DS_STATS
#endif
#ifdef DS_STATS
#define STAT_START(t) const uint32_t t = cpuGetTiming()
#define STAT_ADD(acc, t) ((acc) += cpuGetTiming() - (t))
#else
#define STAT_START(t) ((void)0)
#define STAT_ADD(acc, t) ((void)0)
#endif
uint32_t ds3d_t_dma;
static inline void gx_sync(void)
{
    if (!(DMA_CR(0) & DMA_BUSY)) return;
    STAT_START(t);
    while (DMA_CR(0) & DMA_BUSY) {}
    STAT_ADD(ds3d_t_dma, t);
}

/* Measurement: time in the model jobs, in 2D primitives, and waiting at the
 * first command after a swap (the geometry engine halts until VBlank). */
uint32_t ds3d_t_jobs, ds3d_t_2d, ds3d_t_swap, ds3d_t_fifo, ds3d_t_enqueue, ds3d_t_dispatch, ds3d_t_dispatch_words;
uint32_t ds3d_now(void) { return cpuGetTiming(); }
uint32_t ds3d_t_class[4], ds3d_n_class[4];
static bool swap_pending;

static bool flushed;
static void swap_wait(void)
{
    flushed = false;
    if (!swap_pending) return;
    swap_pending = false;
    STAT_START(t);
    while (GFX_STATUS & (1u << 27)) {}
    STAT_ADD(ds3d_t_swap, t);
}

/* Statistics for the measurements. */
unsigned ds3d_polys_last, ds3d_dropped_last, ds3d_uploads, ds3d_upload_bytes;
static unsigned dropped;

/* ---- texture pages ------------------------------------------------------ */

/* Only the first slot holds a descriptor. Its mask covers the entire page.
 * Invalidating a descriptor must not free storage named by queued commands. */
typedef struct { int16_t key; uint16_t mask; uint32_t used; } Slot;
static Slot slots[SLOTS];
static unsigned pinned_slots;

/* Four full-resolution 4-bit road images per slot. */
enum { TRACK_SLOT = -3, TRACK_PER_SLOT = 4 };
typedef struct { const uint8_t *tiles; uint32_t sources; } TrackImage;
static TrackImage road[TRACK_PER_SLOT * SLOTS];
static unsigned displayed_slots;

/* Alpha masks of 4-bit UI rectangles. A texel in a shared atlas can be
 * transparent in one layer and opaque in the next, depending on the CLUT. */
enum { UI_SLOT = -2, UI_HASH = 256 };
typedef struct { uint32_t key, rect, image; uint16_t bytes, coverage; } UiTexture;
static UiTexture ui[UI_HASH];
static uint32_t ui_pages;
/* Recycle atlas space at 1 KiB granularity, not whole 32 KiB slots.
 * A few persistent HUD glyphs must not pin every frame of an explosion. */
static uint32_t ui_live[SLOTS], ui_displayed[SLOTS];
static unsigned ui_slot, ui_used, ui_end;
static uint32_t ramp_image;
static uint32_t feed_image;
static bool feed_requested, feed_reserved, feed_capturing;
enum { FEED_FIRST = SLOTS - 4, FEED_BANK = 0xfu << FEED_FIRST, FEED_BYTES = 64 * 64 * 2 };

static void ui_clear(void)
{
    if (!ui_pages && !ramp_image && !feed_image) return;
    feed_image = 0;
    ramp_image = 0;
    memset(ui, 0, sizeof ui);
    ui_pages = 0;
    ui_used = ui_end = 0;
    for (unsigned i = 0; i < SLOTS; ++i)
        if (slots[i].key == UI_SLOT) slots[i] = (Slot){.key = -1};
}

/* Remove only overlapping entries. A deleted entry must not end a probe
 * chain: burst animations cycle through many palettes of the same UVs. */
enum { UI_DELETED = 1 };
static void ui_evict(unsigned slot, unsigned start, unsigned end)
{
    if (slot == ui_slot) ui_end = ui_used = 0;
    const unsigned base = slot * SLOT_BYTES;
    for (unsigned i = 0; i < UI_HASH; ++i) {
        if (ui[i].key <= UI_DELETED) continue;
        const unsigned offset = (ui[i].image & 65535) * 8;
        if (offset < base + end && offset + ui[i].bytes > base + start) ui[i].key = UI_DELETED;
    }
    const unsigned ramp = (ramp_image & 65535) * 8;
    if (ramp < base + end && ramp + 256 > base + start) ramp_image = 0;
    const unsigned feed = (feed_image & 65535) * 8;
    if (feed < base + end && feed + FEED_BYTES > base + start) feed_image = 0;
}

static void ui_pin(uint32_t image, unsigned bytes)
{
    const unsigned offset = (image & 65535) * 8;
    const unsigned first = (offset % SLOT_BYTES) >> 10;
    const unsigned last = ((offset % SLOT_BYTES) + bytes - 1) >> 10;
    ui_live[offset / SLOT_BYTES] |= (UINT32_MAX << first) & (UINT32_MAX >> (31 - last));
}

#ifdef DS_MEMORY_STATS
static unsigned peak_slots, peak_palette, writes, evictions;
static uint32_t written_pages, loaded_pages, palette_pages;
#endif

/* One bit per 64 x 256 halfword PS1 page, including wrapped transfers. */
static uint32_t page_mask(int x, int y, int w, int h)
{
    uint32_t mask = 0;
    for (int row = y / 256; row * 256 < y + h; ++row)
        for (int col = x / 64; col * 64 < x + w; ++col)
            mask |= UINT32_C(1) << ((row & 1) * 16 + (col & 15));
    return mask;
}

static int page_key(unsigned page) { return (int)(page & 0x1F) | (int)((page >> 7) & 3) << 5; }
static int page_slots(int depth) { return depth == 0 ? 1 : depth == 1 ? 2 : 4; }

/* GX idle only means geometry is done. The rasterizer still fetches
 * textures from line 214 through the first part of the next scanout.
 * Leave a margin at both ends and keep each LCDC transfer short. */
static void texture_window(void)
{
    if (!displayed_slots) return;
    while ((unsigned)(REG_VCOUNT - 152) >= 54) {}
}

void ds3d_texture_lcd(int on)
{
    if (on) {
        texture_window();
        VRAM_CR = 0x80808080u;
    }
    else {
        vramSetBankA(VRAM_A_TEXTURE_SLOT0); vramSetBankB(VRAM_B_TEXTURE_SLOT1);
        vramSetBankC(VRAM_C_TEXTURE_SLOT2);
        if (!feed_capturing) vramSetBankD(VRAM_D_TEXTURE_SLOT3);
    }
}

void ds3d_read_rows(uint16_t *out, const uint16_t *src, unsigned pitch, unsigned rows)
{
    /* A tile never crosses a 128 KiB bank. Leave the other banks alone. */
    unsigned shift = ((uintptr_t)src - (uintptr_t)VRAM_A) / (128 * 1024) * 8;
    texture_window();
    uint32_t saved = VRAM_CR;
    VRAM_CR = (saved & ~(0xffu << shift)) | (0x80u << shift);
    for (unsigned r = 0; r < rows; ++r)
        memcpy(out + r * 64, src + r * pitch, 64 * sizeof *out);
    VRAM_CR = saved;
}

static void pack_idle_slots(void)
{
    /* During loading the old screen can repeat for many refreshes, even
     * after writes to PS1 memory invalidate its texture descriptors. */
    unsigned busy = pinned_slots | displayed_slots;
    for (int i = 0; i < SLOTS; ++i) busy |= slots[i].mask;
    if (feed_reserved) busy |= FEED_BANK;
    if (busy != 0xffff) gpu_ds_pack((uint16_t *)VRAM_A, 0xffffu & ~busy);
}

static void upload_page(int slot, int key)
{
    const int x = (key & 15) * 64, y = ((key >> 4) & 1) * 256, depth = (key >> 5) & 3;
#ifdef DS_MEMORY_STATS
    loaded_pages |= page_mask(x, y, 64 * page_slots(depth), 256);
#endif
    uint32_t *dst = (uint32_t *)((uint8_t *)VRAM_A + slot * SLOT_BYTES);
    uint16_t *base = (uint16_t *)dst;
    const unsigned strips = page_slots(depth);
    gpu_ds_evict(base, strips * SLOT_BYTES / sizeof *base);
    for (int row = 0; row < 256; ++row) {
        if (!(row & 3)) ds3d_texture_lcd(1);
        for (unsigned strip = 0; strip < strips; ++strip) {
            const uint16_t *src = __builtin_assume_aligned(gpu_ds_mapped_row(x + strip * 64, y + row), 4);
            if (depth < 2) {
                /* LCDC VRAM needs halfword or word stores, never byte stores. */
                for (int k = 0; k < 64; k += 2) {
                    uint32_t pair;
                    memcpy(&pair, src + k, sizeof pair);
                    *dst++ = pair;
                }
            } else {
                uint16_t *d16 = (uint16_t *)dst;
                for (int k = 0; k < 64; ++k)
                    d16[k] = src[k] ? (uint16_t)(src[k] | 0x8000) : 0;
                dst += 32;
            }
        }
        if ((row & 3) == 3) ds3d_texture_lcd(0);
    }
    ds3d_upload_bytes += strips * SLOT_BYTES;
    if (depth < 2) gpu_ds_adopt(base, x, y, strips);
    ++ds3d_uploads;
}

static inline void pin_page(int i)
{
    slots[i].used = frame_no;
    pinned_slots |= slots[i].mask;
}

static void feed_release(void)
{
    if (feed_capturing) {
        while (REG_DISPCAPCNT & DCAP_ENABLE) {}
        vramSetBankD(VRAM_D_TEXTURE_SLOT3);
        feed_capturing = false;
    }
    feed_reserved = false;
}

static void evict_slots(unsigned best_mask)
{
    for (int j = 0; j < SLOTS; ++j)
        if (slots[j].mask & best_mask) {
            if (slots[j].key == UI_SLOT) {
                ui_evict(j, 0, SLOT_BYTES);
                slots[j] = (Slot){.key = -1};
                continue;
            }
            if (slots[j].key == TRACK_SLOT)
                memset(&road[TRACK_PER_SLOT * j], 0, TRACK_PER_SLOT * sizeof *road);
#ifdef DS_MEMORY_STATS
            ++evictions;
#endif
            slots[j] = (Slot){.key = -1};
            ++tex_gen;
        }
}

/* Allocate an aligned run without reusing memory named by queued draws. */
static int reserve_slots(int n, int key)
{
    /* Rank aligned runs by the youngest overlapping allocation. A smaller
     * run may start in the middle of an older, larger page. */
    int best = -1;
    unsigned best_mask = 0, best_age = 0;
    for (int i = 0; i < SLOTS; i += n) {
        if (i == FEED_FIRST && feed_reserved && best >= 0) break;
        const unsigned mask = ((1u << n) - 1) << i;
        if (mask & pinned_slots) continue;
        if (key == UI_SLOT && (mask & displayed_slots)) continue;
        unsigned age = UINT32_MAX;
        for (int j = 0; j < SLOTS; ++j)
            if ((slots[j].mask & mask) && frame_no - slots[j].used < age)
                age = frame_no - slots[j].used;
        if (best < 0 || age > best_age) { best = i; best_mask = mask; best_age = age; }
        if (age == UINT32_MAX) break;
    }
    if (best < 0) return -1;
    if (feed_reserved && (best_mask & FEED_BANK)) feed_release();
    evict_slots(best_mask);
    slots[best] = (Slot){.key = (int16_t)key, .mask = (uint16_t)best_mask};
    pin_page(best);
    return best;
}

/* The DS texture address in 8-byte units, or UINT32_MAX if no run is free. */
ITCM_CODE static uint32_t page_address(unsigned page)
{
    const int key = page_key(page), n = page_slots((key >> 5) & 3);
    for (int i = 0; i < SLOTS; i += n)
        if (slots[i].key == key) { pin_page(i); return (uint32_t)i * SLOT_BYTES / 8; }
    const int best = reserve_slots(n, key);
    if (best < 0) return UINT32_MAX;
    upload_page(best, key);
    pack_idle_slots();
    return (uint32_t)best * SLOT_BYTES / 8;
}

/* ---- CLUTs --------------------------------------------------------------- */

/* The last palette entry block holds the white texel for the alpha ramp. */
enum { CLUT_HASH = 1024, PAL_BYTES = 64 * 1024 - 16 };
typedef struct { uint32_t key; uint16_t off16, clear; } Clut; /* key 0: empty */
static Clut cluts[CLUT_HASH];
static unsigned pal_used, clut_count; /* bytes, entries */
static bool pal_pinned, pal_reset;

#ifdef DS_MEMORY_STATS
void ds3d_memory_report(void)
{
    fprintf(stderr, "VRAM backing=%u KiB\n", gpu_ds_vram_bytes() / 1024);
    fprintf(stderr, "VRAM writes=%u pages=%08lx textures=%08lx palettes=%08lx evictions=%u pinned=%u KiB palette=%u B\n",
            writes, (unsigned long)written_pages, (unsigned long)loaded_pages,
            (unsigned long)palette_pages, evictions, peak_slots * 32, peak_palette);
    written_pages = loaded_pages = palette_pages = 0;
    writes = evictions = peak_slots = 0;
    peak_palette = pal_used;
}
#endif

static void cluts_clear(void)
{
    last_teximage = 1;
    ++tex_gen;
    memset(cluts, 0, sizeof cluts);
    /* Forget stale lookups immediately, but append past palettes already
     * used this frame. Reclaim their storage at the frame boundary. */
    if (pal_pinned) pal_reset = true;
    else pal_used = 0;
    clut_count = 0;
}

/* Approximate additive sprites by blending a full-intensity hue with
 * coverage proportional to its brightness. Black then contributes nothing. */
static unsigned peak_channel(unsigned c)
{
    unsigned peak = c & 31;
    if (((c >> 5) & 31) > peak) peak = (c >> 5) & 31;
    if (((c >> 10) & 31) > peak) peak = (c >> 10) & 31;
    return peak;
}

enum { CLUT_4, CLUT_8, CLUT_LIGHT };
ITCM_CODE static const Clut *clut_find(unsigned clut, unsigned kind)
{
    const uint32_t key = 0x80000000u | kind << 16 | clut;
    unsigned h = (clut * 2654435761u) >> 22;
    for (;; h = (h + 1) & (CLUT_HASH - 1)) {
        if (cluts[h].key == key) { pal_pinned = true; return &cluts[h]; }
        if (!cluts[h].key) break;
    }
    const unsigned colours = kind == CLUT_8 ? 256 : 16;
    if (pal_used + colours * 2 > PAL_BYTES || clut_count >= CLUT_HASH * 3 / 4) {
        if (pal_pinned) { pal_reset = true; return NULL; }
        cluts_clear();
        h = (clut * 2654435761u) >> 22;
    }
    const int x = (int)(clut & 0x3F) * 16, y = (int)((clut >> 6) & 0x1FF);
    const uint16_t *src = gpu_ds_vram_row(x, y);
    uint16_t clear = 0;
    uint16_t dst[256];
    for (unsigned k = 0; k < colours; ++k) {
        if (k && !((x + k) & 63)) src = gpu_ds_vram_row(x + k, y);
        const uint16_t c = src[(x + k) & 63];
        /* A3I5 rounds peaks below 3/31 to zero coverage. */
        unsigned peak = kind == CLUT_LIGHT ? peak_channel(c) : 0;
        if (k < 16 && (kind == CLUT_LIGHT ? peak < 3 : !c)) clear |= 1u << k;
        if (peak) {
            unsigned r = (c & 31) * 31 / peak, g = ((c >> 5) & 31) * 31 / peak;
            unsigned b = ((c >> 10) & 31) * 31 / peak;
            dst[k] = r | g << 5 | b << 10;
        } else dst[k] = c & 0x7FFF;
    }
    texture_window();
    vramSetBankE(VRAM_E_LCD);
    memcpy((uint8_t *)VRAM_E + pal_used, dst, colours * 2);
    vramSetBankE(VRAM_E_TEX_PALETTE);
    cluts[h].key = key;
    cluts[h].off16 = (uint16_t)(pal_used / 16);
    cluts[h].clear = clear;
    pal_used += colours * 2;
#ifdef DS_MEMORY_STATS
    palette_pages |= page_mask(x, y, colours, 1);
    if (pal_used > peak_palette) peak_palette = pal_used;
#endif
    ++clut_count;
    pal_pinned = true;
    return &cluts[h];
}

/* Both page reads and GPU writes wrap within the PS1 VRAM dimensions. */
static bool overlaps(int a, int width_a, int b, int width_b, unsigned mask)
{
    return (((unsigned)a - b) & mask) < (unsigned)width_b ||
           (((unsigned)b - a) & mask) < (unsigned)width_a;
}

void ds3d_vram_written(int x, int y, int w, int h)
{
#ifdef DS_MEMORY_STATS
    ++writes;
    written_pages |= page_mask(x, y, w, h);
#endif
    last_teximage = 1; /* the next primitive looks its texture up again */
    const uint32_t changed = page_mask(x, y, w, h);
    if (ui_pages & changed) ui_clear();
    for (unsigned i = 0; i < TRACK_PER_SLOT * SLOTS; ++i)
        if (road[i].tiles && (road[i].sources & changed)) {
            road[i].tiles = NULL;
            ++tex_gen;
        }
    /* Pages that overlap the write. */
    for (int i = 0; i < SLOTS; ++i) {
        if (slots[i].key < 0) continue;
        const int key = slots[i].key, depth = (key >> 5) & 3;
        const int px = (key & 15) * 64, py = ((key >> 4) & 1) * 256, pw = depth == 0 ? 64 : depth == 1 ? 128 : 256;
        if (overlaps(x, w, px, pw, 1023) && overlaps(y, h, py, 256, 511)) {
            ++tex_gen;
            slots[i] = (Slot){.key = -1};
        }
    }
    pack_idle_slots();
    /* Unrelated pixels can share a row with a palette. */
    if (pal_used)
        for (unsigned k = 0; k < CLUT_HASH; ++k) {
            if (!cluts[k].key) continue;
            const unsigned key = cluts[k].key;
            const int cx = (key & 63) * 16, cy = (key >> 6) & 511;
            const int width = ((key >> 16) & 3) == CLUT_8 ? 256 : 16;
            if (overlaps(y, h, cy, 1, 511) && overlaps(x, w, cx, width, 1023)) {
                cluts_clear();
                break;
            }
        }
}

/* ---- geometry ------------------------------------------------------------- */

/* Perspective depth: clip z = A z + B w over view z in GTE units (1/4096 of
 * a DS unit), near plane 128 and far 131072 units. Depth is z / w. */
enum { NEAR = 128, FAR = 131072 };
#define PERSP_A ((int32_t)(((int64_t)(FAR + NEAR) << 12) / (FAR - NEAR)))
#define PERSP_B ((int32_t)(-((int64_t)2 * FAR * NEAR << 12) / (FAR - NEAR) / 4096))

#ifndef DS3D_CPU_PROJ
/* Models load only their pose (4x3) and the geometry engine multiplies it by
 * the perspective, kept in the projection matrix while models are drawn.
 * Other drawing loads its whole transform with an identity projection. */
static int hw_proj; /* 0: identity projection, 1: the perspective */
static uint32_t persp_ver, hw_proj_ver;
static inline void proj_identity(void)
{
    if (!hw_proj) return;
    hw_proj = 0;
    MATRIX_CONTROL = GL_PROJECTION;
    MATRIX_IDENTITY = 0;
    MATRIX_CONTROL = GL_MODELVIEW;
}
#else
static inline void proj_identity(void) {}
#endif

static void projection(void)
{
    /* Keep the 2D key separate: a HUD area change must not validate an
     * old perspective matrix at the new dimensions. */
    static int width, height;
    static int32_t m[16] = {[10] = 512, [12] = -4096, [13] = 4096, [15] = 4096};
    if (width != area_w || height != area_h) {
        width = area_w;
        height = area_h;
        m[0] = 256 * 4096 / width;
        m[5] = -256 * 4096 / height;
    } else if (proj_kind == 1) return;
    proj_identity();
    proj_kind = 1;
    /* Vertices are pixels / 128 in 4.12, and z is depth in 1/32768ths of
     * the range; v * M with rows as in the DS. */
    for (int i = 0; i < 16; ++i) MATRIX_LOAD4x4 = m[i];
}

/* The depth a 2D primitive in ordering-table entry `slot` gets, on the scale
 * the models' perspective depth uses. Entry k holds faces whose average depth
 * D gave (zsf4 * 4 * D >> 12 >> 6) + bias; the effects use a bias of 5. */
static int32_t slot_depth(void)
{
    if (slot < 0) return 32767;
    if (slot >= 1070) return 32767;
    const int64_t otz = (int64_t)(slot > 5 ? slot - 5 : 0) << 6;
    int32_t z = zsf4 > 0 ? div64(otz << 12, 4 * zsf4) : (int32_t)otz;
    if (z < NEAR + 64) z = NEAR + 64;
    /* z / w = A + B / z, scaled from 4.12 to 1/32768ths. */
    int64_t d = (int64_t)PERSP_A * 8 + div64((int64_t)PERSP_B * 4096 * 8, z);
    if (d > 32767) d = 32767;
    if (d < -16384) d = -16384;
    return (int32_t)d;
}

/* The DS hardware divider, for game code that has no libnds. */
int32_t ds3d_div64(int64_t num, int32_t den) { return div64(num, den); }

/* slot_depth() remembered per slot: it depends only on the slot and zsf4. */
static int16_t slot_depth_memo[1070];
static int32_t slot_depth_zsf4 = -1;
ITCM_CODE void ds3d_slot(unsigned index)
{
    slot = (int)index;
    int32_t d;
    if (index < 1070) {
        if (zsf4 != slot_depth_zsf4) {
            for (int k = 0; k < 1070; ++k) slot_depth_memo[k] = INT16_MIN;
            slot_depth_zsf4 = zsf4;
        }
        d = slot_depth_memo[index];
        if (d == INT16_MIN) slot_depth_memo[index] = (int16_t)(d = slot_depth());
    } else d = slot_depth();
    if (d < depth_2d) depth_2d = d;
}

void ds3d_offset(int x, int y) { off_x = x; off_y = y; }

void ds3d_area(int x0, int y0, int x1, int y1)
{
    area_x0 = x0; area_y0 = y0;
    area_w = x1 - x0 + 1; area_h = y1 - y0 + 1;
    if (area_w < 16) area_w = 16;
    if (area_h < 16) area_h = 16;
}

static inline uint32_t xy_of(int x, int y)
{
    x -= area_x0; y -= area_y0;
    if (x < -1023) x = -1023; else if (x > 1023) x = 1023;
    if (y < -1023) y = -1023; else if (y > 1023) y = 1023;
    return ((uint32_t)(x * 32) & 0xFFFF) | (uint32_t)(y * 32) << 16;
}

static inline uint32_t colour15(int r, int g, int b, bool modulate)
{
    if (modulate) {
        r = (r * 31 + 64) >> 7; g = (g * 31 + 64) >> 7; b = (b * 31 + 64) >> 7;
        if (r > 31) r = 31;
        if (g > 31) g = 31;
        if (b > 31) b = 31;
    } else { r >>= 3; g >>= 3; b >>= 3; }
    return (uint32_t)(r | g << 5 | b << 10);
}

static uint32_t last_format = ~0u;
static unsigned semi_id;

/* Keep all 128x128 samples, mapping each tile's local colours to the
 * game's whole-face palette. 8-bit images crowd out the HUD atlas. */
static void upload_track(unsigned index, const uint8_t *tiles, unsigned palette)
{
    const unsigned px = (palette & 63) * 16, py = (palette >> 6) & 511;
    uint16_t whole[16];
    memcpy(whole, gpu_ds_vram_row(px, py) + (px & 63), sizeof whole);
    uint16_t *base = (uint16_t *)VRAM_A + index * 4096;
    uint32_t sources = 1u << (px / 64 + py / 256 * 16);
    for (unsigned t = 0; t < 16; ++t) {
        const uint8_t *tile = tiles + 60 + t * 12;
        const unsigned page = tile[0] & 31;
        const unsigned clut = tile[2] | tile[3] << 8;
        const unsigned cx = (clut & 63) * 16, cy = (clut >> 6) & 511;
        sources |= 1u << page | 1u << (cx / 64 + cy / 256 * 16);
        const uint16_t *colors = gpu_ds_vram_row(cx, cy) + (cx & 63);
        uint16_t map[16];
        for (unsigned i = 0; i < 16; ++i) {
            int best = 3072;
            for (unsigned j = 0; j < 16; ++j) {
                int r = (colors[i] & 31) - (whole[j] & 31);
                int g = (colors[i] >> 5 & 31) - (whole[j] >> 5 & 31);
                int b = (colors[i] >> 10 & 31) - (whole[j] >> 10 & 31);
                int error = r*r + g*g + b*b;
                if (error < best) { map[i] = j; best = error; }
                if (!error) break;
            }
        }
        const unsigned x = (page & 15) * 64, y = (page & 16) * 16 + tile[5];
        ds3d_texture_lcd(1);
        for (unsigned r = 0; r < 32; ++r) {
            const uint16_t *src = gpu_ds_mapped_row(x, y + r) + tile[4] / 4;
            uint16_t *dst = base + (t / 4 * 32 + r) * 32 + t % 4 * 8;
            for (unsigned k = 0; k < 8; ++k) {
                unsigned p = src[k];
                dst[k] = map[p & 15] | map[p >> 4 & 15] << 4 |
                         map[p >> 8 & 15] << 8 | map[p >> 12] << 12;
            }
        }
        ds3d_texture_lcd(0);
    }
    road[index] = (TrackImage){tiles, sources};
}

enum { TRACK_IMAGE = 1u << 31 };
void ds3d_track_face(const Ds3dHwVertex v[4], const uint8_t *tiles)
{
    int index = -1;
    for (int i = 0; i < TRACK_PER_SLOT * SLOTS; ++i) {
        if (road[i].tiles == tiles) { index = i; break; }
        const int s = i / TRACK_PER_SLOT;
        if (!road[i].tiles && slots[s].key == TRACK_SLOT &&
            (!road[i].sources || !(pinned_slots & (1u << s))) && index < 0) index = i;
    }
    if (index < 0) {
        const int s = reserve_slots(1, TRACK_SLOT);
        if (s < 0) { ++dropped; return; }
        gpu_ds_evict((uint16_t *)VRAM_A + s * SLOT_BYTES / 2, SLOT_BYTES / 2);
        index = TRACK_PER_SLOT * s;
    }
    pin_page(index / TRACK_PER_SLOT);
    unsigned palette = tiles[2] | tiles[3] << 8;
    if (!road[index].tiles) upload_track(index, tiles, palette);
    ds3d_hw_face(v, 4, DS3D_TEXTURED, TRACK_IMAGE | index, palette);
}

/* Resolve the same binding for immediate and recorded faces. If this
 * frame filled VRAM, drop the face rather than corrupt earlier draws. */
static bool texture_binding(unsigned page, unsigned clut, uint32_t *image, uint32_t *pltt)
{
    if (page & TRACK_IMAGE) {
        const Clut *c = clut_find(clut, CLUT_4);
        if (!c) return false;
        *image = (page & ~TRACK_IMAGE) * 1024 | 4u << 20 | 4u << 23 | 3u << 26;
        *pltt = c->off16;
        return true;
    }
    const unsigned depth = (page >> 7) & 3;
    const uint32_t format = depth == 0 ? 3 : depth == 1 ? 4 : 7;
    const unsigned previous = pinned_slots;
    const uint32_t addr = page_address(page);
    if (addr == UINT32_MAX) return false;
    *image = addr | 1u << 16 | 1u << 17 | 5u << 20 | 5u << 23 | format << 26;
    if (depth < 2) {
        const Clut *c = clut_find(clut, depth);
        if (!c) { pinned_slots = previous; return false; }
        *pltt = c->off16;
        if (c->clear & 1) *image |= 1u << 29;
    }
    return true;
}

/* Polygon attributes, texture and palette for a primitive. */
ITCM_CODE static bool state(unsigned flags, unsigned page, unsigned clut, uint32_t sides, unsigned opacity)
{
    /* Most faces repeat the one before: same page, palette and sides. */
    static unsigned last_flags = ~0u, last_page, last_clut, last_sides;
    const unsigned texformat = (last_teximage >> 26) & 7;
    if (!(flags & DS3D_SEMI) && flags == last_flags && page == last_page && clut == last_clut &&
        sides == last_sides && last_teximage != 1 && texformat != 1 && texformat != 2 && texformat != 6)
        return true;
    uint32_t teximage = 0, pltt = last_pltt;
    if ((flags & DS3D_TEXTURED) && !texture_binding(page, clut, &teximage, &pltt)) {
        ++dropped;
        return false;
    }
    last_flags = flags; last_page = page; last_clut = clut; last_sides = sides;
    uint32_t format;
    if (flags & DS3D_SEMI) {
        /* Each translucent polygon its own ID, so overlapping ones blend. */
        semi_id = semi_id >= 62 ? 1 : semi_id + 1;
        format = sides | opacity << 16 | semi_id << 24;
    } else format = sides | 31u << 16;
    if (format != last_format) { GFX_POLY_FORMAT = format; last_format = format; }
    if (teximage != last_teximage) { GFX_TEX_FORMAT = teximage; last_teximage = teximage; }
    if (pltt != last_pltt) { GFX_PAL_FORMAT = pltt; last_pltt = pltt; }
    return true;
}

/* The ramp shares the sprite atlas, never a page of its own. */
static bool ui_space(unsigned bytes)
{
    if (ui_used + bytes <= ui_end) return true;
    /* Prefer unused slots, then rotate through older atlas regions. A slow
     * update can repeat the last picture, so protect both sets of texels. */
    unsigned occupied = pinned_slots | displayed_slots;
    for (unsigned j = 0; j < SLOTS; ++j) occupied |= slots[j].mask;
    if (feed_reserved) occupied |= FEED_BANK;
    /* Rotate within slots too. Restarting at byte zero every time keeps
     * evicting the same few explosion frames while older ones sit idle. */
    static unsigned cursor;
    for (unsigned i = 0; occupied == (1u << SLOTS) - 1 && i <= SLOTS; ++i) {
        const unsigned slot = (cursor / 32 + i) % SLOTS;
        if (slots[slot].key != UI_SLOT) continue;
        uint32_t available = ~(ui_live[slot] | ui_displayed[slot]);
        if (!i) available &= UINT32_MAX << (cursor % 32);
        while (available) {
            const unsigned first = __builtin_ctz(available);
            const uint32_t rest = ~available & (UINT32_MAX << first);
            const unsigned end = rest ? __builtin_ctz(rest) : 32;
            if ((end - first) * 1024 >= bytes) {
                const unsigned limit = first + ((bytes + 1023) >> 10);
                ui_evict(slot, first * 1024, limit * 1024);
                ui_slot = slot;
                ui_used = first * 1024;
                ui_end = limit * 1024;
                cursor = slot * 32 + limit;
                return true;
            }
            if (!rest) break;
            available &= UINT32_MAX << end;
        }
    }
    int i = reserve_slots(1, UI_SLOT);
    if (i < 0) return false;
    ui_slot = i;
    ui_used = 0;
    ui_end = SLOT_BYTES;
    gpu_ds_evict((uint16_t *)VRAM_A + i * SLOT_BYTES / 2, SLOT_BYTES / 2);
    return true;
}

/* The PS1 exposes the previous display as two 256-wide direct-colour
 * pages. DS polygons never draw into that backing store. Capture a real
 * scanout and keep a single reduced texture for both halves instead. */
static void feed_frame(void)
{
    const bool wanted = feed_requested;
    feed_requested = false;
    if (wanted && !feed_reserved) {
        /* Don't expel live pages again and again when a busy scene needs
         * the fourth bank. Leave two slots for masks, HUD and the feed. */
        unsigned pages = 0;
        for (unsigned i = 0; i < SLOTS; ++i)
            if (slots[i].key != UI_SLOT) pages |= slots[i].mask & displayed_slots;
        if (__builtin_popcount(pages) > FEED_FIRST - 2) return;
        evict_slots(FEED_BANK);
        gpu_ds_evict((uint16_t *)VRAM_D, 128 * 1024 / 2);
        feed_reserved = true;
    } else if (!wanted) {
        feed_release();
        feed_image = 0;
    }
}

static void feed_update(void)
{
    if (!feed_reserved || (displayed_slots & FEED_BANK) || (REG_DISPCAPCNT & DCAP_ENABLE)) return;
    if (feed_capturing) {
        if (!feed_image) {
            if (!ui_space(FEED_BYTES) || !feed_reserved) return;
            feed_image = (ui_slot * SLOT_BYTES + ui_used) / 8 | 3u << 20 | 3u << 23 | 7u << 26;
            ui_used += FEED_BYTES;
        }
        uint16_t *dst = (uint16_t *)VRAM_A + (feed_image & 65535) * 4;
        for (int y = 0; y < 64; ++y) {
            if (!(y & 7)) ds3d_texture_lcd(1);
            for (int x = 0; x < 64; ++x)
                *dst++ = VRAM_D[(y * 3 + 1) * 256 + x * 4 + 2] | 0x8000;
            if ((y & 7) == 7) ds3d_texture_lcd(0);
        }
    }
    vramSetBankD(VRAM_D_LCD);
    REG_DISPCAPCNT = DCAP_ENABLE | DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(DCAP_BANK_VRAM_D);
    feed_capturing = true;
}

static bool feed_bind(uint32_t *image)
{
    if (!feed_requested) {
        feed_requested = true;
        feed_update();
    }
    if (!feed_image) return false;
    *image = feed_image;
    ui_pin(feed_image, FEED_BYTES);
    pin_page((feed_image & 65535) * 8 / SLOT_BYTES);
    return true;
}

static inline bool display_page(unsigned page)
{
    /* Ignore the display buffer (bit 4) and its left/right half (bit 2). */
    return (page & (TRACK_IMAGE | 0x1ebu)) == 0x120;
}

static inline uint32_t model_uv(const Ds3dHwVertex *p, unsigned page, unsigned u, unsigned t)
{
    if (display_page(page)) return ((page & 4) << 7) + p->u * 2u + (p->v << 18);
    return (p->u - u) << 4 | (p->v - t) << 20;
}

static void alpha_texture(uint32_t image, uint32_t palette, unsigned opacity, unsigned sides)
{
    pin_page((image & 65535) * 8 / SLOT_BYTES);
    semi_id = semi_id >= 62 ? 1 : semi_id + 1;
    GFX_POLY_FORMAT = last_format = sides | opacity << 16 | semi_id << 24;
    if (image != last_teximage) GFX_TEX_FORMAT = last_teximage = image;
    if (palette != last_pltt) GFX_PAL_FORMAT = last_pltt = palette;
}

/* DS has no vertex alpha. Interpolate the light intensity as S instead,
 * sampling a white A5I3 ramp: a black corner must leave the road untouched. */
static bool ramp_state(void)
{
    if (!ramp_image) {
        if (!ui_space(32 * 8)) return false;
        const unsigned offset = ui_slot * SLOT_BYTES + ui_used;
        uint16_t *dst = (uint16_t *)((uint8_t *)VRAM_A + offset);
        ds3d_texture_lcd(1);
        for (unsigned i = 0; i < 32; i += 2) dst[i / 2] = i << 3 | (i + 1) << 11;
        ds3d_texture_lcd(0);
        ramp_image = (offset / 8) | 2u << 20 | 6u << 26;
        ui_used += 32 * 8;
    }
    ui_pin(ramp_image, 256);
    alpha_texture(ramp_image, PAL_BYTES / 16, 31, 0xc0);
    return true;
}

typedef struct { unsigned left, top, right, bottom; } UvBox;
static inline void uv_include(UvBox *box, unsigned x, unsigned y)
{
    if (x < box->left) box->left = x;
    if (x > box->right) box->right = x;
    if (y < box->top) box->top = y;
    if (y > box->bottom) box->bottom = y;
}

static __attribute__((noinline)) bool ui_upload(UiTexture *entry, unsigned key, unsigned rect,
                                                const Clut *palette, unsigned page, unsigned clut, unsigned blend)
{
    const unsigned left = rect & 255, top = (rect >> 8) & 255;
    const unsigned sx = (rect >> 16) & 15, sy = rect >> 20;
    const unsigned width = 8u << sx, height = 8u << sy;
    const unsigned cx = (clut & 63) * 16, cy = (clut >> 6) & 511;
    const uint16_t *colors = blend ? gpu_ds_vram_row(cx, cy) + (cx & 63) : NULL;
    uint8_t lut[16];
    unsigned levels = 0;
    for (unsigned i = 0; i < 16; ++i) {
        unsigned alpha = (palette->clear & (1u << i)) ? 0 : 7;
        if (blend == 1) {
            alpha = (peak_channel(colors[i]) * 7 + 15) / 31;
        } else if (blend == 2) {
            const unsigned c = colors[i];
            const unsigned luma = (c & 31) + ((c >> 5) & 31) + ((c >> 10) & 31);
            alpha = luma > 42 ? 7 : (luma + 3) / 6;
            if (alpha) levels |= 1u << alpha;
        }
        lut[i] = i | alpha << 5;
    }
    /* Ship shadows have a single nonzero coverage. Store only the stencil
     * in a 2-bit texture and apply its alpha to the polygon. This leaves
     * 36 KiB free for impacts with three shadow palettes on screen. */
    const bool stencil = levels && !(levels & (levels - 1));
    const unsigned bytes = width * height >> (stencil ? 2 : 0);
    if (!ui_space(bytes)) return false;
    const unsigned offset = ui_slot * SLOT_BYTES + ui_used;
    ui_used += bytes;
    uint16_t *dst = (uint16_t *)((uint8_t *)VRAM_A + offset);
    const unsigned x = (page & 15) * 64, y = (page & 16) * 16;
    /* Expand four aligned indices at once. Large explosion frames otherwise
     * spend multiple LCDC windows decoding the same 64x64 source. */
    uint16_t pairs[256];
    const bool packed = !stencil && !(left & 3) && bytes >= 1024;
    if (packed)
        for (unsigned i = 0; i < 256; ++i) pairs[i] = lut[i & 15] | lut[i >> 4] << 8;
    for (unsigned row = 0; row < height; ++row) {
        if (!(row & 1)) ds3d_texture_lcd(1);
        const uint16_t *src = gpu_ds_mapped_row(x, y + ((top + row) & 255));
        if (stencil) {
            for (unsigned col = 0; col < width; col += 8) {
                unsigned bits = 0;
                for (unsigned i = 0; i < 8; ++i) {
                    const unsigned x = (left + col + i) & 255;
                    const unsigned index = (src[x / 4] >> (4 * (x & 3))) & 15;
                    bits |= (lut[index] >= 32) << (2 * i);
                }
                *dst++ = bits;
            }
        } else if (packed) {
            for (unsigned col = 0; col < width; col += 4) {
                const unsigned word = src[((left + col) & 255) / 4];
                *dst++ = pairs[word & 255];
                *dst++ = pairs[word >> 8];
            }
        } else for (unsigned col = 0; col < width; col += 2) {
            const unsigned a = (left + col) & 255, b = (a + 1) & 255;
            const unsigned lo = (src[a / 4] >> (4 * (a & 3))) & 15;
            const unsigned hi = (src[b / 4] >> (4 * (b & 3))) & 15;
            *dst++ = lut[lo] | lut[hi] << 8;
        }
        if (row & 1) ds3d_texture_lcd(0);
    }
    ui_pages |= 1u << (page & 31) | 1u << (cx / 64 + (cy / 256) * 16);
    const unsigned format = stencil ? (2u << 26) | (1u << 29) : 1u << 26;
    const unsigned a = stencil ? __builtin_ctz(levels) : 7;
    *entry = (UiTexture){key, rect, (offset / 8) | sx << 20 | sy << 23 | format, bytes, (a << 2) | (a >> 1)};
    return true;
}

/* Return the polygon coverage (zero on failure). A3I5 provides its own
 * per-texel coverage; a binary stencil uses a constant polygon alpha. */
ITCM_CODE static unsigned ui_binding(const UvBox *box, unsigned page, unsigned clut, unsigned blend,
                                     uint32_t *image, uint32_t *pltt)
{
    const unsigned left = box->left, top = box->top, right = box->right, bottom = box->bottom;
    if (right - left > 256 || bottom - top > 256) return 0;
    /* DS dimensions are 8 << exponent; a 32 KiB slot holds 8*8 << 9. */
    const unsigned sx = right - left <= 8 ? 0 : 29 - __builtin_clz(right - left - 1);
    const unsigned sy = bottom - top <= 8 ? 0 : 29 - __builtin_clz(bottom - top - 1);
    if (sx + sy > 9) return 0;
    const Clut *palette = clut_find(clut, blend == 1 ? CLUT_LIGHT : CLUT_4);
    if (!palette) return 0;
    /* Late frames of a fading burst can round entirely to zero in A3I5.
     * Report a successful, empty binding, not a fallback to the PS1 page. */
    if (blend == 1 && palette->clear == 0xffff) {
        *image = *pltt = 0;
        return 31;
    }
    /* Ordinary palettes sharing a transparency mask can share the texels.
     * The light and dark variants also bake colour intensity into alpha. */
    const unsigned key = 0x80000000u | (blend ? clut : palette->clear) |
                         (page & 31) << 16 | blend << 21;
    const unsigned rect = left | top << 8 | sx << 16 | sy << 20;
    unsigned h = ((key * 2654435761u) ^ (rect * 40503u)) >> 24;
    unsigned free_entry = UI_HASH;
    for (unsigned probes = 0; probes < UI_HASH; ++probes) {
        if (ui[h].key == key && ui[h].rect == rect) break;
        if (ui[h].key <= UI_DELETED && free_entry == UI_HASH) free_entry = h;
        if (!ui[h].key) break;
        h = (h + 1) & (UI_HASH - 1);
    }
    if (ui[h].key != key || ui[h].rect != rect) {
        /* If the table is full, replace just the lookup, not live texels. */
        if (free_entry != UI_HASH) h = free_entry;
        if (!ui_upload(&ui[h], key, rect, palette, page, clut, blend)) return 0;
    }
    *image = ui[h].image;
    ui_pin(*image, ui[h].bytes);
    /* Subtractive stencils modulate with black, so any palette suffices. */
    *pltt = (*image >> 26 & 7) == 2 ? 0 : palette->off16;
    return ui[h].coverage;
}

/* Use intensity as coverage for additive model effects. Shells share a
 * narrow animated strip; force wall panels use wider, overlapping bands. */
static bool model_mask(const Ds3dHwVertex *v, int count, unsigned flags, unsigned page, unsigned clut,
                       uint32_t *image, uint32_t *pltt, unsigned *u, unsigned *t)
{
    if ((flags & (DS3D_TEXTURED | DS3D_SEMI | DS3D_RAW)) != (DS3D_TEXTURED | DS3D_SEMI) ||
        (page & 0x1e0) != 0x20) return false;
    UvBox box = {255, 255, 0, 0};
    for (int i = 0; i < count; ++i) uv_include(&box, v[i].u, v[i].v);
    if ((box.left >> 3) == (box.right >> 3) && (box.top >> 7) == (box.bottom >> 7)) {
        box.left &= ~7u;
        box.top &= ~127u;
        box.right = box.left + 8;
        box.bottom = box.top + 128;
    } else {
        if (box.right - box.left >= 64 || box.bottom - box.top >= 64) return false;
        /* Keep sliding UVs within one shared tile instead of uploading
         * every small shift of the same band as a new image. */
        if (box.right - (box.left & ~31u) < 64) box.left &= ~31u;
        if (box.bottom - (box.top & ~31u) < 64) box.top &= ~31u;
    }
    if (!ui_binding(&box, page, clut, 1, image, pltt)) return false;
    *u = box.left;
    *t = box.top;
    return true;
}

/* A constant-alpha primitive uses its brightest vertex as the denominator.
 * An alpha ramp can instead preserve the hue at each lit vertex. */
static inline unsigned brightest(unsigned r, unsigned g, unsigned b)
{
    unsigned peak = r > g ? r : g;
    return peak > b ? peak : b;
}

static inline uint32_t light_colour(unsigned r, unsigned g, unsigned b, unsigned scale)
{
    r = (r * scale + 2048) >> 12;
    g = (g * scale + 2048) >> 12;
    b = (b * scale + 2048) >> 12;
    return r | g << 5 | b << 10;
}

/* Repeated by the vertices of every light, with only 255 possible divisors. */
static uint32_t light_scale[256];

/* Model jobs carry no GP0 page for untextured exhaust ribbons. They use
 * the game's default additive draw mode. Textured faces have their own ABR.
 * Keep model textures in their original pages so lists remain relocatable. */
static unsigned model_light(const Ds3dHwVertex *v, int count, unsigned flags, unsigned page, uint32_t rgb[4])
{
    const bool textured = flags & DS3D_TEXTURED;
    const unsigned blend = textured ? (page >> 5) & 3 : !!(flags & DS3D_GOURAUD);
    const int n = flags & DS3D_GOURAUD ? count : 1;
    if (textured && (flags & DS3D_RAW)) {
        for (int i = 0; i < n; ++i) rgb[i] = blend == 2 ? 0 : 0x7fff;
        return blend == 3 ? 4 : 15;
    }
    if (!blend) {
        for (int i = 0; i < n; ++i) rgb[i] = colour15(v[i].r, v[i].g, v[i].b, textured);
        return 15;
    }
    unsigned peak = 0;
    for (int i = 0; i < n; ++i) {
        unsigned value = brightest(v[i].r, v[i].g, v[i].b);
        if (value > peak) peak = value;
    }
    /* Zero intensity is a no-op, not DS alpha zero (wireframe).
     * Keep lit faces translucent so the opaque pass doesn't write Z. */
    const unsigned alpha = peak >> (blend == 3 ? 5 : 3);
    if (!alpha) return 0;
    const unsigned scale = blend == 2 ? 0 : light_scale[peak];
    for (int i = 0; i < n; ++i) rgb[i] = light_colour(v[i].r, v[i].g, v[i].b, scale);
    return alpha == 31 ? 30 : alpha;
}

static inline int sx11(uint32_t w) { return (int)((w & 0x7FF) ^ 0x400) - 0x400; }

/* Keep the packet path direct: XY and UV are always words 1 and 2 of
 * each stride, even on a Gouraud packet whose first colour is the opcode. */
static inline uint32_t poly_rgb(const Ds3dVertex *v, const uint32_t *w, int stride, unsigned i)
{
    if (w) return w[i * stride];
    return v[i].r | (uint32_t)v[i].g << 8 | (uint32_t)v[i].b << 16;
}

static inline __attribute__((always_inline)) void draw_poly(const Ds3dVertex *v, const uint32_t *w, int ox, int oy,
                                                          int count, unsigned flags, unsigned page, unsigned clut)
{
    if (poly_n >= MAX_POLYS) { ++dropped; return; }
    const bool textured = flags & DS3D_TEXTURED, white = textured && (flags & DS3D_RAW);
    const bool gouraud = (flags & DS3D_GOURAUD) && !white;
    const int stride = 1 + textured + !!(flags & DS3D_GOURAUD);
    const unsigned blend = flags & DS3D_SEMI ? (page >> 5) & 3 : 0;
    const int n = gouraud ? count : 1;
    unsigned peak = 0, hot = 0, alpha = 15, scale = 0;
    unsigned intensity[4];
    if (blend) {
        for (int i = 0; i < n; ++i) {
            const uint32_t c = poly_rgb(v, w, stride, i);
            intensity[i] = white ? 128 : brightest(c & 255, c >> 8 & 255, c >> 16 & 255);
            if (intensity[i] > peak) { peak = intensity[i]; hot = c; }
        }
        alpha = peak >> (blend == 3 ? 5 : 3);
        if (!alpha && (!textured || !peak)) return;
        if (alpha == 31 && blend != 2) alpha = 30;
        if (blend != 2) scale = light_scale[peak];
    }
    swap_wait();
    gx_sync();
    STAT_START(t0);
    projection();
    unsigned u = 0, t = 0;
    bool masked = false;
    const bool sprite = w && count == 4 && !(flags & DS3D_GOURAUD);
    if ((blend || sprite) && textured && !(page & 0x180)) {
        UvBox box = {255, 255, 0, 0};
        for (int i = 0; i < count; ++i) {
            if (w) {
                const uint32_t uv = w[2 + i * stride];
                uv_include(&box, uv & 255, uv >> 8 & 255);
            } else uv_include(&box, v[i].u, v[i].v);
        }
        /* The texture already encodes light/dark coverage, so 128 is
         * unity here. A quarter-add uses the same cached light texels. */
        unsigned opacity = blend ? peak >> (blend == 3 ? 4 : 2) : (flags & DS3D_SEMI ? 15 : 31);
        if (!opacity) return;
        if (opacity > 31) opacity = 31;
        uint32_t image, pltt;
        const unsigned coverage = ui_binding(&box, page, clut, blend == 3 ? 1 : blend, &image, &pltt);
        masked = coverage != 0;
        if (masked) {
            if (!image) return;
            opacity = ((opacity + 1) * (coverage + 1) - 1) >> 5;
            if (!opacity) return;
            alpha_texture(image, pltt, opacity, 0xc0);
            u = box.left;
            t = box.top;
        }
    }
    const bool ramp = blend && !textured && gouraud && ramp_state();
    if (!masked && !ramp && (!alpha || !state(flags, page, clut, 0xC0u, alpha))) return;
    ++poly_n;
    GFX_BEGIN = count == 4 ? GL_QUADS : GL_TRIANGLES;
    static const uint8_t order[4] = {0, 1, 3, 2};
    depth_2d -= 2;
    if (depth_2d < -32760) depth_2d = -32760;
    const uint32_t z = (uint32_t)depth_2d & 0xFFFF;
    for (int k = 0; k < count; ++k) {
        const int i = count == 4 ? order[k] : k;
        if (!k || gouraud) {
            uint32_t c = poly_rgb(v, w, stride, i);
            unsigned gain = scale;
            if (ramp) {
                const unsigned value = intensity[i];
                if (!value) c = hot;
                else if (blend != 2) gain = light_scale[value];
                /* S is in sixteenths of a texel; 256 intensity levels
                 * span 32 texels (eight for quarter-add). */
                GFX_TEX_COORD = blend == 3 ? value >> 1 : value << 1;
            }
            const unsigned r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255;
            if (white && blend != 2) GFX_COLOR = 0x7fff;
            else if (blend) GFX_COLOR = light_colour(r, g, b, gain);
            else GFX_COLOR = colour15(r, g, b, textured);
        }
        uint32_t pos;
        if (w) {
            const uint32_t xy = w[1 + i * stride];
            if (textured) {
                const uint32_t uv = w[2 + i * stride];
                GFX_TEX_COORD = ((uv & 255) - u) << 4 | (((uv >> 8) & 255) - t) << 20;
            }
            pos = xy_of(sx11(xy) + ox, sx11(xy >> 16) + oy);
        } else {
            if (textured) GFX_TEX_COORD = (v[i].u - u) << 4 | (v[i].v - t) << 20;
            pos = xy_of(v[i].x, v[i].y);
        }
        if (k == 0) { GFX_VERTEX16 = pos; GFX_VERTEX16 = z; }
        else GFX_VERTEX_XY = pos;
    }
    STAT_ADD(ds3d_t_2d, t0);
}

void ds3d_poly(const Ds3dVertex *v, int count, unsigned flags, unsigned page, unsigned clut)
{
    draw_poly(v, NULL, 0, 0, count, flags, page, clut);
}

/* GP0 coordinates wrap at 11 bits. A near-camera sprite can then span
 * the screen. Apply the PS1 span limit before clipping, per triangle. */
static inline bool valid_edge(uint32_t a, uint32_t b)
{
    return abs(sx11(a) - sx11(b)) <= 1023 &&
           abs(sx11(a >> 16) - sx11(b >> 16)) <= 511;
}

ITCM_CODE void ds3d_gp0_poly(const uint32_t *w, int ox, int oy, unsigned page)
{
    const unsigned cmd = w[0] >> 24;
    const unsigned flags = (cmd & 4 ? DS3D_TEXTURED : 0) | (cmd & 0x10 ? DS3D_GOURAUD : 0) |
                           (cmd & 2 ? DS3D_SEMI : 0) | (cmd & 1 ? DS3D_RAW : 0);
    const unsigned stride = 1 + !!(cmd & 4) + !!(cmd & 0x10);
    const unsigned clut = cmd & 4 ? w[2] >> 16 : 0;
    const uint32_t a = w[1], b = w[1 + stride], c = w[1 + 2 * stride];
    if (!valid_edge(b, c)) return;
    const bool first = valid_edge(a, b) && valid_edge(a, c);
    int count = 3;
    uint32_t tail[7];
    if (cmd & 8) {
        const uint32_t d = w[1 + 3 * stride];
        if (valid_edge(b, d) && valid_edge(c, d)) {
            if (first) count = 4;
            else {
                /* Vertices 1,2,3 have the same coverage as 1,3,2.
                 * Flat packets have no colour word before vertex 1. */
                if (cmd & 0x10) w += stride;
                else {
                    tail[0] = w[0];
                    memcpy(tail + 1, w + stride + 1, 3 * stride * sizeof *w);
                    w = tail;
                }
            }
        } else if (!first) return;
    } else if (!first) return;
    draw_poly(NULL, w, ox, oy, count, flags, page, clut);
}

void ds3d_line(int x0, int y0, int x1, int y1, int r0, int g0, int b0, int r1, int g1, int b1, int semi)
{
    /* The DS draws a triangle with two equal vertices as a line. */
    Ds3dVertex v[3] = {{x0, y0, 0, 0, r0, g0, b0}, {x1, y1, 0, 0, r1, g1, b1}, {x1, y1, 0, 0, r1, g1, b1}};
    /* Bit 0 enables blending; the next two bits carry GP0's current ABR. */
    ds3d_poly(v, 3, DS3D_GOURAUD | (semi ? DS3D_SEMI : 0), (unsigned)(semi >> 1) << 5, 0);
}

void ds3d_fill(int x, int y, int w, int h, int r, int g, int b)
{
    if (x <= area_x0 && y <= area_y0 && x + w >= area_x0 + area_w && y + h >= area_y0 + area_h) {
        GFX_CLEAR_COLOR = colour15(r, g, b, false) | 31u << 16 | 63u << 24;
        return;
    }
    Ds3dVertex v[4] = {{x, y, 0, 0, r, g, b}, {x + w, y, 0, 0, r, g, b},
                       {x, y + h, 0, 0, r, g, b}, {x + w, y + h, 0, 0, r, g, b}};
    ds3d_poly(v, 4, 0, 0, 0);
}

/* ---- hardware geometry --------------------------------------------------- */

/* The perspective part, kept while the view parameters stay the same. */
static int32_t persp_a, persp_b, persp_cx, persp_cy;
ITCM_CODE static void perspective(int32_t h, int32_t ofx, int32_t ofy)
{
    if (proj_key[5] && proj_key[0] == area_w && proj_key[1] == area_h && proj_key[2] == h &&
        proj_key[3] == ofx + (off_x - area_x0) * 65536 && proj_key[4] == ofy + (off_y - area_y0) * 65536)
        return;
    proj_key[5] = 1;
    proj_key[0] = area_w; proj_key[1] = area_h; proj_key[2] = h;
    proj_key[3] = ofx + (off_x - area_x0) * 65536;
    proj_key[4] = ofy + (off_y - area_y0) * 65536;
    /* Screen x = OFX + H X / Z, after the drawing offset, across the area. */
    persp_cx = (int32_t)(((int64_t)proj_key[3] * 2 * 4096 / area_w) >> 16) - 4096;
    persp_cy = 4096 - (int32_t)(((int64_t)proj_key[4] * 2 * 4096 / area_h) >> 16);
    persp_a = h * 8192 / area_w;
    persp_b = -h * 8192 / area_h;
#ifndef DS3D_CPU_PROJ
    ++persp_ver;
#endif
}

/* Compose the camera before applying a list's origin. Rounding a local
 * translation in view space and then projecting it makes neighbouring
 * lists disagree by a pixel. In clip space, moving the origin by 8192
 * world steps adds exactly one matrix row, cancelled by the local vertex. */
static void load_clip(const int16_t rt[3][3], const int32_t t[3], const int32_t *delta)
{
    int64_t shift[4] = {0};
    for (int i = 0; i < 3; ++i) {
        const int32_t x = rt[0][i], y = rt[1][i], z = rt[2][i];
        const int32_t row[4] = {
            (int32_t)(((int64_t)x * persp_a + (int64_t)z * persp_cx) >> 12),
            (int32_t)(((int64_t)y * persp_b + (int64_t)z * persp_cy) >> 12),
            (int32_t)(((int64_t)z * PERSP_A) >> 12), z
        };
        for (unsigned k = 0; k < 4; ++k) {
            MATRIX_LOAD4x4 = row[k];
            if (delta) shift[k] += (int64_t)delta[i] * row[k];
        }
    }
    const int64_t x = t[0], y = t[1], z = t[2];
    MATRIX_LOAD4x4 = (int32_t)(((x * persp_a + z * persp_cx) >> 12) + (shift[0] >> 13));
    MATRIX_LOAD4x4 = (int32_t)(((y * persp_b + z * persp_cy) >> 12) + (shift[1] >> 13));
    MATRIX_LOAD4x4 = (int32_t)((z * PERSP_A >> 12) + PERSP_B + (shift[2] >> 13));
    MATRIX_LOAD4x4 = (int32_t)(z + (shift[3] >> 13));
}

void ds3d_world_begin(const TrackView *view, const int32_t origin[3])
{
    if (view->zsf4 > 0) zsf4 = view->zsf4;
    gx_sync();
    perspective(view->h, view->ofx, view->ofy);
    proj_identity();
    proj_kind = 2;
    int32_t delta[3];
    for (unsigned i = 0; i < 3; ++i)
        delta[i] = (int32_t)((uint32_t)origin[i] + (uint32_t)view->translation[i]);
    load_clip(view->rt, view->t, delta);
}

ITCM_CODE void ds3d_hw_begin(const int16_t rt[3][3], const int32_t t[3], int32_t h, int32_t ofx, int32_t ofy, int32_t z4)
{
    if (z4 > 0) zsf4 = z4;
    gx_sync();
    perspective(h, ofx, ofy);
    proj_kind = 2;
#ifndef DS3D_CPU_PROJ
    if (!hw_proj || hw_proj_ver != persp_ver) {
        hw_proj = 1; hw_proj_ver = persp_ver;
        MATRIX_CONTROL = GL_PROJECTION;
        const int32_t m[16] = {persp_a, 0, 0, 0, 0, persp_b, 0, 0, persp_cx, persp_cy, PERSP_A, 4096, 0, 0, PERSP_B, 0};
        for (int i = 0; i < 16; ++i) MATRIX_LOAD4x4 = m[i];
        MATRIX_CONTROL = GL_MODELVIEW;
    }
    /* The pose, v * M: row i holds column i of the GTE's rows. */
    for (int i = 0; i < 3; ++i) {
        MATRIX_LOAD4x3 = rt[0][i];
        MATRIX_LOAD4x3 = rt[1][i];
        MATRIX_LOAD4x3 = rt[2][i];
    }
    MATRIX_LOAD4x3 = t[0];
    MATRIX_LOAD4x3 = t[1];
    MATRIX_LOAD4x3 = t[2];
#else
    load_clip(rt, t, NULL);
#endif
}

/* The sky: as ds3d_hw_begin, but each vertex's depth is put just inside the
 * far plane (clip z = 4094/4096 of w), so it is behind everything drawn, as
 * its place at the end of the ordering table had it on the PS1. */
void ds3d_sky_begin(const int16_t rt[3][3], const int32_t t[3], int32_t h, int32_t ofx, int32_t ofy, int32_t layer)
{
    gx_sync();
    perspective(h, ofx, ofy);
    proj_identity();
    proj_kind = 2;
    /* Later layers a little nearer, so each covers the one drawn before it. */
    const int32_t FARTHEST = 4094 - 2 * layer;
    for (int i = 0; i < 3; ++i) {
        const int32_t x = rt[0][i], y = rt[1][i], z = rt[2][i];
        MATRIX_LOAD4x4 = (int32_t)(((int64_t)x * persp_a + (int64_t)z * persp_cx) >> 12);
        MATRIX_LOAD4x4 = (int32_t)(((int64_t)y * persp_b + (int64_t)z * persp_cy) >> 12);
        MATRIX_LOAD4x4 = (int32_t)(((int64_t)z * FARTHEST) >> 12);
        MATRIX_LOAD4x4 = z;
    }
    const int64_t x = t[0], y = t[1], z = t[2];
    MATRIX_LOAD4x4 = (int32_t)((x * persp_a + z * persp_cx) >> 12);
    MATRIX_LOAD4x4 = (int32_t)((y * persp_b + z * persp_cy) >> 12);
    MATRIX_LOAD4x4 = (int32_t)(z * FARTHEST >> 12);
    MATRIX_LOAD4x4 = (int32_t)z;
}

/* The sky's gouraud grid in one run of quads: 25 rows of 7, row r coloured
 * with colour rows (r + cell) and the next. vertices: 26 rows of 10 SVECTORs
 * (x, y, z, pad); colours: 64 rows of 8 words (r, g, b, code). Only opaque
 * grids come here. */
void ds3d_sky_grid(const int16_t *vertices, const uint32_t *colours, int cell)
{
    static uint32_t xy[26][8], z[26][8];
    for (int r = 0; r < 26; ++r)
        for (int c = 0; c < 8; ++c) {
            const int16_t *p = vertices + (r * 10 + c) * 4;
            xy[r][c] = (uint16_t)p[0] | (uint32_t)(uint16_t)p[1] << 16;
            z[r][c] = (uint16_t)p[2];
        }
    uint32_t rgb[26][8];
    for (int r = 0; r < 26; ++r)
        for (int c = 0; c < 8; ++c) {
            const uint32_t w = colours[((r + cell) & 63) * 8 + c];
            rgb[r][c] = colour15(w & 0xFF, (w >> 8) & 0xFF, (w >> 16) & 0xFF, false);
        }
    state(DS3D_GOURAUD, 0, 0, 0xC0u, 31);
    GFX_BEGIN = GL_QUADS;
    for (int r = 0; r < 25; ++r)
        for (int c = 0; c < 7; ++c) {
            /* PS1 corner order 0, 1, 3, 2 around the quad. */
            GFX_COLOR = rgb[r][c];         GFX_VERTEX16 = xy[r][c];         GFX_VERTEX16 = z[r][c];
            GFX_COLOR = rgb[r][c + 1];     GFX_VERTEX16 = xy[r][c + 1];     GFX_VERTEX16 = z[r][c + 1];
            GFX_COLOR = rgb[r + 1][c + 1]; GFX_VERTEX16 = xy[r + 1][c + 1]; GFX_VERTEX16 = z[r + 1][c + 1];
            GFX_COLOR = rgb[r + 1][c];     GFX_VERTEX16 = xy[r + 1][c];     GFX_VERTEX16 = z[r + 1][c];
        }
    hw_faces += 25 * 7;
}

/* ---- display lists ------------------------------------------------------- */

/* A model's faces as packed geometry commands, built the first time it is
 * drawn and then sent to the geometry FIFO by DMA, without the CPU reading a
 * face. A list is kept while its records and vertices read the same and no
 * texture page or palette it names has moved. */
#ifndef DS3D_LIST_POOL_KIB
#define DS3D_LIST_POOL_KIB 256
#endif
enum { LIST_POOL = DS3D_LIST_POOL_KIB * 1024, LIST_HASH = 512, LIST_PAGES = 8 };
typedef struct List {
    const void *records, *vertices;
    uint32_t variant, gen, sum, rec_len, vtx_len, count, faces, used;
    uint32_t cap; /* words its place in the pool holds, patch data included */
    uint32_t *words;
    uint32_t *patch; /* per face: its colour, then where its colours are */
    uint16_t pfaces, pper;
    int8_t pages[LIST_PAGES];
    uint8_t npages, ok, uses_palette;
} List;
/* Colours that change while the faces stay: kept apart so a list is patched
 * in place rather than built again (track pads that pulse, for example). */
static const uint8_t *pc_first;
static uint32_t pc_stride, pc_faces, pc_n, rec_pc; /* rec_pc: faces of the list being built */
enum { PC_MAX = 4096 };
static uint16_t pc_off[PC_MAX];

void ds3d_list_colours(const uint8_t *first, uint32_t stride, uint32_t faces)
{
    pc_first = first; pc_stride = stride; pc_faces = faces;
}
static List lists[LIST_HASH];
static uint32_t *list_pool, list_used; /* words */
unsigned ds3d_list_patched, ds3d_list_stale0, ds3d_list_hits, ds3d_list_builds, ds3d_list_stale, ds3d_list_words, ds3d_list_gen, ds3d_list_collide, ds3d_list_bad, ds3d_list_resets;
static bool recording;
static List *rec_list;
static uint32_t *rec_w, *rec_cmd, rec_gen;
static uint32_t *rec_old_words, rec_old_cap; /* the slot's place in the pool, for its new list */
static int rec_slot;
static uint32_t rec_format, rec_teximage, rec_pltt;
static unsigned rec_semi;
static int rec_corners;

static void list_send(const struct List *l);
#define list_sum ds3d_sum
void ds3d_hw_face(const Ds3dHwVertex *v, int count, unsigned flags, unsigned page, unsigned clut);
ITCM_CODE uint32_t ds3d_sum(const void *p, uint32_t bytes)
{
    const uint32_t *w = p;
    uint32_t a = 0, b = 0;
    for (uint32_t n = bytes / 16; n; --n) {
        const uint32_t x0 = w[0], x1 = w[1], x2 = w[2], x3 = w[3];
        w += 4;
        a += x0; b += a; a += x1; b += a; a += x2; b += a; a += x3; b += a;
    }
    bytes &= 15;
    for (uint32_t n = bytes / 4; n; --n) { a += *w++; b += a; }
    const uint8_t *c = (const uint8_t *)w;
    for (uint32_t n = bytes & 3; n; --n) { a += *c++; b += a; }
    return a ^ (b << 1);
}

/* Probe compact tags first. On a hit, read only the matching list,
 * not the ages of unrelated models. */
static const void *list_tags[LIST_HASH] __attribute__((aligned(32)));
ITCM_CODE static List *list_slot(const void *records, uint32_t variant)
{
    const uint32_t hash = (uint32_t)(uintptr_t)records * 2654435761u ^ variant * 2246822519u;
    const unsigned h = (hash >> 27) * 16;
    const void **tags = &list_tags[h];
    List *set = &lists[h], *old = set;
    for (int k = 0; k < 16; ++k)
        if (tags[k] == records && set[k].variant == variant) return &set[k];
    for (int k = 1; k < 16; ++k)
        if (set[k].used < old->used) old = &set[k];
    return old;
}

ITCM_CODE static inline void rec_cmd_id(uint32_t id)
{
    if (rec_slot == 4) { rec_cmd = rec_w++; *rec_cmd = 0; rec_slot = 0; }
    *rec_cmd |= id << (8 * rec_slot++);
}
#define REC1(id, p) do { rec_cmd_id(id); *rec_w++ = (p); } while (0)

/* Most frames send cached lists. Keep ITCM for their playback and for
 * the GP0 lights and HUD packets, which run every frame. */
static __attribute__((noinline)) void rec_face(const Ds3dHwVertex *v, int count, unsigned flags, unsigned page, unsigned clut)
{
    if ((uint32_t)(rec_w - list_pool) + 32 > LIST_POOL / 4) {
        /* Out of room: send what is recorded and draw the rest directly. */
        rec_list->ok = 0; recording = false;
        rec_list->count = (uint32_t)(rec_w - rec_list->words);
        if (rec_list->count) { DC_FlushRange(rec_list->words, rec_list->count * 4); list_send(rec_list); gx_sync(); }
        ds3d_hw_face(v, count, flags, page, clut);
        return;
    }
    uint32_t teximage = 0, pltt = rec_pltt;
    unsigned u = 0, t = 0;
    const bool masked = model_mask(v, count, flags, page, clut, &teximage, &pltt, &u, &t);
    if (flags & DS3D_TEXTURED) {
        if (display_page(page)) {
            rec_list->ok = 0;
            if (!feed_bind(&teximage)) { --hw_faces; return; }
        } else if (masked) {
            /* Atlas entries are reclaimed independently of the page cache. */
            rec_list->ok = 0;
            if (!teximage) { --hw_faces; return; }
            pin_page((teximage & 65535) * 8 / SLOT_BYTES);
        } else if (!texture_binding(page, clut, &teximage, &pltt)) {
            rec_list->ok = 0;
            ++dropped;
            --hw_faces;
            return;
        }
        if (((page >> 7) & 3) < 2) rec_list->uses_palette = 1;
        const int8_t s = (int8_t)((teximage & 0xFFFFu) * 8 / SLOT_BYTES);
        int k = 0;
        while (k < rec_list->npages && rec_list->pages[k] != s) ++k;
        if (k == rec_list->npages) {
            if (k == LIST_PAGES) rec_list->ok = 0;
            else rec_list->pages[rec_list->npages++] = s;
        }
    }
    const uint32_t sides = (flags & DS3D_CULL) ? 0x40u : 0xC0u;
    uint32_t format;
    uint32_t light[4];
    if (flags & DS3D_SEMI) {
        unsigned alpha = model_light(v, count, flags, page, light);
        if (masked) alpha = alpha < 16 ? alpha * 2 : 30;
        if (!alpha) { --hw_faces; return; }
        rec_semi = rec_semi >= 62 ? 1 : rec_semi + 1;
        format = sides | alpha << 16 | rec_semi << 24;
    } else format = sides | 31u << 16;
    /* Keep each BEGIN run on a single material, as in the immediate path. */
    bool strip = false;
#ifdef DS_TRACK_STRIPS
    strip = (page & TRACK_IMAGE) != 0;
#endif
    const bool begin = format != rec_format || count != rec_corners ||
                       teximage != rec_teximage || pltt != rec_pltt;
    if (format != rec_format) { REC1(0x29, format); rec_format = format; }
    if (teximage != rec_teximage) { REC1(0x2A, teximage); rec_teximage = teximage; }
    if (pltt != rec_pltt) { REC1(0x2B, pltt); rec_pltt = pltt; }
    /* Restart each strip; consecutive faces must not generate joining triangles. */
    if (strip || begin) {
        REC1(0x40, strip ? GL_TRIANGLE_STRIP : count == 4 ? GL_QUADS : GL_TRIANGLES);
        rec_corners = strip ? 0 : count;
    }
    static const uint8_t order[4] = {0, 1, 3, 2};
    const bool textured = flags & DS3D_TEXTURED, gouraud = flags & DS3D_GOURAUD;
    if (!gouraud) {
        REC1(0x20, flags & DS3D_SEMI ? light[0] : colour15(v[0].r, v[0].g, v[0].b, textured));
        if (rec_pc) {
            const uint32_t at = (uint32_t)(rec_w - 1 - rec_list->words);
            if (pc_n < PC_MAX && at < 65536) pc_off[pc_n++] = (uint16_t)at;
            else pc_n = PC_MAX + 1;
        }
    }
    for (int k = 0; k < count; ++k) {
        const int i = count == 4 && !strip ? order[k] : k;
        const Ds3dHwVertex *p = &v[i];
        if (gouraud) REC1(0x20, flags & DS3D_SEMI ? light[i] : colour15(p->r, p->g, p->b, textured));
        if (textured) REC1(0x22, model_uv(p, page, u, t));
        /* VTX_DIFF is exact in the same 1/4096 units as VTX_16. Keep an
         * absolute first vertex so every face stands on its own. */
        if (k) {
            const Ds3dHwVertex *prev = &v[count == 4 && !strip ? order[k - 1] : k - 1];
            const uint32_t dx = p->x - prev->x, dy = p->y - prev->y, dz = p->z - prev->z;
            if (((dx + 512) | (dy + 512) | (dz + 512)) < 1024) {
                REC1(0x28, (dx & 1023) | ((dy & 1023) << 10) | ((dz & 1023) << 20));
                continue;
            }
        }
        rec_cmd_id(0x23);
        *rec_w++ = (uint16_t)p->x | (uint32_t)(uint16_t)p->y << 16;
        *rec_w++ = (uint16_t)p->z;
    }
}

ITCM_CODE static void list_send(const struct List *l)
{
#ifdef DS3D_NOSEND
    return;
#endif
    gx_sync();
#ifdef DS3D_CPU_FIFO
    /* Hardware diagnostic: send the identical packed stream without DMA.
     * FIFO writes stall the ARM9 when the geometry FIFO fills. */
    for (unsigned i = 0; i < l->count; ++i) GFX_FIFO = l->words[i];
#else
    while (DMA_CR(1) & DMA_BUSY || DMA_CR(2) & DMA_BUSY || DMA_CR(3) & DMA_BUSY) {}
    DMA_SRC(0) = (uint32_t)(uintptr_t)l->words;
    DMA_DEST(0) = (uint32_t)(uintptr_t)&GFX_FIFO;
    DMA_CR(0) = DMA_FIFO | l->count;
#endif
    /* The CPU's own state no longer matches what the list left. */
    last_teximage = 1; last_format = ~0u; last_pltt = ~0u;
}

ITCM_CODE bool ds3d_list_call(const void *records, const void *vertices, uint32_t vtx_len, uint32_t vsum, uint32_t variant)
{
    rec_list = NULL;
    const uint32_t want = pc_faces;
    pc_faces = rec_pc = 0;
    if (!list_pool) {
        static uint32_t pool[LIST_POOL / 4] __attribute__((aligned(32)));
        list_pool = pool;
    }
    List *l = list_slot(records, variant);
    l->used = frame_no + 1;
    if (l->ok && l->records == records && l->vertices == vertices && l->variant == variant &&
        l->vtx_len == vtx_len && l->gen == tex_gen) {
        if ((l->rec_len ? list_sum(records, l->rec_len) : 0) + vsum == l->sum) {
            if (l->pfaces && want == l->pfaces) {
                bool dirty = false;
                const uint16_t *off = (const uint16_t *)(l->patch + l->pfaces);
                for (uint32_t f = 0; f < l->pfaces; ++f) {
                    const uint8_t *c = pc_first + f * pc_stride;
                    const uint32_t colour = colour15(c[0], c[1], c[2], true);
                    if (colour == l->patch[f]) continue;
                    if (!dirty) { gx_sync(); dirty = true; }
                    l->patch[f] = colour;
                    for (uint32_t j = 0; j < l->pper; ++j) l->words[off[f * l->pper + j]] = colour;
                    ++ds3d_list_patched;
                }
                if (dirty) DC_FlushRange(l->words, l->count * 4);
            } else if (want != l->pfaces) {
                ++ds3d_list_stale; /* fall through to building it again */
                goto rebuild;
            }
            for (int k = 0; k < l->npages; ++k) pin_page(l->pages[k]);
            if (l->uses_palette) pal_pinned = true;
            ++ds3d_list_hits;
            hw_faces += l->faces;
            list_send(l);
            return true;
        }
        ++ds3d_list_stale;
        if (!vtx_len) ++ds3d_list_stale0;
    } else if (l->ok && l->records == records && l->variant == variant && l->gen != tex_gen) ++ds3d_list_gen;
    else if (l->ok && l->records != records) ++ds3d_list_collide;
    else if (!l->ok && l->records) ++ds3d_list_bad;
rebuild:
    rec_list = l;
    rec_pc = want;
    return false;
}

void ds3d_list_record(void)
{
    if (!rec_list) return;
    gx_sync(); /* the pool may be reused below */
    if (list_used + 4096 > LIST_POOL / 4) {
        /* Full: start the pool again. Lists in it were already sent. */
        memset(lists, 0, sizeof lists);
        memset(list_tags, 0, sizeof list_tags);
        list_used = 0;
        ++ds3d_list_resets;
    }
    List *l = rec_list;
    rec_old_words = l->words; rec_old_cap = l->cap;
    memset(l, 0, sizeof *l);
    l->ok = 1;
    l->used = frame_no + 1;
    l->words = list_pool + list_used;
    rec_w = l->words; rec_slot = 4;
    rec_format = ~0u; rec_teximage = ~0u; rec_pltt = ~0u; rec_semi = 0;
    rec_gen = tex_gen;
    l->faces = hw_faces;
    pc_n = 0;
    recording = true;
}

void ds3d_list_finish(const void *records, const void *records_end, const void *vertices, uint32_t vtx_len, uint32_t vsum, uint32_t variant)
{
    if (!rec_list) return;
    List *l = rec_list;
    rec_list = NULL;
    if (!recording) { l->ok = 0; rec_pc = 0; return; } /* ran out of room */
    recording = false;
    l->count = (uint32_t)(rec_w - l->words);
    l->faces = hw_faces - l->faces;
    if (!l->count) { l->ok = 0; rec_pc = 0; return; }
    list_used += l->count;
    if (rec_pc) {
        const uint32_t pc_faces = rec_pc;
        /* Every face gave the same number of colours, in order. */
        const uint32_t extra = pc_faces + (pc_n + 1) / 2;
        if (pc_n > PC_MAX || !pc_n || pc_n % pc_faces || list_used + extra > LIST_POOL / 4) l->ok = 0;
        else {
            l->patch = list_pool + list_used;
            l->pfaces = (uint16_t)pc_faces; l->pper = (uint16_t)(pc_n / pc_faces);
            for (uint32_t f = 0; f < pc_faces; ++f) {
                const uint8_t *c = pc_first + f * pc_stride;
                l->patch[f] = colour15(c[0], c[1], c[2], true);
            }
            memcpy(l->patch + pc_faces, pc_off, pc_n * 2);
            list_used += extra;
        }
        rec_pc = 0;
    }
    ++ds3d_list_builds;
    ds3d_list_words += l->count;
    l->records = records; l->vertices = vertices; l->variant = variant; l->vtx_len = vtx_len;
    list_tags[l - lists] = records;
    l->rec_len = (uint32_t)((const uint8_t *)records_end - (const uint8_t *)records);
    l->sum = list_sum(records, l->rec_len) + vsum;
    l->gen = tex_gen;
    if (rec_gen != tex_gen) l->ok = 0; /* a page it named moved while it was built */
    /* A list built again goes back in its old place when it fits, so lists
     * that change often do not fill the pool (a full pool rebuilds every
     * list in one frame). */
    const uint32_t total = (uint32_t)(list_pool + list_used - l->words);
    if (rec_old_words && total <= rec_old_cap) {
        memmove(rec_old_words, l->words, total * 4);
        if (l->patch) l->patch = rec_old_words + (l->patch - l->words);
        l->words = rec_old_words;
        l->cap = rec_old_cap;
        list_used -= total;
    } else l->cap = total;
    rec_old_words = NULL;
    DC_FlushRange(l->words, l->count * 4);
    list_send(l);
}

ITCM_CODE void ds3d_hw_face(const Ds3dHwVertex *v, int count, unsigned flags, unsigned page, unsigned clut)
{
    ++hw_faces;
#ifdef DS3D_DRY
    return;
#endif
    if (recording) { rec_face(v, count, flags, page, clut); return; }
    gx_sync(); /* a list may still be on its way: its words must not mix with these */
    /* Wait for room in the command FIFO (and, with DS_STATS, time how far
     * the geometry engine is behind). */
    if (((GFX_STATUS >> 16) & 0x1FF) > 200) {
        STAT_START(t);
        while (((GFX_STATUS >> 16) & 0x1FF) > 128) {}
        STAT_ADD(ds3d_t_fifo, t);
    }
    /* PS1 front faces turn clockwise on screen, the DS's back faces. */
    uint32_t light[4];
    const unsigned opacity = flags & DS3D_SEMI ? model_light(v, count, flags, page, light) : 31;
    if (!opacity) { --hw_faces; return; }
    unsigned u = 0, t = 0;
    uint32_t image, pltt;
    if ((flags & DS3D_TEXTURED) && display_page(page)) {
        if (!feed_bind(&image)) { --hw_faces; return; }
        GFX_TEX_FORMAT = image;
        last_teximage = 1;
        GFX_POLY_FORMAT = last_format = (flags & DS3D_CULL ? 0x40u : 0xc0u) | opacity << 16;
    } else if (model_mask(v, count, flags, page, clut, &image, &pltt, &u, &t)) {
        if (!image) { --hw_faces; return; }
        alpha_texture(image, pltt, opacity < 16 ? opacity * 2 : 30, flags & DS3D_CULL ? 0x40 : 0xc0);
    } else if (!state(flags, page, clut, (flags & DS3D_CULL) ? 0x40u : 0xC0u, opacity)) { --hw_faces; return; }
    bool strip = false;
#ifdef DS_TRACK_STRIPS
    /* Track vertices already alternate sides: 012, 213. */
    strip = (page & TRACK_IMAGE) != 0;
#endif
    GFX_BEGIN = strip ? GL_TRIANGLE_STRIP : count == 4 ? GL_QUADS : GL_TRIANGLES;
    static const uint8_t order[4] = {0, 1, 3, 2};
    const bool textured = flags & DS3D_TEXTURED, gouraud = flags & DS3D_GOURAUD;
    if (!gouraud) GFX_COLOR = flags & DS3D_SEMI ? light[0] : colour15(v[0].r, v[0].g, v[0].b, textured);
    for (int k = 0; k < count; ++k) {
        const int i = count == 4 && !strip ? order[k] : k;
        const Ds3dHwVertex *p = &v[i];
        if (gouraud) GFX_COLOR = flags & DS3D_SEMI ? light[i] : colour15(p->r, p->g, p->b, textured);
        if (textured) GFX_TEX_COORD = model_uv(p, page, u, t);
        GFX_VERTEX16 = (uint16_t)p->x | (uint32_t)(uint16_t)p->y << 16;
        GFX_VERTEX16 = (uint16_t)p->z;
    }
}

#ifdef DS3D_TIMING
void *ds3d_job_fn[8]; uint32_t ds3d_job_t[8], ds3d_job_n[8];
#endif
ITCM_CODE void ds3d_job(const Ds3dJob *job)
{
    swap_wait();
#ifdef DS_STATS
    extern volatile uint32_t ds_phase;
    const uint32_t phase = ds_phase;
    ds_phase = 5;
    const uint32_t t = cpuGetTiming();
    job->draw(job);
    ds_phase = phase;
    const uint32_t dt = cpuGetTiming() - t;
    ds3d_t_jobs += dt;
#else
    job->draw(job);
#endif
#ifdef DS3D_TIMING
    for (int k = 0; k < 8; ++k)
        if (ds3d_job_fn[k] == (void *)job->draw || !ds3d_job_fn[k]) {
            ds3d_job_fn[k] = (void *)job->draw; ds3d_job_t[k] += dt; ++ds3d_job_n[k]; break;
        }
#endif
}

unsigned ds3d_hw_faces_last, ds3d_ram_polys_last;


/* The end of a frame's drawing: swap at the next VBlank. */
static void end_frame(void)
{
    if (flushed) return;
    flushed = true;
    gx_sync();
    ds3d_hw_faces_last = hw_faces;
    ds3d_ram_polys_last = GFX_POLYGON_RAM_USAGE;
    hw_faces = 0;
    swap_pending = true;
    last_teximage = 1;
    slot = -1;
    depth_2d = 32767;
    ds3d_polys_last = poly_n;
    ds3d_dropped_last = dropped;
#ifdef DS_MEMORY_STATS
    if (dropped) fprintf(stderr, "DS frame %u dropped %u polygons\n", frame_no, dropped);
#endif
    poly_n = 0;
    dropped = 0;
    ++frame_no;
#ifdef DS_MEMORY_STATS
    const unsigned n = __builtin_popcount(pinned_slots);
    if (n > peak_slots) peak_slots = n;
#endif
    displayed_slots = pinned_slots;
    memcpy(ui_displayed, ui_live, sizeof ui_live);
    memset(ui_live, 0, sizeof ui_live);
    pinned_slots = 0;
    if (feed_requested || feed_reserved) feed_frame();
    pal_pinned = false;
    if (pal_reset) { cluts_clear(); pal_reset = false; }
    GFX_FLUSH = 1; /* translucent polygons in submission order, Z-buffer */
}

/* An ordering table was drawn; one that named its entries is a game frame. */
void ds3d_list_done(void)
{
    if (slot >= 0) end_frame();
}

void ds3d_display(int x, int y)
{
    (void)x; (void)y;
    end_frame();
}

void ds3d_init(void)
{
    videoSetMode(MODE_0_3D);
    glInit();
    glEnable(GL_TEXTURE_2D | GL_BLEND);
    glClearColor(0, 0, 0, 31);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);
    vramSetBankA(VRAM_A_TEXTURE_SLOT0); vramSetBankB(VRAM_B_TEXTURE_SLOT1);
    vramSetBankC(VRAM_C_TEXTURE_SLOT2); vramSetBankD(VRAM_D_TEXTURE_SLOT3);
    vramSetBankE(VRAM_E_LCD);
    ((volatile uint16_t *)VRAM_E)[PAL_BYTES / 2] = 0x7fff;
    vramSetBankE(VRAM_E_TEX_PALETTE);
    vramSetBankF(VRAM_F_LCD);
    vramSetBankG(VRAM_G_LCD);
#ifdef SHIP_DS3D
    vramSetBankI(VRAM_I_LCD);
    dmaFillWords(0, ds_end_flags, 16 * 1024);
#endif
    for (unsigned i = 1; i < 256; ++i) light_scale[i] = (31u << 12) / i;
    for (int i = 0; i < SLOTS; ++i) slots[i].key = -1;
    MATRIX_CONTROL = GL_PROJECTION;
    MATRIX_IDENTITY = 0;
    MATRIX_CONTROL = GL_MODELVIEW;
    MATRIX_IDENTITY = 0;
    projection();
}
