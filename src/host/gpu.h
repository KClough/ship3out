#ifndef SHIP_HOST_GPU_H
#define SHIP_HOST_GPU_H

#include "gpu_types.h"
#include "../r/r_gpu.h"

unsigned open_gpu_adapters(GpuAdapter *out, unsigned cap, bool hardware_only);
void destroy_gpu_adapters(GpuAdapter *adapters, unsigned *count);
bool open_r_renderer(SDL_Window *window, SDL_GPUDevice *device, SDL_Renderer **renderer, RGpu **r_gpu,
                     int *texture_limit, char name[GPU_ADAPTER_NAME_MAX]);
bool switch_r_gpu(SDL_Window *window, GpuAdapter *adapters, unsigned count, unsigned index, SDL_GPUDevice **gpu,
                  SDL_Renderer **renderer, RGpu **r_gpu, int *texture_limit, int *selected);

#endif
