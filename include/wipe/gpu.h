/* The GPU: decodes the GP0/GP1 command stream and rasterizes it into VRAM. */
#ifndef WIPE_GPU_H
#define WIPE_GPU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VRAM_W 1024
#define VRAM_H 512

/* How 8-bit shaded colour reaches 15-bit VRAM: truncated, dithered as the
 * hardware does, or kept at 24 bits in a display-only shadow buffer. */
typedef enum { COLOUR_TRUNCATE = 0, COLOUR_DITHER, COLOUR_TRUE } ColourMode;

void     gpu_set_colour(ColourMode mode);

/* Optional synchronous dispatcher for independent, half-open row ranges.
 * The callback returns only after all rows are finished. */
typedef void GpuRows(const void *job, int y, int end);
extern void (*gpu_parallel_rows)(GpuRows *, const void *, int, int);
/* Non-empty synchronous GP0 lists, including on-demand Classic redraws.
 * The two notifications surround decoding and all raster helper work. */
extern void (*gpu_list_profile)(bool entering);

void     gpu_gp0(uint32_t word);          /* one command/data word */
void     gpu_gp0_words(const uint8_t *bytes, size_t count); /* little-endian words, as gpu_gp0 each */
void     gpu_gp0_list(const uint32_t *words, int count); /* synchronous DMA chunk */
/* Bracket lists drawn outside the game's command stream: the end restores the
 * drawing environment, texture page and window, and mask the begin saw.
 * VRAM keeps what the lists drew. */
void     gpu_aside_begin(void);
void     gpu_aside_end(void);
uint32_t gpu_glyph_row(unsigned page, unsigned clut, int u, int v, unsigned width);
void     gpu_gp1(uint32_t word);          /* display control */
uint32_t gpu_read(void);                  /* GPUREAD, for VRAM read-back */
uint32_t gpu_status_bits(void);           /* the parts of GPUSTAT it owns */
bool     gpu_pal(void);                   /* the video standard GP1(0x08) set */

/* Read-only GPU inputs to G's timers; their state and transitions live outside
 * the GPU. */
typedef struct {
    unsigned horizontal_start, horizontal_end, vertical_start, vertical_end;
    unsigned dot_divider;
    bool pal;
} GpuTiming;
void gpu_timing(GpuTiming *);

/* All of VRAM, VRAM_W * VRAM_H halfwords. */
void gpu_copy_vram(uint16_t *out);
/* All of VRAM, read-only. */
const uint16_t *gpu_vram(void);

/* Optional read-only observer after CPU uploads and VRAM copies. The
 * destination may wrap; pixels point at the full, read-only VRAM. */
extern void (*gpu_texture_hook)(const uint16_t *pixels, int x, int y, int w, int h);
void gpu_observe_vram(void);

/* The rectangle currently being displayed, as set by GP1. */
void gpu_display_rect(int *x, int *y, int *w, int *h);
bool gpu_display_rgb24(void);
/* Latch the displayed frame; called at each vertical blank before the
 * interrupt is delivered. Returns packed RGB until the next scanout, or NULL
 * on allocation failure. */
const uint8_t *gpu_scanout(void);
/* The same, from another display origin in VRAM, in the current display mode. */
const uint8_t *gpu_scanout_at(int x, int y);
/* A consumer that needs the current display mode but not this field's pixels. */
void gpu_discard_scanout(void);

/* The displayed rectangle as packed 8-bit RGB, `stride` bytes per row. */
void gpu_copy_display(uint8_t *rgb, int stride);
/* Write the displayed rectangle as a binary PPM.  Returns false on error. */
bool gpu_write_ppm(const char *path);

#endif /* WIPE_GPU_H */
