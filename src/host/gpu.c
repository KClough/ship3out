#define _GNU_SOURCE
#include "gpu.h"
#include "window.h"
#include "wipe/log.h"
#include "../r/r_shader.h"
#include <stdio.h>

/* SDL ranks devices itself; the low-power request is its only adapter choice.
 * There is no by-name selector, so the list has at most these two choices. */
static SDL_GPUDevice *create_gpu_device(bool low_power, bool hardware_only)
{
#if defined(__EMSCRIPTEN__) || defined(__SWITCH__) || defined(__ANDROID__)
    (void)hardware_only;
#endif
#ifdef __EMSCRIPTEN__
    (void)low_power; /* the browser owns the adapter */
    return SDL_CreateGPUDevice(R_SHADER_FORMATS, false, NULL);
#elif defined(__ANDROID__)
    (void)low_power;
    SDL_PropertiesID props = SDL_CreateProperties();
    if (!props) return NULL;
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    /* Mali on the Pixel 6 lacks shaderClipDistance. R does not use it. */
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false);
    SDL_GPUDevice *device = SDL_CreateGPUDeviceWithProperties(props);
    SDL_DestroyProperties(props);
    return device;
#elif defined(__SWITCH__)
    (void)low_power;
    return SDL_CreateGPUDevice(R_SHADER_FORMATS, false, NULL);
#else
    SDL_PropertiesID props = SDL_CreateProperties();
    if (!props) return NULL;
    if (SDL_getenv("SHIP3OUT_VULKAN"))
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_PRIVATE_BOOLEAN,
                           (R_SHADER_FORMATS & SDL_GPU_SHADERFORMAT_PRIVATE) != 0);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN,
                           (R_SHADER_FORMATS & SDL_GPU_SHADERFORMAT_SPIRV) != 0);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXBC_BOOLEAN,
                           (R_SHADER_FORMATS & SDL_GPU_SHADERFORMAT_DXBC) != 0);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN,
                           (R_SHADER_FORMATS & SDL_GPU_SHADERFORMAT_DXIL) != 0);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN,
                           (R_SHADER_FORMATS & SDL_GPU_SHADERFORMAT_MSL) != 0);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_METALLIB_BOOLEAN,
                           (R_SHADER_FORMATS & SDL_GPU_SHADERFORMAT_METALLIB) != 0);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, low_power);
    /* A software Vulkan ICD can accept the device and fail during rendering.
     * Filter it before creating the renderer, even when just reserving R for F7. */
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_REQUIRE_HARDWARE_ACCELERATION_BOOLEAN,
                           hardware_only);
    SDL_GPUDevice *device = SDL_CreateGPUDeviceWithProperties(props);
    SDL_DestroyProperties(props);
    return device;
#endif
}

static const char *gpu_device_name(SDL_GPUDevice *device)
{
    const char *name = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device),
                                             SDL_PROP_GPU_DEVICE_NAME_STRING, NULL);
    return name && *name ? name : "unknown";
}

/* SDL only tells us which device it picked after it creates one.  Keep both of
 * its choices alive: Video Setup names them, and switching reuses them. */
unsigned open_gpu_adapters(GpuAdapter *out, unsigned cap, bool hardware_only)
{
    if (!out || !cap) return 0;
#if defined(__EMSCRIPTEN__) || defined(__SWITCH__) || defined(__ANDROID__)
    /* Only one adapter is exposed to the game on these platforms. */
    SDL_zero(out[0]);
    out[0].device = create_gpu_device(false, hardware_only);
    if (!out[0].device) return 0;
    SDL_strlcpy(out[0].name, gpu_device_name(out[0].device), sizeof out[0].name);
    return 1;
#else
    unsigned count = 0;
    for (unsigned low_power = 0; low_power < 2 && count < cap; low_power++) {
        SDL_GPUDevice *device = create_gpu_device(low_power != 0, hardware_only);
        if (!device) continue;
        const char *name = gpu_device_name(device);
        bool duplicate = false;
        for (unsigned i = 0; i < count; i++)
            if (!SDL_strcmp(out[i].name, name)) { duplicate = true; break; }
        if (duplicate) {
            SDL_DestroyGPUDevice(device);
            continue;
        }
        SDL_zero(out[count]);
        SDL_strlcpy(out[count].name, name, sizeof out[count].name);
        out[count].low_power = low_power != 0;
        out[count].device = device;
        count++;
    }
    if (!count) SDL_SetError("no SDL GPU device could be created");
    return count;
#endif
}

void destroy_gpu_adapters(GpuAdapter *adapters, unsigned *count)
{
    if (!adapters || !count) return;
    for (unsigned i = 0; i < *count; i++) {
        if (adapters[i].device) SDL_DestroyGPUDevice(adapters[i].device);
        adapters[i].device = NULL;
    }
    *count = 0;
}

/* The window owns one renderer at a time.  GPU devices are created once and
 * kept; switching only moves the renderer to the other device. */
bool open_r_renderer(SDL_Window *window, SDL_GPUDevice *device,
                            SDL_Renderer **renderer, RGpu **r_gpu, int *texture_limit,
                            char name[GPU_ADAPTER_NAME_MAX])
{
    if (!device) {
        SDL_SetError("no GPU device");
        return false;
    }
    SDL_Renderer *new_renderer = SDL_CreateGPURenderer(device, window);
    RGpu *new_r = new_renderer ? r_gpu_create(new_renderer, texture_limit) : NULL;
    if (!new_renderer || !new_r) {
        if (new_r) r_gpu_destroy(new_r);
        if (new_renderer) SDL_DestroyRenderer(new_renderer);
        return false;
    }
    SDL_strlcpy(name, gpu_device_name(device), GPU_ADAPTER_NAME_MAX);
    SDL_SetRenderVSync(new_renderer, R_VSYNC_REQUIRED);
    *renderer = new_renderer;
    *r_gpu = new_r;
    return true;
}

/* Move R to the other SDL device choice from the Video Setup row.  A failed
 * switch restores the previous renderer so play continues. */
bool switch_r_gpu(SDL_Window *window, GpuAdapter *adapters, unsigned count, unsigned index,
                         SDL_GPUDevice **gpu, SDL_Renderer **renderer, RGpu **r_gpu,
                         int *texture_limit, int *selected)
{
    if (index >= count || !adapters[index].device) return false;
    const int previous = *selected;
    char name[GPU_ADAPTER_NAME_MAX];
    r_gpu_destroy(*r_gpu);
    *r_gpu = NULL;
    menu_ink_clear(&classic_menu);
    menu_ink_clear(&remastered_menu);
    menu_ink_clear(&renderer_label);
    SDL_DestroyRenderer(*renderer);
    *renderer = NULL;
    *gpu = NULL;

    if (open_r_renderer(window, adapters[index].device, renderer, r_gpu,
                        texture_limit, name)) {
        *selected = (int)index;
        *gpu = adapters[index].device;
        const char *driver = SDL_GetGPUDeviceDriver(*gpu);
        log_printf(stdout, LOG_NEUTRAL, "R GPU: %s (%s)\n", name, driver ? driver : "unknown");
        return true;
    }
    log_printf(stderr, LOG_WARNING, "cannot use GPU adapter %u (%s): %s\n",
               index, adapters[index].name, SDL_GetError());
    const bool restore = previous >= 0 && (unsigned)previous < count && adapters[previous].device;
    if (!open_r_renderer(window, restore ? adapters[previous].device : NULL,
                         renderer, r_gpu, texture_limit, name)) {
        log_printf(stderr, LOG_DIFFERENCE, "cannot restore R's GPU device: %s\n", SDL_GetError());
        *selected = -1;
        return false;
    }
    *gpu = adapters[previous].device;
    *selected = previous;
    const char *driver = SDL_GetGPUDeviceDriver(*gpu);
    log_printf(stdout, LOG_NEUTRAL, "R GPU: %s (%s)\n", name, driver ? driver : "unknown");
    return false;
}
