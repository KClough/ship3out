#ifndef WIPE_R_WORLD_H
#define WIPE_R_WORLD_H

#include "../scene/scene.h"
#include "r_profile.h"
#include <SDL3/SDL.h>

#define R_DEPTH_FORMAT SDL_GPU_TEXTUREFORMAT_D32_FLOAT

static inline SDL_GPUTexture *r_depth_texture(SDL_GPUDevice *device, int w, int h, bool sampled)
{
    /* WebGPU requires depth formats to have attachment usage even for sampling. */
    return SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D, .format = R_DEPTH_FORMAT,
        .usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | (sampled ? SDL_GPU_TEXTUREUSAGE_SAMPLER : 0),
        .width = (Uint32)w, .height = (Uint32)h, .layer_count_or_depth = 1, .num_levels = 1 });
}

extern unsigned r_bench_skip;
typedef struct RWorld RWorld;
RWorld *r_world_create(SDL_GPUDevice *device, SDL_GPUTextureFormat format);
void r_world_destroy(RWorld *world);
typedef struct {
    SDL_GPUTexture *texture, *depth;
    SDL_GPUTexture **depth_copy; /* renderer-owned, allocated lazily on read-only backends */
    bool read_only_depth;
    SDL_GPUTexture *screen;
    int32_t screen_display[4]; /* source DISPENV, with bank-relative y */
    int w, h, tile_w, tile_h;
    void (*finish_tile)(void *, SDL_GPUCommandBuffer *, SDL_Rect);
    void *context;
    RProfiler *profile;
} RWorldTarget;
bool r_world_draw(RWorld *world, SDL_GPUCommandBuffer *cmd, const RWorldTarget *target,
                  const DecodedScene *scene, double blend, int width, int height, float horizontal);

#endif
