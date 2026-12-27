#ifndef SHIP_HOST_CAPTURE_H
#define SHIP_HOST_CAPTURE_H

#include "capture_types.h"
#include "machine.h"
#include "../cli.h"
#include "../r/r_gpu.h"

bool write_rgb_shot(const char *path, const Machine *m);
bool write_shot(const char *dir, const Machine *m, const char *name);
bool write_r_shot(RGpu *r, const char *dir, uint32_t frame);
bool picture_on_view(const ViewList *view, int focus, int index);
void desync_shoot(const char *dir, unsigned n, const Machine *ref, const Machine *port, uint32_t race);
bool check_retained(RetainedProbe *probe, SDL_Renderer *renderer, int limit, ColourMode color, unsigned draws);
bool compare_pixels(ClassicComparison *stats, const Machine *m, const uint8_t *replay, unsigned replay_width,
                    unsigned width, const char *dir);
bool pal_scanout_pair(const Machine *e, const Machine *p);
void wipe_shots(const char *dir);
bool in_frames(const FrameRange *r, size_t n, uint32_t frame);

#endif
