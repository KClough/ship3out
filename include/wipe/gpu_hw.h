/* An optional hardware rasterizer beside gpu.c's own (the 3DS's citro3d,
 * src/n3ds/gpu_c3d.c). gpu.c offers each primitive to it first; one it
 * takes is not drawn into VRAM. */
#ifndef WIPE_GPU_HW_H
#define WIPE_GPU_HW_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int16_t x, y;       /* VRAM position, the drawing offset added */
    int16_t sx, sy;     /* as the command gave it, before the offset (the GTE's screen position) */
    uint8_t u, v;
    uint8_t r, g, b;
} GpuHwVertex;

typedef struct {
    bool textured, raw, semi;
    uint8_t blend;      /* semi-transparency mode 0..3 */
    uint8_t depth;      /* texture colours: 0 4-bit, 1 8-bit, 2 15-bit */
    int16_t page_x, page_y, clut_x, clut_y;
    uint8_t u_keep, u_set, v_keep, v_set; /* texture window */
    int16_t area[4];    /* drawing area x0, y0, x1, y1, inclusive */
} GpuHwStyle;

typedef struct {
    bool (*triangle)(const GpuHwVertex v[3], const GpuHwStyle *s);
    bool (*rectangle)(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, const GpuHwStyle *s,
                      int u0, int v0);
    bool (*line)(const GpuHwVertex v[2], const GpuHwStyle *s);
    bool (*fill)(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b);
    /* After the CPU or a VRAM copy wrote this area (it may wrap). */
    void (*written)(const uint16_t *vram, int x, int y, int w, int h);
    /* Before VRAM is read back or copied from this area. */
    void (*read)(int x, int y, int w, int h);
} GpuHw;
#ifndef SHIP_CLASSIC_RASTER /* (that build has none) */
extern const GpuHw *gpu_hw;
#endif

/* Per-vertex depth from the GTE (gte.c): each projection's screen position and SZ. */
extern void (*gte_depth_hook)(int sx, int sy, unsigned sz);

/* The Legacy scanout is not needed (the host shows the hardware's pictures). */
extern bool ship_scanout_off;

#endif
