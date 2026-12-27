/* R's drawing in the window; see r_gpu.h.
 *
 * Every field is one command buffer, submitted before the renderer's own at
 * present, so the renderer samples a finished target. */
#include "r_gpu.h"
#include "../shot_png.h"
#include "r_shader.h"
#include "r_world.h"
#include "r_gl.h"
#include <string.h>
#include "r_box_vert.h"
#include "r_box_frag.h"
#include "r_box_compute.h"

#include "wipe/link.h"

#include <stdio.h>
#include <stdlib.h>

#if !defined(__EMSCRIPTEN__) && defined(__has_include)
#if __has_include(<vulkan/vulkan.h>)
#define R_VULKAN_BUDGET 1
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <SDL3/SDL_vulkan.h>
#endif
#endif

struct RGpu {
    SDL_Renderer *renderer;
    SDL_GPUDevice *device;
    RGL *gl;
    SDL_GPUTextureFormat format;
    SDL_GPUTexture *target;          /* R's picture, w x h */
    SDL_GPUFence *previous_draw;
    SDL_Texture *shown;              /* the target, for the renderer */
    int w, h;
    SDL_GPUTexture *raster, *depth, *depth_copy;
    bool read_only_depth;
    SDL_GPUTexture *screen;
    int32_t screen_display[4];
    int16_t display[4];
    uint32_t world_generation;
    uint64_t resource_epoch;
    SDL_GPUGraphicsPipeline *box;
    SDL_GPUComputePipeline *box_compute;
    bool box_compute_checked, target_storage;
    SDL_GPUSampler *nearest;
    int tile_w, tile_h, box_w, box_h, box_factor, factor;
    ColourMode color;
    SDL_GPUTransferBuffer *upload;   /* decoded video, allocated on first use */
    RWorld *world;
    uint64_t texture_version, motion_version, video_version;
    uint32_t serial;
    RSample sample;
    float horizontal;
    RProfiler profile;
#ifdef R_VULKAN_BUDGET
    VkInstance budget_instance;
    VkPhysicalDevice budget_device;
    PFN_vkGetPhysicalDeviceMemoryProperties2 get_memory;
    PFN_vkDestroyInstance destroy_instance;
    bool budget_probed;
#endif
};

enum { UPLOAD_BYTES = LINK_MAX_W * LINK_MAX_H * 4, TILE_LIMIT = 4096, MIN_TILE_SIZE = 256 };

#ifdef R_VULKAN_BUDGET
/* Allocation success does not imply adequate device-local memory: drivers
 * may allow oversubscription at substantial performance cost. Budget tiles
 * proactively rather than rely solely on allocation failure, which may
 * not be recoverable on every driver. */
static void probe_vulkan_budget(RGpu *r)
{
    r->budget_probed = true;
    const char *driver = SDL_GetGPUDeviceDriver(r->device);
    if (!driver || SDL_strcmp(driver, "vulkan") != 0) return;
    const char *name = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(r->device), SDL_PROP_GPU_DEVICE_NAME_STRING, NULL);
    if (!name || !*name || !SDL_Vulkan_LoadLibrary(NULL)) return;

    PFN_vkGetInstanceProcAddr proc = (PFN_vkGetInstanceProcAddr)SDL_Vulkan_GetVkGetInstanceProcAddr();
    PFN_vkCreateInstance create = proc ? (PFN_vkCreateInstance)proc(NULL, "vkCreateInstance") : NULL;
    VkInstance instance;
    if (!create || create(&(VkInstanceCreateInfo){ .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
            .pApplicationInfo = &(VkApplicationInfo){ .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                .pApplicationName = "ship3out", .apiVersion = VK_API_VERSION_1_1 } }, NULL, &instance) != VK_SUCCESS) {
        SDL_Vulkan_UnloadLibrary();
        return;
    }
    PFN_vkDestroyInstance destroy = (PFN_vkDestroyInstance)proc(instance, "vkDestroyInstance");
    PFN_vkEnumeratePhysicalDevices devices = (PFN_vkEnumeratePhysicalDevices)proc(instance, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties properties =
        (PFN_vkGetPhysicalDeviceProperties)proc(instance, "vkGetPhysicalDeviceProperties");
    PFN_vkEnumerateDeviceExtensionProperties extensions =
        (PFN_vkEnumerateDeviceExtensionProperties)proc(instance, "vkEnumerateDeviceExtensionProperties");
    PFN_vkGetPhysicalDeviceMemoryProperties2 memory =
        (PFN_vkGetPhysicalDeviceMemoryProperties2)proc(instance, "vkGetPhysicalDeviceMemoryProperties2");
    uint32_t count = 0;
    VkPhysicalDevice device = VK_NULL_HANDLE;
    if (destroy && devices && properties && extensions && memory &&
        devices(instance, &count, NULL) == VK_SUCCESS && count) {
        VkPhysicalDevice *list = SDL_malloc(count * sizeof *list);
        if (list && devices(instance, &count, list) == VK_SUCCESS) {
            /* SDL GPU exposes a name, not a VkPhysicalDevice. Never guess
             * which adapter to budget for if exact names are ambiguous. */
            for (uint32_t i = 0; i < count; i++) {
                VkPhysicalDeviceProperties props;
                properties(list[i], &props);
                if (SDL_strcmp(props.deviceName, name) != 0) continue;
                if (device) {
                    device = VK_NULL_HANDLE;
                    break;
                }
                device = list[i];
            }
        }
        SDL_free(list);
    }
    if (device && extensions(device, NULL, &count, NULL) == VK_SUCCESS && count) {
        VkExtensionProperties *list = SDL_malloc(count * sizeof *list);
        if (list && extensions(device, NULL, &count, list) == VK_SUCCESS)
            for (uint32_t i = 0; i < count; i++)
                if (SDL_strcmp(list[i].extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME) == 0) {
                    r->budget_instance = instance;
                    r->budget_device = device;
                    r->get_memory = memory;
                    r->destroy_instance = destroy;
                    break;
                }
        SDL_free(list);
    }
    if (!r->budget_instance) {
        if (destroy) destroy(instance, NULL);
        SDL_Vulkan_UnloadLibrary();
    }
}

static bool vram_headroom(RGpu *r, uint64_t *bytes)
{
    if (!r->budget_probed) probe_vulkan_budget(r);
    if (!r->budget_device) return false;
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budget = { .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT };
    VkPhysicalDeviceMemoryProperties2 memory = { .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,
        .pNext = &budget };
    r->get_memory(r->budget_device, &memory);
    bool known = false;
    *bytes = 0;
    for (uint32_t i = 0; i < memory.memoryProperties.memoryHeapCount; i++) {
        const VkMemoryHeap heap = memory.memoryProperties.memoryHeaps[i];
        if (!(heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) || !budget.heapBudget[i]) continue;
        const uint64_t limit = SDL_min(heap.size, budget.heapBudget[i]);
        const uint64_t free = limit > budget.heapUsage[i] ? limit - budget.heapUsage[i] : 0;
        *bytes = SDL_max(*bytes, free);
        known = true;
    }
    return known;
}
#endif

static SDL_GPUTexture *texture(RGpu *r, int w, int h, SDL_GPUTextureUsageFlags usage)
{
    return SDL_CreateGPUTexture(r->device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D, .format = r->format, .usage = usage,
        .width = (Uint32)w, .height = (Uint32)h, .layer_count_or_depth = 1, .num_levels = 1,
    });
}

RGpu *r_gpu_create(SDL_Renderer *renderer, int *texture_limit)
{
    RGpu *r = calloc(1, sizeof *r);
    if (!r) {
        SDL_OutOfMemory();
        return NULL;
    }
    r->renderer = renderer;
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
    const char *name = SDL_GetRendererName(renderer);
    if (!strcmp(name, "opengl") || !strcmp(name, "opengles2")) {
        r->gl = r_gl_create(renderer, texture_limit);
        if (r->gl) return r;
        free(r);
        return NULL;
    }
#endif
    *texture_limit = (int)SDL_GetNumberProperty(SDL_GetRendererProperties(renderer),
        SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 16384);
    r->device = SDL_GetGPURendererDevice(renderer);
    r->format = SDL_GetGPUTextureFormatFromPixelFormat(SDL_PIXELFORMAT_RGBA32);
    if (!r->device) {
        free(r);
        return NULL;
    }
#ifdef SDL_PROP_GPU_DEVICE_READ_ONLY_DEPTH_BOOLEAN
    r->read_only_depth = SDL_GetBooleanProperty(SDL_GetGPUDeviceProperties(r->device),
                                                SDL_PROP_GPU_DEVICE_READ_ONLY_DEPTH_BOOLEAN, false);
#endif
    return r;
}

void r_gpu_profile_enable(RGpu *r, bool enabled)
{
    if (r) r->profile.value.enabled = enabled;
}

const RProfile *r_gpu_profile(const RGpu *r)
{
    return r ? &r->profile.value : NULL;
}

void r_gpu_destroy(RGpu *r)
{
    if (!r) return;
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
    if (r->gl) {
        r_gl_destroy(r->gl);
        free(r);
        return;
    }
#endif
    if (r->previous_draw) SDL_ReleaseGPUFence(r->device, r->previous_draw);
    r_world_destroy(r->world);
    SDL_DestroyTexture(r->shown);
    if (r->target) SDL_ReleaseGPUTexture(r->device, r->target);
    if (r->screen) SDL_ReleaseGPUTexture(r->device, r->screen);
    if (r->raster) SDL_ReleaseGPUTexture(r->device, r->raster);
    if (r->depth) SDL_ReleaseGPUTexture(r->device, r->depth);
    if (r->depth_copy) SDL_ReleaseGPUTexture(r->device, r->depth_copy);
    if (r->box) SDL_ReleaseGPUGraphicsPipeline(r->device, r->box);
    if (r->box_compute) SDL_ReleaseGPUComputePipeline(r->device, r->box_compute);
    if (r->nearest) SDL_ReleaseGPUSampler(r->device, r->nearest);
    if (r->upload) SDL_ReleaseGPUTransferBuffer(r->device, r->upload);
#ifdef R_VULKAN_BUDGET
    if (r->budget_instance) {
        r->destroy_instance(r->budget_instance, NULL);
        SDL_Vulkan_UnloadLibrary();
    }
#endif
    free(r);
}

static const SDL_GPUTextureUsageFlags picture_usage =
    SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;

static bool target_size(RGpu *r, int w, int h, bool storage)
{
    if (r->shown && w == r->w && h == r->h && storage == r->target_storage) return true;
    SDL_DestroyTexture(r->shown);
    if (r->target) SDL_ReleaseGPUTexture(r->device, r->target);
    r->shown = NULL;
    r->w = r->h = 0;
    r->target = texture(r, w, h, picture_usage | (storage ? SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE : 0));
    if (!r->target) return false;
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
    SDL_SetPointerProperty(props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, r->target);
    r->shown = SDL_CreateTextureWithProperties(r->renderer, props);
    SDL_DestroyProperties(props);
    if (!r->shown) return false;
    SDL_SetTextureBlendMode(r->shown, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(r->shown, SDL_SCALEMODE_NEAREST);
    r->w = w;
    r->target_storage = storage;
    r->h = h;
    return true;
}

static SDL_GPUComputePipeline *create_box_compute(RGpu *r)
{
    /* BOX RESOLVE DIAGNOSTIC BEGIN: select fragment for matched A/B captures. */
    const char *compute = SDL_getenv("SHIP3OUT_BOX_COMPUTE");
    if (compute && SDL_strcmp(compute, "0") == 0) return NULL;
    /* BOX RESOLVE DIAGNOSTIC END */
    if (r->format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM ||
        !SDL_GPUTextureSupportsFormat(r->device, r->format, SDL_GPU_TEXTURETYPE_2D,
                                      picture_usage | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE))
        return NULL;
    const RShaderCode *code = r_shader_code(r->device, R_SHADER_CODE(r_box_compute));
    SDL_GPUComputePipeline *pipeline = SDL_CreateGPUComputePipeline(r->device, &(SDL_GPUComputePipelineCreateInfo){
        .code = code->code, .code_size = code->size, .entrypoint = code->entrypoint, .format = code->format,
        .num_samplers = 1, .num_readwrite_storage_textures = 1, .num_uniform_buffers = 1,
        .threadcount_x = 64, .threadcount_y = 1, .threadcount_z = 1 });
    if (!pipeline) SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Using fragment box resolve: %s", SDL_GetError());
    return pipeline;
}

static bool prepare_resolve(RGpu *r, bool storage)
{
    if (!storage && !r->box) {
        SDL_GPUShader *vert = r_shader_create(r->device, R_SHADER_CODE(r_box_vert), (SDL_GPUShaderCreateInfo){
            .stage = SDL_GPU_SHADERSTAGE_VERTEX });
        if (!vert) return false;
        SDL_GPUShader *frag = r_shader_create(r->device, R_SHADER_CODE(r_box_frag), (SDL_GPUShaderCreateInfo){
            .stage = SDL_GPU_SHADERSTAGE_FRAGMENT, .num_samplers = 1, .num_uniform_buffers = 1 });
        if (frag) {
            r->box = SDL_CreateGPUGraphicsPipeline(r->device, &(SDL_GPUGraphicsPipelineCreateInfo){
                .vertex_shader = vert, .fragment_shader = frag, .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
                .target_info = { .num_color_targets = 1,
                    .color_target_descriptions = &(SDL_GPUColorTargetDescription){ .format = r->format } },
            });
            SDL_ReleaseGPUShader(r->device, frag);
        }
        SDL_ReleaseGPUShader(r->device, vert);
        if (!r->box) return false;
    }
    if (!r->nearest) {
        r->nearest = SDL_CreateGPUSampler(r->device, &(SDL_GPUSamplerCreateInfo){
            .min_filter = SDL_GPU_FILTER_NEAREST, .mag_filter = SDL_GPU_FILTER_NEAREST,
            .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
            .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
            .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE });
        if (!r->nearest) return false;
    }
    return true;
}

static bool prepare_attachments(RGpu *r, int w, int h, bool post)
{
    /* Any preparation invalidates the cached box grid until it is committed. */
    r->box_factor = 0;
    const bool resized = w != r->tile_w || h != r->tile_h;
    if ((resized || !post) && r->raster) {
        SDL_ReleaseGPUTexture(r->device, r->raster);
        r->raster = NULL;
    }
    if (resized && r->depth) {
        SDL_ReleaseGPUTexture(r->device, r->depth);
        if (r->depth_copy) SDL_ReleaseGPUTexture(r->device, r->depth_copy);
        r->depth = r->depth_copy = NULL;
    }
    if (post && !r->raster) {
        r->raster = texture(r, w, h, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (!r->raster) goto failed;
    }
    if (!r->depth) {
        r->depth = r_depth_texture(r->device, w, h, r->read_only_depth);
        if (!r->depth) goto failed;
    }
    if (!r->read_only_depth && !r->depth_copy) {
        r->depth_copy = r_depth_texture(r->device, w, h, true);
        if (!r->depth_copy) goto failed;
    }
    r->tile_w = w;
    r->tile_h = h;
    return true;

failed:
    /* Never retain a partial pair or advertise dimensions without usable
     * attachments. The caller decides whether to wait and retry. */
    if (r->raster) SDL_ReleaseGPUTexture(r->device, r->raster);
    if (r->depth) SDL_ReleaseGPUTexture(r->device, r->depth);
    if (r->depth_copy) SDL_ReleaseGPUTexture(r->device, r->depth_copy);
    r->raster = r->depth = r->depth_copy = NULL;
    r->tile_w = r->tile_h = 0;
    return false;
}

static bool prepare_box_attachments(RGpu *r, int w, int h, int factor, int texture_limit)
{
    /* Re-evaluate only when the sample grid changes or the pair is invalid. */
    if (r->raster && r->depth && r->box_w == w && r->box_h == h && r->box_factor == factor)
        return true;
    /* The 4096-raster cap that R has always used: a bigger tile was measured
     * slower here (one 16288x8192 attachment pair cost 35% more per frame
     * than the same raster in 4096 tiles), so the budget only shrinks it. */
    int limit = SDL_max(1, SDL_min(texture_limit, TILE_LIMIT) / factor);
    int tw = SDL_min(w, limit), th = SDL_min(h, limit);
    const uint64_t usual_tiles = (uint64_t)((w + tw - 1) / tw) * ((h + th - 1) / th);
    const int min_w = SDL_max(1, SDL_min(tw, MIN_TILE_SIZE / factor));
    const int min_h = SDL_max(1, SDL_min(th, MIN_TILE_SIZE / factor));
    const int old_w = r->tile_w / factor, old_h = r->tile_h / factor;
    const bool reusable = r->raster && r->depth &&
        r->tile_w % factor == 0 && r->tile_h % factor == 0 &&
        old_w >= min_w && old_w <= tw && old_h >= min_h && old_h <= th;
    uint64_t boxes = UINT64_MAX;
#ifdef R_VULKAN_BUDGET
    uint64_t headroom;
    if (!(reusable && old_w == tw && old_h == th) && vram_headroom(r, &headroom)) {
        /* Four RGBA8-sized tiles (colour, depth and its two sampled copies)
         * plus room for the compositor, the target and driver padding: a
         * quarter of the free device-local memory. Both counts are in output
         * pixels. */
        boxes = headroom / (4 * 16 * factor * factor);
    }
#endif
    /* Halve the longer side until the pair fits the budget. Everything stays
     * in whole output pixels, so tiles keep the resolve's square boxes. */
    while ((uint64_t)tw * th > boxes) {
        if (tw >= th) {
            if (tw <= min_w) break;
            tw = SDL_max(min_w, tw / 2);
        } else {
            if (th <= min_h) break;
            th = SDL_max(min_h, th / 2);
        }
    }
    /* The budget is for new allocations, not for an already resident pair.
     * Keep compatible attachments rather than shrink them because their own
     * memory is counted in heapUsage. Still allow growth when affordable. */
    if (reusable && (uint64_t)old_w * old_h >= (uint64_t)tw * th) {
        tw = old_w;
        th = old_h;
    }
    bool reclaimed = false;
    while (!prepare_attachments(r, tw * factor, th * factor, true)) {
        SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "R box attachments %dx%d failed: %s",
                     tw * factor, th * factor, SDL_GetError());
        /* prepare_attachments released the incomplete pair. SDL defers
         * destruction, so drain pending GPU work before allocating again. */
        if (reclaimed && tw == min_w && th == min_h) return false;
        if (!SDL_WaitForGPUIdle(r->device)) return false;
        /* The first failure may only be due to the old attachments still
         * being resident. Retry once at the same size before shrinking. */
        if (!reclaimed) {
            reclaimed = true;
            continue;
        }
        if (tw >= th) {
            if (tw > min_w) tw = SDL_max(min_w, tw / 2);
            else th = SDL_max(min_h, th / 2);
        } else if (th > min_h) th = SDL_max(min_h, th / 2);
        else tw = SDL_max(min_w, tw / 2);
    }
    r->box_w = w;
    r->box_h = h;
    r->box_factor = factor;
    const uint64_t tiles = (uint64_t)((w + tw - 1) / tw) * ((h + th - 1) / th);
    /* Warn once per selected grid when memory pressure greatly increases
     * the number of passes, without changing the requested sample count. */
    if (tiles >= 4 * usual_tiles)
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "R box raster %dx%d: memory-limited tiles %dx%d, "
                    "%llu tiles instead of %llu; rendering may be slow",
                    w * factor, h * factor, r->tile_w, r->tile_h,
                    (unsigned long long)tiles, (unsigned long long)usual_tiles);
    SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "R box raster %dx%d at %dx, attachments %dx%d, grid %dx%d",
                 w * factor, h * factor, factor, r->tile_w, r->tile_h, tw, th);
    return true;
}

typedef struct { RGpu *gpu; int factor; ColourMode color; } Resolve;

static void resolve_tile(void *context, SDL_GPUCommandBuffer *cmd, SDL_Rect tile)
{
    const Resolve *resolve = context;
    RGpu *r = resolve->gpu;
    const int factor = resolve->factor;
    const uint64_t started = r_profile_clock(&r->profile);
    r_profile_gpu_stage(&r->profile, R_GPU_RESOLVE);
    const SDL_Rect output = { tile.x / factor, tile.y / factor, tile.w / factor, tile.h / factor };
    const int32_t uniform[4] = { factor, resolve->color, output.x, output.y };
    if (r->target_storage) {
        SDL_GPUComputePass *pass = SDL_BeginGPUComputePass(cmd,
            &(SDL_GPUStorageTextureReadWriteBinding){ .texture = r->target }, 1, NULL, 0);
        SDL_BindGPUComputePipeline(pass, r->box_compute);
        SDL_BindGPUComputeSamplers(pass, 0, &(SDL_GPUTextureSamplerBinding){
            .texture = r->raster, .sampler = r->nearest }, 1);
        const int span = factor < 8 ? 8 : 1;
        const int32_t compute_uniform[8] = { factor, resolve->color, output.x, output.y, output.w, output.h, span };
        SDL_PushGPUComputeUniformData(cmd, 0, compute_uniform, sizeof compute_uniform);
        SDL_DispatchGPUCompute(pass, (output.w + span - 1) / span, (output.h + span - 1) / span, 1);
        SDL_EndGPUComputePass(pass);
        r_profile_cpu(&r->profile, R_CPU_RESOLVE, started);
        return;
    }
    if (r->profile.value.enabled) r->profile.value.render_passes++;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &(SDL_GPUColorTargetInfo){
        .texture = r->target, .load_op = tile.x || tile.y ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE,
        .store_op = SDL_GPU_STOREOP_STORE }, 1, NULL);
    SDL_SetGPUScissor(pass, &output);
    SDL_BindGPUGraphicsPipeline(pass, r->box);
    SDL_BindGPUFragmentSamplers(pass, 0, &(SDL_GPUTextureSamplerBinding){
        .texture = r->raster, .sampler = r->nearest }, 1);
    SDL_PushGPUFragmentUniformData(cmd, 0, uniform, sizeof uniform);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    r_profile_cpu(&r->profile, R_CPU_RESOLVE, started);
}

SDL_Texture *r_gpu_draw(RGpu *r, const DecodedScene *scene, RSample sample, int w, int h, int factor, int texture_limit,
                        ColourMode color, int width, int height, float horizontal)
{
    RProfiler *profile = &r->profile;
    r_profile_frame(profile, r->gl ? SDL_GetRendererName(r->renderer) : SDL_GetGPUDeviceDriver(r->device));
    const uint64_t prepared = r_profile_clock(profile);
    if (!scene->field.serial || w <= 0 || h <= 0 || width <= 0 || height <= 0) {
        SDL_SetError("invalid R scene or target size %dx%d", w, h);
        return NULL;
    }
    if (!r->gl && factor > 1 && !r->box_compute_checked) {
        r->box_compute = create_box_compute(r);
        r->box_compute_checked = true;
    }
    const bool storage = factor > 1 && r->box_compute;
    const bool same_target = r->shown && w == r->w && h == r->h && storage == r->target_storage;
    const uint32_t serial = scene->field.serial;
    const uint32_t generation = scene->field.head.flags & SCENE_FIELD_UI ? 0 : scene->field.generation;
    const bool same_world = generation && r->world_generation == generation &&
                            r->resource_epoch == scene->resource_epoch;
    if (same_target && r->serial == serial && r->factor == factor && r->color == color &&
        r->sample.blend == sample.blend && r->horizontal == horizontal &&
        r->sample.hud_clock_ms == sample.hud_clock_ms && r->sample.road_paced == sample.road_paced &&
        r->texture_version == scene->texture_version && r->motion_version == scene->motion_version) {
        profile->value.cache_reused = true;
        if (profile->value.enabled) {
            RProfile *p = &profile->value;
            p->output_w = r->w;
            p->output_h = r->h;
            p->raster_w = r->w * factor;
            p->raster_h = r->h * factor;
            p->tile_w = r->tile_w;
            p->tile_h = r->tile_h;
            p->tiles = (unsigned)((p->raster_w + r->tile_w - 1) / r->tile_w) *
                       (unsigned)((p->raster_h + r->tile_h - 1) / r->tile_h);
            r_profile_cpu(profile, R_CPU_PREPARE, prepared);
            r_profile_finish(profile);
        }
        return r->shown;
    }
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
    if (r->gl) {
        r->shown = r_gl_draw(r->gl, scene, sample, w, h, factor, color, width, height, horizontal, profile);
        if (!r->shown) return NULL;
        r->w = w;
        r->h = h;
        r->tile_w = w * factor;
        r->tile_h = h * factor;
        profile->value.output_w = w;
        profile->value.output_h = h;
        profile->value.raster_w = profile->value.tile_w = r->tile_w;
        profile->value.raster_h = profile->value.tile_h = r->tile_h;
        profile->value.tiles = 1;
        goto submitted;
    }
#endif
    if (!target_size(r, w, h, storage)) return NULL;
    if (!r->world) r->world = r_world_create(r->device, r->format);
    if (!r->world) return NULL;
    const bool post = factor > 1 || color != COLOUR_TRUE;
    if (post && !prepare_resolve(r, storage)) return NULL;
    if (factor > 1) {
        if (!prepare_box_attachments(r, w, h, factor, texture_limit)) return NULL;
    } else {
        if (!prepare_attachments(r, w, h, post)) return NULL;
    }
    if (scene->remastered.screen_faces && !r->screen) {
        r->screen = texture(r, SCENE_VRAM_W / 2, SCENE_VRAM_H / 2,
                            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (!r->screen) return false;
    }
    if (profile->value.enabled) {
        RProfile *p = &profile->value;
        p->output_w = w;
        p->output_h = h;
        p->raster_w = w * factor;
        p->raster_h = h * factor;
        p->tile_w = r->tile_w;
        p->tile_h = r->tile_h;
        p->tiles = (unsigned)((p->raster_w + r->tile_w - 1) / r->tile_w) *
                   (unsigned)((p->raster_h + r->tile_h - 1) / r->tile_h);
    }
    r_profile_cpu(profile, R_CPU_PREPARE, prepared);
    uint64_t encoded = r_profile_clock(profile);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(r->device);
    if (!cmd) return NULL;
    /* OPAQUE DIAGNOSTIC BEGIN */
    r_profile_gpu_begin_opaque(profile, profile->value.tiles * 4 + 8,
                               profile->value.tiles * scene->view_count * R_OPAQUE_GROUPS);
    /* OPAQUE DIAGNOSTIC END */
    if (!same_world) r->screen_display[2] = r->screen_display[3] = 0;
    if (scene->remastered.screen_faces && same_world && same_target && r->serial && r->serial != serial) {
        /* Capture the completed picture before any tile overwrites it. Reuse
         * that sample for all interpolated presents of the new PAL scene. */
        SDL_BlitGPUTexture(cmd, &(SDL_GPUBlitInfo){
            .source = { .texture = r->target, .w = r->w, .h = r->h },
            .destination = { .texture = r->screen, .w = SCENE_VRAM_W / 2, .h = SCENE_VRAM_H / 2 },
            .load_op = SDL_GPU_LOADOP_DONT_CARE, .filter = SDL_GPU_FILTER_LINEAR,
        });
        r->screen_display[0] = r->display[0];
        r->screen_display[1] = r->display[1] & 255;
        r->screen_display[2] = r->display[2];
        r->screen_display[3] = r->display[3];
    }
    Resolve resolve = { r, factor, color };
    const RWorldTarget target = { .texture = post ? r->raster : r->target, .depth = r->depth,
                                   .depth_copy = &r->depth_copy, .read_only_depth = r->read_only_depth,
                                   .w = w * factor, .h = h * factor,
                                   .screen = scene->remastered.screen_faces ? r->screen : NULL,
                                   .screen_display = { r->screen_display[0], r->screen_display[1],
                                                       r->screen_display[2], r->screen_display[3] },
                                   .tile_w = r->tile_w, .tile_h = r->tile_h,
                                   .finish_tile = post ? resolve_tile : NULL, .context = &resolve,
                                   .profile = profile };
    r_profile_cpu(profile, R_CPU_ENCODE, encoded);
    if (!r_world_draw(r->world, cmd, &target, scene, sample, width, height, horizontal)) {
        SDL_CancelGPUCommandBuffer(cmd);
        r_profile_gpu_cancel(profile);
        return NULL;
    }
    encoded = r_profile_clock(profile);
    r_profile_gpu_end(profile);
    /* Submit before waiting so the GPU can start this picture immediately.
     * Retire the previous draw here rather than letting the driver build up
     * a backlog and block a later submission for several frames. */
    SDL_GPUFence *draw = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!draw) {
        r_profile_gpu_cancel(profile);
        return NULL;
    }
    if (r->previous_draw) {
        const bool ready = SDL_WaitForGPUFences(r->device, true, &r->previous_draw, 1);
        SDL_ReleaseGPUFence(r->device, r->previous_draw);
        if (!ready) {
            r->previous_draw = NULL;
            SDL_ReleaseGPUFence(r->device, draw);
            return NULL;
        }
    }
    r->previous_draw = draw;
    r_profile_cpu(profile, R_CPU_SUBMIT, encoded);
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
submitted:
#endif
    if (profile->value.enabled) profile->value.submissions++;
    r->factor = factor;
    r->color = color;
    r->serial = serial;
    r->world_generation = generation;
    r->resource_epoch = scene->resource_epoch;
    memcpy(r->display, scene->field.display, sizeof r->display);
    r->sample = sample;
    r->horizontal = horizontal;
    r->texture_version = scene->texture_version;
    r->motion_version = scene->motion_version;
    r_profile_finish(profile);
    return r->shown;
}

SDL_Texture *r_gpu_video(RGpu *r, uint64_t version, const uint8_t *rgb, int width, int height, int pitch)
{
    RProfiler *profile = &r->profile;
    r_profile_frame(profile, r->gl ? SDL_GetRendererName(r->renderer) : SDL_GetGPUDeviceDriver(r->device));
    const uint64_t prepared = r_profile_clock(profile);
    if (r->shown && !r->serial && r->video_version == version) {
        profile->value.cache_reused = true;
        if (profile->value.enabled) {
            profile->value.output_w = profile->value.raster_w = profile->value.tile_w = width;
            profile->value.output_h = profile->value.raster_h = profile->value.tile_h = height;
            profile->value.tiles = 1;
        }
        r_profile_cpu(profile, R_CPU_PREPARE, prepared);
        r_profile_finish(profile);
        return r->shown;
    }
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
    if (r->gl) {
        r->shown = r_gl_video(r->gl, rgb, width, height, pitch);
        if (!r->shown) return NULL;
        r->serial = 0;
        r->video_version = version;
        profile->value.output_w = profile->value.raster_w = profile->value.tile_w = width;
        profile->value.output_h = profile->value.raster_h = profile->value.tile_h = height;
        profile->value.tiles = 1;
        r_profile_cpu(profile, R_CPU_UPLOAD, prepared);
        r_profile_finish(profile);
        return r->shown;
    }
#endif
    if (!target_size(r, width, height, false)) return NULL;
    if (!r->upload) {
        r->upload = SDL_CreateGPUTransferBuffer(r->device, &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = UPLOAD_BYTES });
        if (!r->upload) return NULL;
    }
    if (profile->value.enabled) {
        RProfile *p = &profile->value;
        p->output_w = p->raster_w = p->tile_w = width;
        p->output_h = p->raster_h = p->tile_h = height;
        p->tiles = 1;
    }
    r_profile_cpu(profile, R_CPU_PREPARE, prepared);
    uint64_t uploaded = r_profile_clock(profile);
    void *upload = SDL_MapGPUTransferBuffer(r->device, r->upload, true);
    if (!upload) return NULL;
    const bool converted = SDL_ConvertPixels(width, height, SDL_PIXELFORMAT_RGB24, rgb, pitch,
                                             SDL_PIXELFORMAT_RGBA32, upload, width * 4);
    SDL_UnmapGPUTransferBuffer(r->device, r->upload);
    if (!converted) return NULL;
    r_profile_cpu(profile, R_CPU_UPLOAD, uploaded);
    uploaded = r_profile_clock(profile);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(r->device);
    if (!cmd) return NULL;
    r_profile_gpu_begin(profile, 4);
    r_profile_gpu_stage(profile, R_GPU_UPLOAD);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_UploadToGPUTexture(copy, &(SDL_GPUTextureTransferInfo){ .transfer_buffer = r->upload },
        &(SDL_GPUTextureRegion){ .texture = r->target, .w = (Uint32)width, .h = (Uint32)height, .d = 1 }, true);
    SDL_EndGPUCopyPass(copy);
    r_profile_cpu(profile, R_CPU_UPLOAD, uploaded);
    uploaded = r_profile_clock(profile);
    r_profile_gpu_end(profile);
    if (!SDL_SubmitGPUCommandBuffer(cmd)) {
        r_profile_gpu_cancel(profile);
        return NULL;
    }
    r_profile_cpu(profile, R_CPU_SUBMIT, uploaded);
    if (profile->value.enabled) profile->value.submissions++;
    r->serial = 0;
    r->video_version = version;
    r_profile_finish(profile);
    return r->shown;
}

static bool read_target(RGpu *r, const char *path, uint32_t *crc)
{
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
    if (r->gl) return r_gl_read(r->gl, path, crc);
#endif
    if (!r->target) return SDL_SetError("R has drawn nothing yet");
    const Uint32 bytes = (Uint32)r->w * (Uint32)r->h * 4;
    SDL_GPUTransferBuffer *download = SDL_CreateGPUTransferBuffer(r->device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = bytes });
    if (!download) return false;
    bool ok = false;
    SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(r->device);
    if (commands) {
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(commands);
        SDL_DownloadFromGPUTexture(copy,
            &(SDL_GPUTextureRegion){ .texture = r->target, .w = (Uint32)r->w, .h = (Uint32)r->h, .d = 1 },
            &(SDL_GPUTextureTransferInfo){ .transfer_buffer = download });
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        if (fence && SDL_WaitForGPUFences(r->device, true, &fence, 1)) {
            const uint8_t *rgba = SDL_MapGPUTransferBuffer(r->device, download, false);
            if (rgba) {
                if (crc) {
                    *crc = SDL_crc32(0, rgba, bytes);
                    ok = true;
                } else {
                    ok = ship_shot_png(path, r->w, r->h, 4, rgba);
                    if (!ok) SDL_SetError("cannot write %s", path);
                }
                SDL_UnmapGPUTransferBuffer(r->device, download);
            }
        }
        SDL_ReleaseGPUFence(r->device, fence);
    }
    SDL_ReleaseGPUTransferBuffer(r->device, download);
    return ok;
}

bool r_gpu_shot(RGpu *r, const char *path)
{
    return read_target(r, path, NULL);
}

bool r_gpu_check_redraw(RGpu *r, uint32_t *crc)
{
    /* The next submission must exercise the renderer, not reuse this target. */
    r->serial = 0;
    return read_target(r, NULL, crc);
}
