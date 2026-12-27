/* Nintendo DS: the PS1 GPU's primitives drawn by the DS 3D hardware.
 * src/gpu.c hands over each decoded primitive (coordinates after the drawing
 * offset, so still in VRAM space) and every VRAM change; the DS side keeps
 * textures and CLUTs in its own VRAM. Only built with SHIP_DS3D. */
#ifndef SHIP_DS3D_H
#define SHIP_DS3D_H
#include <stdint.h>
#if defined(SHIP_DS3D) && !defined(SHIP_HOT)
/* Nintendo DS: the per-face paths run from ITCM, the ARM9's zero-wait code
 * memory; from main RAM their instruction-cache misses dominated. */
#define SHIP_HOT_STR2(x) #x
#define SHIP_HOT_STR(x) SHIP_HOT_STR2(x)
#define SHIP_HOT __attribute__((section(".itcm.text." SHIP_HOT_STR(__LINE__) "." SHIP_HOT_STR(__COUNTER__))))
#elif !defined(SHIP_HOT)
#define SHIP_HOT
#endif

typedef struct { int x, y, u, v, r, g, b; } Ds3dVertex;

enum { DS3D_TEXTURED = 1, DS3D_GOURAUD = 2, DS3D_SEMI = 4, DS3D_RAW = 8, DS3D_CULL = 16 };

/* DS packet extension: raw texture bit is unused on untextured primitives.
 * Carry additive ABR locally, independent of intervening texture pages. */
enum { DS3D_ADD_TILE = 0x62 | 1, DS3D_ADD_G4 = 0x3a | 1, DS3D_ADD_F4 = 0x2a | 1 };

/* Read the aligned 64-halfword strip containing (x,y). Both coordinates
 * wrap. Consume before the next read, write or texture upload. */
const uint16_t *gpu_ds_vram_row(unsigned x, unsigned y);
/* The uploader calls these with A-D mapped to LCDC. Slot addresses and
 * dimensions are in halfwords. Only indexed uploads are bit-exact. */
const uint16_t *gpu_ds_mapped_row(unsigned x, unsigned y);
void gpu_ds_evict(uint16_t *dst, unsigned words);
void gpu_ds_adopt(uint16_t *dst, unsigned x, unsigned y, unsigned strips);
void gpu_ds_pack(uint16_t *base, unsigned free_slots);
void ds3d_read_rows(uint16_t *out, const uint16_t *src, unsigned pitch, unsigned rows);
void ds3d_texture_lcd(int on);
#ifdef DS_MEMORY_STATS
unsigned gpu_ds_vram_bytes(void);
#endif

/* page: GP0(0xE1) bits 0..8 (x, y, blend, depth); clut: the CLUT halfword. */
void ds3d_poly(const Ds3dVertex *v, int count, unsigned flags, unsigned page, unsigned clut);
/* A polygon command's words as sent; ox, oy the drawing offset; page the
 * texture page word in force (after the polygon's own). */
void ds3d_gp0_poly(const uint32_t *words, int ox, int oy, unsigned page);
void ds3d_line(int x0, int y0, int x1, int y1, int r0, int g0, int b0, int r1, int g1, int b1, int semi);
void ds3d_fill(int x, int y, int w, int h, int r, int g, int b);
void ds3d_area(int x0, int y0, int x1, int y1);
void ds3d_vram_written(int x, int y, int w, int h);
void ds3d_display(int x, int y);
void ds3d_offset(int x, int y);

/* Hardware geometry: a model's faces in model space, transformed, projected,
 * clipped and depth-tested by the DS geometry engine. A job is linked into the
 * ordering table as GP0(0xEF) followed by its address, and run when the list
 * is drawn; GP0(0xEE) carries the index of each ordering-table entry passed,
 * which places the 2D primitives around it in depth. */
typedef struct Ds3dJob { void (*draw)(const struct Ds3dJob *job); } Ds3dJob;
typedef struct { int16_t x, y, z; uint8_t r, g, b, u, v, pad; } Ds3dHwVertex;
/* rt: the GTE rotation (4.12); t: translation in GTE units; h, ofx, ofy, zsf4
 * as in the GTE registers. */
void ds3d_hw_begin(const int16_t rt[3][3], const int32_t t[3], int32_t h, int32_t ofx, int32_t ofy, int32_t zsf4);
/* Circuit triangles and road quads share world points across lists.
 * One DS unit is 4096 half-sized vertex steps. */
static inline int32_t ds3d_world_origin(int32_t x)
{
    return (int32_t)(((uint32_t)x + 4096u) & ~8191u);
}
typedef struct TrackView {
    int32_t translation[3], t[3], ofx, ofy;
    int16_t rt[3][3], zsf4;
    uint16_t h;
} TrackView;
void ds3d_world_begin(const TrackView *view, const int32_t origin[3]);
void ds3d_hw_face(const Ds3dHwVertex *v, int count, unsigned flags, unsigned page, unsigned clut);
void ds3d_track_face(const Ds3dHwVertex v[4], const uint8_t *tiles);
/* As ds3d_hw_begin, with every face put behind all others (the sky); faces
 * after a call with a higher layer cover those of a lower one. */
void ds3d_sky_begin(const int16_t rt[3][3], const int32_t t[3], int32_t h, int32_t ofx, int32_t ofy, int32_t layer);
/* The sky's opaque gouraud grid, fast (after ds3d_sky_begin): see ds3d.c. */
void ds3d_sky_grid(const int16_t *vertices, const uint32_t *colours, int cell);
void ds3d_job(const Ds3dJob *job);
/* Packed scenery is immutable between course loads. The same addresses
 * can hold different geometry and material tables after the next load. */
extern uint32_t ds3d_scenery_revision;
/* Display lists: ds3d_list_call sends the list kept for this geometry (after
 * ds3d_hw_begin) and returns true; otherwise the faces that follow, between
 * ds3d_list_record and ds3d_list_finish, are kept as one and sent. */
#include <stdbool.h>
bool ds3d_list_call(const void *records, const void *vertices, uint32_t vtx_len, uint32_t vsum, uint32_t variant);
void ds3d_list_record(void);
/* Before ds3d_list_call: the faces' flat colours (r, g, b at first + f *
 * stride), which may change without the list being built again. */
void ds3d_list_colours(const uint8_t *first, uint32_t stride, uint32_t faces);
void ds3d_list_finish(const void *records, const void *records_end, const void *vertices, uint32_t vtx_len, uint32_t vsum, uint32_t variant);
/* A checksum of a block of memory (vtx_len bytes of vertices, for example). */
uint32_t ds3d_sum(const void *p, uint32_t bytes);
void ds3d_slot(unsigned index);
/* The DS hardware divider: a 64-bit numerator over a 32-bit divisor. */
int32_t ds3d_div64(int64_t num, int32_t den);
#endif
