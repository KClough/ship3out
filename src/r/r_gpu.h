/* R's drawing in the window (docs/r-design.md): SDL GPU on the device the
 * window's GPU renderer draws with, into R's own target, which the R cell
 * shows through the renderer. */
#ifndef WIPE_R_GPU_H
#define WIPE_R_GPU_H

#include <stdint.h>

#include "wipe/gpu.h"
#include "../scene/scene.h"
#include "r_profile.h"
#include <SDL3/SDL.h>
#include <stdbool.h>

typedef struct RGpu RGpu;

/* `renderer` came from SDL_CreateGPURenderer. */
RGpu *r_gpu_create(SDL_Renderer *renderer);
void r_gpu_destroy(RGpu *r);
SDL_Texture *r_gpu_draw(RGpu *r, const DecodedScene *scene, double blend, int w, int h, int factor, int texture_limit,
                        ColourMode color, int width, int height, float horizontal);
/* Upload a decoded video frame or reuse the last upload of that frame. */
SDL_Texture *r_gpu_video(RGpu *r, uint64_t version, const uint8_t *rgb, int width, int height, int pitch);
/* Writes the last target drawn as a binary PPM. */
bool r_gpu_shot(RGpu *r, const char *path);
/* Enable only for detailed diagnostics; the snapshot remains readable while
 * disabled. GPU timings describe a delayed submitted frame, never Present. */
void r_gpu_profile_enable(RGpu *r, bool enabled);
const RProfile *r_gpu_profile(const RGpu *r);

#endif
