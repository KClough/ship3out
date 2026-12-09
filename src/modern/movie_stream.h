/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_MOVIE_STREAM_H
#define SHIP_MODERN_MOVIE_STREAM_H
#include <stdint.h>
#include "movie.h"
#include <libcd.h>

/* 801182f4: acquire an SDK ring frame, update dimensions/rate/end fade and
 * return its native payload. The caller releases it with StFreeRing.
 * Complete headers require nonzero frameCount. No decoder or drive wait. */
uint32_t *ship_movie_next(MovieState *, int32_t *fade);
/* Shared frame-state update for SDK-ring and direct-file consumers. */
void ship_movie_accept(MovieState *, int32_t *fade, const StHEADER *);

/* R's decoded RGB, staged in display-page order without reading VRAM. */
void ship_video_logo(const RECT *rectangle, const uint8_t *pixels);
const uint8_t *ship_video_display(uint32_t *stamp, uint32_t *pitch, int width, int height);
void ship_video_hide(void);
void ship_video_close(void);
#endif
