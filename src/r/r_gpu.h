/* Remastered renders into a texture shared with the window's SDL renderer. */
#ifndef WIPE_R_GPU_H
#define WIPE_R_GPU_H

#include <stdint.h>

#include "wipe/gpu.h"
#include "../scene/scene.h"
#include "r_profile.h"
#include <SDL3/SDL.h>
#include <stdbool.h>

typedef struct RGpu RGpu;

/* SDL GPU or GL renderer. Reports the available render target limit. */
RGpu *r_gpu_create(SDL_Renderer *renderer, int *texture_limit);
void r_gpu_destroy(RGpu *r);
SDL_Texture *r_gpu_draw(RGpu *r, const DecodedScene *scene, RSample sample, int w, int h, int factor, int texture_limit,
                        ColourMode color, int width, int height, float horizontal);
/* Upload a decoded video frame or reuse the last upload of that frame. */
SDL_Texture *r_gpu_video(RGpu *r, uint64_t version, const uint8_t *rgb, int width, int height, int pitch);
/* Read back the last target as a PNG or checksum it and force a fresh draw. */
bool r_gpu_shot(RGpu *r, const char *path);
bool r_gpu_check_redraw(RGpu *r, uint32_t *crc);
/* Enable only for detailed diagnostics; the snapshot remains readable while
 * disabled. GPU timings describe a delayed submitted frame, never Present. */
void r_gpu_profile_enable(RGpu *r, bool enabled);
const RProfile *r_gpu_profile(const RGpu *r);

#endif
