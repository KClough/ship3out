#ifndef SHIP_HOST_GPU_TYPES_H
#define SHIP_HOST_GPU_TYPES_H

#include <SDL3/SDL_gpu.h>

enum { GPU_ADAPTERS_MAX = 2, GPU_ADAPTER_NAME_MAX = 256 };

typedef struct {
    char name[GPU_ADAPTER_NAME_MAX];
    bool low_power; /* SDL's only physical-device choice */
    SDL_GPUDevice *device;
} GpuAdapter;

#endif
