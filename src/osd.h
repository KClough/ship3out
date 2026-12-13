#ifndef SHIP_OSD_H
#define SHIP_OSD_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "wipe/link.h"

enum { OSD_HISTORY = 240, OSD_METRICS = 64, OSD_ROWS = 48 };
/* Each sample spans completed window presentations, not simulation turns. */
typedef struct {
    uint64_t history[OSD_HISTORY], pending[OSD_METRICS], totals[OSD_METRICS];
    uint64_t samples[OSD_METRICS];
    bool per_sample[OSD_METRICS];
    double ms[OSD_METRICS], fps, frame_ms, peak_ms;
    uint64_t last_present, window_start;
    unsigned at, count, frames;
} Osd;

typedef enum { OSD_NEUTRAL, OSD_CPU, OSD_GPU, OSD_WAIT } OsdTone;
typedef struct {
    const char *label;
    double ms;
    OsdTone tone;
    bool heading;
} OsdRow;
typedef struct {
    char tag[2];
    uint32_t frame;
    double fps, physics_hz, fields, budget_ms; /* negative rate: machine does not report it */
    bool turbo, vsync;
    const char *detail, *gpu_status;
    const OsdRow *rows;
    unsigned row_count;
} OsdInfo;

void osd_add(Osd *osd, unsigned metric, uint64_t ns);
/* GPU results arrive later and may skip frames; average completed samples,
 * never divide a partial query stream by the number of window presents. */
void osd_sample(Osd *osd, unsigned metric, uint64_t ns);
void osd_present(Osd *osd, uint64_t now);
uint64_t osd_split(Osd *osd, unsigned metric, uint64_t mark);
/* Oldest first, with no unused entries before the ring fills. */
uint64_t osd_interval(const Osd *osd, unsigned index);
void osd_rate_text(char *text, size_t size, double fps, double physics_hz);
void osd_draw(SDL_Renderer *renderer, SDL_FRect cell, OsdMode mode, const Osd *osd, const OsdInfo *info);

#endif
