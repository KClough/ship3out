#include "r_track.h"
#include "r_shader.h"
#include "r_track_indices.h"
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
#include "r_gl_api.h"
#endif

#include <stdlib.h>
#include <string.h>

enum {
    STRIP_VERTICES = SCENE_TRACK_TILES * 4, STRIP_INDICES = SCENE_TRACK_TILES * 6,
    BATCH_VERTICES = 6, BATCH_INDICES = 12,
    STRIP_TRIANGLES = STRIP_INDICES / 3,
    BANK_BYTES = SCENE_TRACK_BANKS * SCENE_TRACK_TILES * 3 * sizeof(uint32_t),
    CHUNK_MESHES = 16,
    GL_CHUNK_MESHES = 4,
};
#define STRIP (1u << 31)

typedef struct { uint32_t first, revision, surface; } TrackMesh;
/* Mesh slots are shared by all views. Strip materials are per view; the
 * authored circuit-batch materials are static for a circuit. */
typedef struct { uint32_t bank, rgb, shadows, motion; } TrackSurface;
typedef struct { uint32_t vertex, index; } TrackVisible;
typedef struct { SceneBounds box; uint32_t first, count; bool dirty; } TrackChunk;
typedef struct { uint32_t mesh, revision; } TrackSlot;
typedef struct { uint32_t first, end; } SurfaceSpan;
_Static_assert(SCENE_SHIP_COUNT <= 16 && sizeof(TrackSurface) == 16 && sizeof(RShadowProjection) == 64,
               "GPU track and shadow storage layout");

/* Uploads staged by r_track_prepare. They are recorded into the world's
 * copy pass, so a new scene costs one copy pass and one barrier. */
typedef struct {
    SDL_GPUBuffer *old;
    size_t patch_count;
    uint32_t old_count, visible_count, visibility_bytes, surface_bytes, bank_offset, geometry_offset;
    uint32_t surface_spans;
    bool active, update_banks;
} TrackPending;

struct RTrack {
    SDL_GPUDevice *device;
    SDL_GPUComputePipeline *expand;
    SDL_GPUBuffer *vertices, *indices, *visibility, *surfaces, *banks;
    SDL_GPUTransferBuffer *upload;
    uint32_t vertex_cap, index_cap, visibility_cap, surface_cap, upload_cap;
    TrackMesh *meshes;
    RTrackVertex *cpu;
    uint32_t vertex_count, surface_count, serial, generation;
    uint64_t resource_epoch, bank_version;
    RTrackRange ranges[SCENE_VIEWS_MAX];
    TrackChunk *chunks;
    RGap *gaps;
    uint32_t chunk_cap, chunk_start[SCENE_VIEWS_MAX + 1];
    uint32_t *draw_first;
    const SceneDraw **patches;
    size_t draw_cap, patch_cap;
    /* Keep the exact mesh stream behind the GPU indices. Surface
     * slots are view-local and can change independently of that stream. */
    TrackSlot *order;
    uint32_t order_count, order_cap, view_count;
    uint32_t view_slots[SCENE_VIEWS_MAX];
    bool full_world;
    TrackSurface *saved;
    uint32_t saved_cap;
    SurfaceSpan *spans;
    uint16_t shadow_receivers[SCENE_MESH_BATCH / 2];
    TrackPending pending;
};

RTrack *r_track_create(SDL_GPUDevice *device)
{
    RTrack *track = calloc(1, sizeof *track);
    if (!track) { SDL_OutOfMemory(); return NULL; }
    track->device = device;
    if (!device) return track;
    const RShaderCode *code = r_shader_code(device, R_SHADER_CODE(r_track_indices));
    track->expand = SDL_CreateGPUComputePipeline(device, &(SDL_GPUComputePipelineCreateInfo){
        .code = code->code, .code_size = code->size, .entrypoint = code->entrypoint,
        .format = code->format, .num_readonly_storage_buffers = 1, .num_readwrite_storage_buffers = 1,
        .num_uniform_buffers = 1, .threadcount_x = STRIP_TRIANGLES, .threadcount_y = 1, .threadcount_z = 1 });
    if (!track->expand) { free(track); return NULL; }
    return track;
}

void r_track_destroy(RTrack *track)
{
    if (!track) return;
    if (track->vertices) SDL_ReleaseGPUBuffer(track->device, track->vertices);
    if (track->indices) SDL_ReleaseGPUBuffer(track->device, track->indices);
    if (track->visibility) SDL_ReleaseGPUBuffer(track->device, track->visibility);
    if (track->expand) SDL_ReleaseGPUComputePipeline(track->device, track->expand);
    free(track->cpu);
    if (track->surfaces) SDL_ReleaseGPUBuffer(track->device, track->surfaces);
    if (track->banks) SDL_ReleaseGPUBuffer(track->device, track->banks);
    if (track->upload) SDL_ReleaseGPUTransferBuffer(track->device, track->upload);
    if (track->pending.old) SDL_ReleaseGPUBuffer(track->device, track->pending.old);
    free(track->meshes);
    free(track->draw_first);
    free(track->patches);
    free(track->order);
    free(track->spans);
    free(track->chunks);
    free(track->gaps);
    free(track->saved);
    free(track);
}

/* Store exact sixteenths of world units. Keeping the integer part separate
 * lets the vertex shader subtract the camera before conversion to float. */
static void point(RTrackVertex *out, const SceneMesh *mesh, const int weights[4])
{
    out->fraction = 0;
    for (unsigned a = 0; a < 3; a++) {
        int64_t n = 0;
        for (unsigned k = 0; k < 4; k++) n += (int64_t)mesh->xyz[k][a] * weights[k];
        int64_t whole = n / 16;
        int frac = n % 16;
        if (frac < 0) { whole--; frac += 16; }
        out->xyz[a] = (int32_t)whole;
        out->fraction |= (uint32_t)frac << (4 * a);
    }
}

static void build_strip(RTrackVertex *out, const SceneMesh *mesh, uint32_t surface, const DecodedTrackMotion *motion)
{
    RTrackVertex grid[5][5];
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 5; x++) {
            const int weights[4] = { (4 - x) * (4 - y), x * (4 - y), (4 - x) * y, x * y };
            point(&grid[y][x], mesh, weights);
            if (motion->serial) {
                int32_t delta = 0;
                for (unsigned k = 0; k < 4; k++) delta += motion->delta_y[k] * weights[k];
                /* Low 12 bits hold the current XYZ fractions. The spare
                 * signed bits hold the previous-minus-current Y in sixteenths. */
                grid[y][x].fraction |= (uint32_t)delta << 12;
            }
            grid[y][x].surface = surface;
            grid[y][x].uv = 0;
            grid[y][x].material = STRIP;
        }
    for (unsigned y = 0; y < 4; y++)
        for (unsigned x = 0; x < 4; x++)
            for (unsigned k = 0; k < 4; k++) {
                const unsigned corner = (y * 4 + x) * 4 + k;
                out[corner] = grid[y + k / 2][x + k % 2];
                out[corner].uv = corner;
            }
}

static void build_batch(RTrackVertex *out, const SceneMesh *mesh, const SceneDraw *draw)
{
    const uint32_t material = (draw->tpage & 511u) | (draw->clut & 32767u) << 9 | (uint32_t)draw->flags << 24;
    for (int i = 0; i < BATCH_VERTICES; i++) {
        const unsigned a = i < 5 ? 0 : 2, b = i < 5 ? 1 : 2;
        const unsigned t = i < 5 ? i : 0;
        int weights[4] = { 0 };
        weights[a] = (4 - t) * 4;
        weights[b] += t * 4;
        point(out + i, mesh, weights);
        out[i].surface = 0;
        for (unsigned c = 0; c < 3; c++)
            out[i].surface |= (uint32_t)((draw->color[a][c] * (4 - t) + draw->color[b][c] * t) / 4) << (8 * c);
        const uint32_t u = (draw->uv[a] & 255u) * (4 - t) + (draw->uv[b] & 255u) * t;
        const uint32_t v = (draw->uv[a] >> 8) * (4 - t) + (draw->uv[b] >> 8) * t;
        out[i].uv = u | v << 10;
        out[i].material = material;
    }
}

static uint32_t grown(uint32_t size, uint32_t want)
{
    uint32_t cap = size ? size : 4096;
    while (cap < want) cap *= 2;
    return cap;
}

static SDL_GPUBuffer *create_buffer(RTrack *track, uint32_t cap, SDL_GPUBufferUsageFlags usage)
{
    return SDL_CreateGPUBuffer(track->device, &(SDL_GPUBufferCreateInfo){ .usage = usage, .size = cap });
}

static bool scratch(RTrack *track, uint32_t indices, uint32_t visibility, uint32_t surfaces, uint32_t bytes)
{
    if (indices > track->index_cap) {
        if (track->indices) SDL_ReleaseGPUBuffer(track->device, track->indices);
        track->index_cap = grown(track->index_cap, indices);
        track->indices = create_buffer(track, track->index_cap, SDL_GPU_BUFFERUSAGE_INDEX |
                                      SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE);
        if (!track->indices) return false;
    }
    if (visibility > track->visibility_cap) {
        if (track->visibility) SDL_ReleaseGPUBuffer(track->device, track->visibility);
        track->visibility_cap = grown(track->visibility_cap, visibility);
        track->visibility = create_buffer(track, track->visibility_cap, SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ);
        if (!track->visibility) return false;
    }
    if (surfaces > track->surface_cap) {
        if (track->surfaces) SDL_ReleaseGPUBuffer(track->device, track->surfaces);
        track->surface_cap = grown(track->surface_cap, surfaces);
        if (!(track->surfaces = create_buffer(track, track->surface_cap, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ))) return false;
    }
    if (bytes > track->upload_cap) {
        if (track->upload) SDL_ReleaseGPUTransferBuffer(track->device, track->upload);
        track->upload_cap = grown(track->upload_cap, bytes);
        track->upload = SDL_CreateGPUTransferBuffer(track->device, &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = track->upload_cap });
        if (!track->upload) return false;
    }
    return true;
}

static void upload(SDL_GPUCopyPass *copy, RTrack *track, uint32_t src, SDL_GPUBuffer *buffer,
                   uint32_t dst, uint32_t bytes, bool cycle)
{
    SDL_UploadToGPUBuffer(copy, &(SDL_GPUTransferBufferLocation){ track->upload, src },
        &(SDL_GPUBufferRegion){ buffer, dst, bytes }, cycle);
}

static void shadow_receivers(RTrack *track, const DecodedView *view, bool clear)
{
    for (unsigned ship = 0; ship < SCENE_SHIP_COUNT; ship++) {
        const SceneShadow *shadow = &view->shadows[ship];
        if (!shadow->head.type) continue;
        for (unsigned i = 0; i < SCENE_SHADOW_SECTIONS; i++) {
            const unsigned end = (unsigned)shadow->first[i] + shadow->count[i];
            for (unsigned face = shadow->first[i]; face < end; face++) {
                if (clear) track->shadow_receivers[face] = 0;
                else track->shadow_receivers[face] |= (uint16_t)(1u << ship);
            }
        }
    }
}

static TrackSurface strip_surface(const RTrack *track, const DecodedScene *scene, const SceneDraw *draw)
{
    return (TrackSurface){
        draw->bank | (uint32_t)draw->pad_pulse << 16,
        draw->color[0][0] | (uint32_t)draw->color[0][1] << 8 | (uint32_t)draw->color[0][2] << 16,
        /* Shadows wrap onto the borders; engine reflections stay on the floor. */
        track->shadow_receivers[draw->mesh / 2] |
            ((draw->flags & SCENE_DRAW_FLOOR) ? (draw->mesh / 2 + 1) << 16 : 0),
        scene->track_motion[draw->mesh].serial };
}

/* Coalesce only adjacent edits. A pair of distant shadow receivers or
 * pulsing pads must not invalidate the static floor between them. */
static uint32_t changed_surfaces(RTrack *track, const DecodedScene *scene, uint32_t *bytes)
{
    uint32_t count = 0;
    for (unsigned v = 0; v < scene->view_count; v++) {
        const DecodedView *view = &scene->views[v];
        shadow_receivers(track, view, false);
        for (size_t i = view->first; i < view->sky_first; i++) {
            const SceneDraw *draw = &scene->draws[i];
            if (draw->mesh >= SCENE_MESH_BATCH) continue;
            const uint32_t slot = track->ranges[v].surface_base + track->meshes[draw->mesh].surface;
            const TrackSurface surface = strip_surface(track, scene, draw);
            if (!track->device) {
                track->saved[slot] = surface;
                continue;
            }
            if (!memcmp(&track->saved[slot], &surface, sizeof surface)) continue;
            track->saved[slot] = surface;
            *bytes += sizeof surface;
            if (count && track->spans[count - 1].end == slot) ++track->spans[count - 1].end;
            else track->spans[count++] = (SurfaceSpan){slot, slot + 1};
        }
        shadow_receivers(track, view, true);
    }
    return count;
}

/* Both tessellators use convex weights. The authored corners, including
 * both endpoints of a moving strip, bound every generated vertex. */
static bool build_chunks(RTrack *track, const DecodedScene *scene, uint32_t visible, bool reuse)
{
    const unsigned span = track->device ? CHUNK_MESHES : GL_CHUNK_MESHES;
    const uint32_t needed = visible / span + scene->view_count;
    if (needed > track->chunk_cap) {
        TrackChunk *chunks = realloc(track->chunks, needed * sizeof *chunks);
        if (!chunks) return SDL_OutOfMemory();
        track->chunks = chunks;
        RGap *gaps = realloc(track->gaps, needed * (track->device ? 1 : 2) * sizeof *gaps);
        if (!gaps) return SDL_OutOfMemory();
        track->gaps = gaps;
        track->chunk_cap = needed;
    }
    uint32_t n = 0;
    for (unsigned v = 0; v < scene->view_count; ++v) {
        const DecodedView *view = &scene->views[v];
        uint32_t index = track->ranges[v].first;
        track->chunk_start[v] = n;
        for (size_t i = view->first; i < view->sky_first;) {
            TrackChunk *chunk = &track->chunks[n++];
            const size_t end = SDL_min(i + span, view->sky_first);
            if (reuse && !chunk->dirty) {
                index += chunk->count;
                i = end;
                continue;
            }
            chunk->dirty = false;
            chunk->first = index;
            for (; i < end; ++i) {
                const SceneDraw *draw = &scene->draws[i];
                const SceneMesh *mesh = &scene->meshes[draw->mesh];
                const bool strip = draw->mesh < SCENE_MESH_BATCH;
                for (unsigned k = 0; k < draw->corners; ++k) {
                    for (unsigned a = 0; a < 3; ++a) {
                        const int32_t p = mesh->xyz[k][a];
                        int32_t old = p;
                        if (strip && a == 1 && scene->track_motion[draw->mesh].serial)
                            old += scene->track_motion[draw->mesh].delta_y[k];
                        const bool init = !k && index == chunk->first;
                        if (init || SDL_min(p, old) < chunk->box.lo[a]) chunk->box.lo[a] = SDL_min(p, old);
                        if (init || SDL_max(p, old) > chunk->box.hi[a]) chunk->box.hi[a] = SDL_max(p, old);
                    }
                }
                index += strip ? STRIP_INDICES : BATCH_INDICES;
            }
            chunk->count = index - chunk->first;
        }
    }
    track->chunk_start[scene->view_count] = n;
    return true;
}

RGaps r_track_cull(RTrack *track, unsigned view, const RTrackCamera *camera)
{
    if ((!track->full_world && track->device) || !track->ranges[view].count) return (RGaps){0};
    float row[3][4] = {0};
    for (unsigned a = 0; a < 3; ++a)
        for (unsigned k = 0; k < 3; ++k)
            row[a][k] = camera->row[a][k] * (a == 1 ? camera->row[1][3] : 1) / 4096;
    row[2][3] = camera->row[2][3];
    const RFrustum frustum = r_frustum(camera->projection, row);
    RGaps gaps = { .items = track->gaps + track->chunk_start[view] };
    for (uint32_t i = track->chunk_start[view]; i < track->chunk_start[view + 1]; ++i) {
        const TrackChunk *chunk = &track->chunks[i];
        float lo[3], hi[3];
        for (unsigned a = 0; a < 3; ++a) {
            lo[a] = ((int64_t)chunk->box.lo[a] + camera->origin[a]) * 0.5f;
            hi[a] = ((int64_t)chunk->box.hi[a] + camera->origin[a]) * 0.5f;
        }
        if (r_outside(&frustum, lo, hi)) r_skip(&gaps, chunk->first, chunk->count);
    }
    return gaps;
}

bool r_track_prepare(RTrack *track, const DecodedScene *scene)
{
    /* Staged work from a frame that failed before its copy pass is dropped
     * with that frame's command buffer. */
    const bool reset = track->pending.active || scene->resource_epoch != track->resource_epoch ||
                       scene->generation != track->generation;
    if (track->pending.old) SDL_ReleaseGPUBuffer(track->device, track->pending.old);
    memset(&track->pending, 0, sizeof track->pending);
    if (!reset && track->serial == scene->draw_version && track->full_world == scene->full_world) return true;
    track->serial = scene->draw_version;
    track->generation = scene->generation;
    track->resource_epoch = scene->resource_epoch;
    if (!track->meshes) {
        track->meshes = calloc(SCENE_MESH_SKY, sizeof *track->meshes);
        if (!track->meshes) return SDL_OutOfMemory();
    } else if (reset) {
        memset(track->meshes, 0, SCENE_MESH_SKY * sizeof *track->meshes);
    }
    if (reset) track->vertex_count = track->surface_count = 0;
    const uint32_t old_count = track->vertex_count;
    uint32_t patched = 0, index_count = 0, visible_count = 0;
    size_t patch_count = 0;
    for (unsigned v = 0; v < scene->view_count; v++)
        visible_count += scene->views[v].sky_first - scene->views[v].first;
    const uint32_t old_surfaces = track->surface_count;
    const bool same_views = !reset && track->order_count && track->view_count == scene->view_count;
    bool reuse = same_views && track->full_world == scene->full_world && track->order_count == visible_count;
    track->full_world = scene->full_world;
    track->view_count = scene->view_count;
    track->order_count = visible_count;
    if (!visible_count) {
        memset(track->ranges, 0, sizeof track->ranges);
        return true;
    }
    if (visible_count > track->order_cap) {
        const uint32_t cap = grown(track->order_cap, visible_count);
        TrackSlot *order = realloc(track->order, cap * sizeof *order);
        if (!order) return SDL_OutOfMemory();
        track->order = order;
        if (track->device) {
            SurfaceSpan *spans = realloc(track->spans, cap * sizeof *spans);
            if (!spans) return SDL_OutOfMemory();
            track->spans = spans;
        }
        track->order_cap = cap;
    }
    if (scene->draw_count > track->draw_cap) {
        size_t cap = track->draw_cap ? track->draw_cap : 512;
        while (cap < scene->draw_count) cap *= 2;
        uint32_t *first = realloc(track->draw_first, cap * sizeof *first);
        if (!first) return SDL_OutOfMemory();
        track->draw_first = first;
        track->draw_cap = cap;
    }
    /* GL can skip offscreen work even in a changing retail visibility list. */
    const bool cull = scene->full_world || !track->device;
    uint32_t ordinal = 0;
    for (unsigned v = 0; v < scene->view_count; v++) {
        const DecodedView *view = &scene->views[v];
        const uint32_t slots = view->sky_first - view->first;
        if (track->view_slots[v] != slots) reuse = false;
        track->view_slots[v] = slots;
        track->ranges[v].first = index_count;
        for (size_t i = view->first; i < view->sky_first; i++) {
            const SceneDraw *draw = &scene->draws[i];
            /* Sky draws can shift the absolute draw numbers between views
             * without changing the concatenated track index stream. */
            const uint32_t revision = scene->meshes[draw->mesh].revision;
            if (reuse) {
                TrackSlot *slot = &track->order[ordinal];
                if (slot->mesh != draw->mesh) reuse = false;
                else if (cull && slot->revision != revision) {
                    /* Mesh slots can occur in both views. Refit every
                     * affected chunk, but stage the new vertices once. */
                    const unsigned span = track->device ? CHUNK_MESHES : GL_CHUNK_MESHES;
                    const uint32_t chunk = track->chunk_start[v] + (i - view->first) / span;
                    track->chunks[chunk].dirty = true;
                    slot->revision = revision;
                }
            }
            if (!track->device) track->order[ordinal] = (TrackSlot){draw->mesh, revision};
            ++ordinal;
            if (!track->device || (draw->flags & SCENE_DRAW_SEMI)) track->draw_first[i] = index_count;
            const bool strip = draw->mesh < SCENE_MESH_BATCH;
            const uint32_t vertices = strip ? STRIP_VERTICES : BATCH_VERTICES;
            TrackMesh *mesh = &track->meshes[draw->mesh];
            index_count += strip ? STRIP_INDICES : BATCH_INDICES;
            if (mesh->revision == revision) continue;
            if (!mesh->revision) {
                mesh->first = track->vertex_count;
                track->vertex_count += vertices;
                /* GL also needs a dense cache key for each circuit batch. */
                if (strip || !track->device) mesh->surface = track->surface_count++;
            }
            mesh->revision = revision;
            if (patch_count == track->patch_cap) {
                const size_t cap = track->patch_cap ? track->patch_cap * 2 : 128;
                const SceneDraw **patches = realloc(track->patches, cap * sizeof *patches);
                if (!patches) return SDL_OutOfMemory();
                track->patches = patches;
                track->patch_cap = cap;
            }
            track->patches[patch_count++] = draw;
            patched += vertices;
        }
        track->ranges[v].count = index_count - track->ranges[v].first;
    }
    if (cull && (!reuse || patch_count) && !build_chunks(track, scene, visible_count, reuse)) return false;
    for (unsigned v = 0; v < scene->view_count; v++)
        track->ranges[v].surface_base = v * track->surface_count;
    const uint32_t vertex_bytes = track->vertex_count * sizeof(RTrackVertex);
    const uint32_t index_bytes = index_count * sizeof(uint32_t);
    const uint32_t visibility_bytes = reuse ? 0 : visible_count * sizeof(TrackVisible);
    const uint32_t surface_size = SDL_max(track->surface_count * scene->view_count, 1) * sizeof(TrackSurface);
    if (surface_size > track->saved_cap) {
        const uint32_t cap = grown(track->saved_cap, surface_size);
        TrackSurface *saved = realloc(track->saved, cap);
        if (!saved) return SDL_OutOfMemory();
        track->saved = saved;
        track->saved_cap = cap;
    }
    /* A retail list can change every substep. Its order only invalidates
     * the index stream, not the resident per-view material slots. */
    const bool rebuild = !same_views || old_surfaces != track->surface_count;
    if (rebuild && track->device) memset(track->saved, 0, surface_size);
    uint32_t surface_bytes = 0;
    uint32_t spans = changed_surfaces(track, scene, &surface_bytes);
    if (!track->device) {
        if (vertex_bytes > track->vertex_cap) {
            const uint32_t cap = grown(track->vertex_cap, vertex_bytes);
            RTrackVertex *cpu = realloc(track->cpu, cap);
            if (!cpu) return SDL_OutOfMemory();
            track->cpu = cpu;
            track->vertex_cap = cap;
        }
        for (size_t i = 0; i < patch_count; ++i) {
            const SceneDraw *draw = track->patches[i];
            const TrackMesh *slot = &track->meshes[draw->mesh];
            const SceneMesh *mesh = &scene->meshes[draw->mesh];
            if (draw->mesh < SCENE_MESH_BATCH)
                build_strip(track->cpu + slot->first, mesh, slot->surface, &scene->track_motion[draw->mesh]);
            else
                build_batch(track->cpu + slot->first, mesh, draw);
        }
        return true;
    }
    if (rebuild) {
        spans = 0;
        surface_bytes = surface_size;
    }
    const bool update_banks = reset || !track->banks || track->bank_version != scene->track_bank_version;
    if (reuse && !spans && !patch_count && !update_banks) return true;
    if (!track->banks && !(track->banks = create_buffer(track, BANK_BYTES, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ)))
        return false;
    const uint32_t bank_offset = visibility_bytes + surface_bytes;
    const uint32_t geometry_offset = bank_offset + (update_banks ? BANK_BYTES : 0);
    if (!scratch(track, index_bytes, visibility_bytes, surface_size, geometry_offset + patched * sizeof(RTrackVertex)))
        return false;
    uint8_t *mapped = SDL_MapGPUTransferBuffer(track->device, track->upload, true);
    if (!mapped) return false;
    if (rebuild) {
        memcpy(mapped + visibility_bytes, track->saved, surface_size);
    } else {
        TrackSurface *dst = (void *)(mapped + visibility_bytes);
        for (uint32_t i = 0; i < spans; i++) {
            const SurfaceSpan span = track->spans[i];
            memcpy(dst, track->saved + span.first, (span.end - span.first) * sizeof *dst);
            dst += span.end - span.first;
        }
    }
    if (!reuse) {
        TrackVisible *visible = (void *)mapped;
        ordinal = 0;
        for (unsigned v = 0; v < scene->view_count; v++) {
            const DecodedView *view = &scene->views[v];
            uint32_t index = track->ranges[v].first;
            for (size_t i = view->first; i < view->sky_first; i++) {
                const SceneDraw *draw = &scene->draws[i];
                const TrackMesh *mesh = &track->meshes[draw->mesh];
                const bool strip = draw->mesh < SCENE_MESH_BATCH;
                track->order[ordinal++] = (TrackSlot){draw->mesh, mesh->revision};
                *visible++ = (TrackVisible){ mesh->first | (strip ? STRIP : 0), index };
                index += strip ? STRIP_INDICES : BATCH_INDICES;
            }
        }
    }
    if (update_banks) {
        uint32_t *tiles = (void *)(mapped + bank_offset);
        for (unsigned b = 0; b < SCENE_TRACK_BANKS; b++) {
            if (!scene->bank_present[b]) {
                memset(tiles, 0, SCENE_TRACK_TILES * 3 * sizeof *tiles);
                tiles += SCENE_TRACK_TILES * 3;
                continue;
            }
            for (unsigned t = 0; t < SCENE_TRACK_TILES; t++) {
                const SceneTextureTile *tile = &scene->track_banks[b][t];
                *tiles++ = (tile->tpage & 511u) | (tile->clut & 32767u) << 9 | SCENE_DRAW_TEXTURED << 24;
                *tiles++ = tile->uv[0] | (uint32_t)tile->uv[1] << 16;
                *tiles++ = tile->uv[2] | (uint32_t)tile->uv[3] << 16;
            }
        }
        track->bank_version = scene->track_bank_version;
    }
    RTrackVertex *pending = (void *)(mapped + geometry_offset);
    for (size_t i = 0; i < patch_count; i++) {
        const SceneDraw *draw = track->patches[i];
        const SceneMesh *mesh = &scene->meshes[draw->mesh];
        if (draw->mesh < SCENE_MESH_BATCH) {
            build_strip(pending, mesh, track->meshes[draw->mesh].surface, &scene->track_motion[draw->mesh]);
            pending += STRIP_VERTICES;
        } else {
            build_batch(pending, mesh, draw);
            pending += BATCH_VERTICES;
        }
    }
    SDL_UnmapGPUTransferBuffer(track->device, track->upload);

    SDL_GPUBuffer *old = NULL;
    if (vertex_bytes > track->vertex_cap) {
        const uint32_t cap = grown(track->vertex_cap, vertex_bytes);
        SDL_GPUBuffer *expanded = create_buffer(track, cap, SDL_GPU_BUFFERUSAGE_VERTEX);
        if (!expanded) return false;
        old = track->vertices;
        track->vertices = expanded;
        track->vertex_cap = cap;
    }
    track->pending = (TrackPending){
        .old = old, .patch_count = patch_count, .old_count = old_count, .visible_count = reuse ? 0 : visible_count,
        .surface_spans = spans,
        .visibility_bytes = visibility_bytes, .surface_bytes = surface_bytes, .bank_offset = bank_offset,
        .geometry_offset = geometry_offset, .active = true, .update_banks = update_banks };
    return true;
}

bool r_track_pending(const RTrack *track)
{
    return track->pending.active;
}

void r_track_upload(RTrack *track, SDL_GPUCopyPass *copy)
{
    if (!track->pending.active) return;
    const uint32_t visibility_bytes = track->pending.visibility_bytes;
    const size_t patch_count = track->pending.patch_count;
    if (track->pending.old_count && track->pending.old)
        SDL_CopyGPUBufferToBuffer(copy, &(SDL_GPUBufferLocation){ .buffer = track->pending.old },
            &(SDL_GPUBufferLocation){ .buffer = track->vertices },
            track->pending.old_count * sizeof(RTrackVertex), false);
    if (visibility_bytes)
        upload(copy, track, 0, track->visibility, 0, visibility_bytes, true);
    if (!track->pending.surface_spans && track->pending.surface_bytes) {
        upload(copy, track, visibility_bytes, track->surfaces, 0, track->pending.surface_bytes, true);
    } else {
        /* Partial updates must preserve the untouched slots in the same buffer. */
        uint32_t src = visibility_bytes;
        for (uint32_t i = 0; i < track->pending.surface_spans; i++) {
            const SurfaceSpan span = track->spans[i];
            const uint32_t offset = span.first * sizeof(TrackSurface);
            const uint32_t bytes = (span.end - span.first) * sizeof(TrackSurface);
            upload(copy, track, src, track->surfaces, offset, bytes, false);
            src += bytes;
        }
    }
    if (track->pending.update_banks)
        upload(copy, track, track->pending.bank_offset, track->banks, 0, BANK_BYTES, true);
    uint32_t source = track->pending.geometry_offset;
    for (size_t i = 0; i < patch_count;) {
        const uint32_t id = track->patches[i++]->mesh;
        const uint32_t first = track->meshes[id].first;
        uint32_t n = id < SCENE_MESH_BATCH ? STRIP_VERTICES : BATCH_VERTICES;
        /* Newly encountered slots are usually consecutive. Coalesce them. */
        while (i < patch_count) {
            const uint32_t next = track->patches[i]->mesh;
            if (track->meshes[next].first != first + n) break;
            n += next < SCENE_MESH_BATCH ? STRIP_VERTICES : BATCH_VERTICES;
            i++;
        }
        const uint32_t bytes = n * sizeof(RTrackVertex);
        upload(copy, track, source, track->vertices, first * sizeof(RTrackVertex), bytes, false);
        source += bytes;
    }
}

void r_track_expand(RTrack *track, SDL_GPUCommandBuffer *cmd)
{
    if (!track->pending.active) return;
    const uint32_t visible_count = track->pending.visible_count;
    if (track->pending.old) SDL_ReleaseGPUBuffer(track->device, track->pending.old);
    memset(&track->pending, 0, sizeof track->pending);
    if (!visible_count) return;

    /* Disjoint ranges preserve stream order regardless of dispatch order.
     * A bounded X axis also covers scenes with more than 65535 visible faces.
     * The shader gets the row width as data: HLSL has no gl_NumWorkGroups. */
    SDL_GPUComputePass *expand = SDL_BeginGPUComputePass(cmd, NULL, 0,
        &(SDL_GPUStorageBufferReadWriteBinding){ .buffer = track->indices, .cycle = true }, 1);
    SDL_BindGPUComputePipeline(expand, track->expand);
    SDL_BindGPUComputeStorageBuffers(expand, 0, &track->visibility, 1);
    const uint32_t columns = SDL_min(visible_count, 4096u);
    const uint32_t grid[2] = { visible_count, columns };
    SDL_PushGPUComputeUniformData(cmd, 0, grid, sizeof grid);
    SDL_DispatchGPUCompute(expand, columns, (visible_count + columns - 1) / columns, 1);
    SDL_EndGPUComputePass(expand);
}

void r_track_bind(const RTrack *track, SDL_GPURenderPass *pass)
{
    SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding){ .buffer = track->vertices }, 1);
    SDL_BindGPUIndexBuffer(pass, &(SDL_GPUBufferBinding){ .buffer = track->indices }, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_BindGPUVertexStorageBuffers(pass, 0, (SDL_GPUBuffer *const[]){ track->surfaces, track->banks }, 2);
}

void r_track_shadows(RShadowProjection out[SCENE_SHIP_COUNT], const SceneView *projection,
                     const DecodedView *view, const DecodedView *previous, const SceneRaceMotion *motion, float blend)
{
    /* A ship without a live pose still uses the same PAL endpoint pair as
     * its hull; advance both on the published substep. */
    if (motion->steps > 1) blend = (float)motion->phase / motion->steps;
    for (unsigned ship = 0; ship < SCENE_SHIP_COUNT; ship++) {
        const SceneShadow *shadow = &view->shadows[ship];
        if (!shadow->head.type) continue;
        const SceneShadow *old = &previous->shadows[ship];
        const SceneRacePose *live = scene_live_pose(motion, ship);
        const bool live_step = live && (motion->phase || live->pitch_fraction);
        float center[3], axis[2][3], normal[3];
        if (live_step) scene_shadow_axes(axis, shadow, live);
        for (unsigned a = 0; a < 3; a++) {
            center[a] = (float)((int64_t)shadow->center[a] + projection->position[a]);
            if (live_step) {
                center[a] += (float)((int64_t)live->position[a] - live->origin[a]);
                normal[a] = live->floor_normal[a];
                continue;
            }
            axis[0][a] = shadow->across[a];
            axis[1][a] = shadow->aft[a];
            normal[a] = shadow->normal[a];
            if (!live && blend < 1 && old->head.type) {
                center[a] -= (float)((int64_t)shadow->center[a] - old->center[a]) * (1 - blend);
                axis[0][a] -= (axis[0][a] - old->across[a]) * (1 - blend);
                axis[1][a] -= (axis[1][a] - old->aft[a]) * (1 - blend);
                normal[a] -= (normal[a] - old->normal[a]) * (1 - blend);
            }
        }
        for (unsigned uv = 0; uv < 2; uv++) {
            const float *other = axis[uv ^ 1];
            float *row = out[ship].uv[uv];
            /* Dual basis: ignores displacement along the floor normal,
             * but evaluates the texture on the actual tessellated road. */
            row[0] = other[1] * normal[2] - other[2] * normal[1];
            row[1] = other[2] * normal[0] - other[0] * normal[2];
            row[2] = other[0] * normal[1] - other[1] * normal[0];
            const float *along = axis[uv];
            const float scale = row[0] * along[0] + row[1] * along[1] + row[2] * along[2];
            if (scale > -1 && scale < 1) goto degenerate;
            const float inverse = 0.5f / scale;
            row[3] = 0.5f;
            for (unsigned a = 0; a < 3; a++) {
                row[a] *= inverse;
                row[3] -= row[a] * center[a];
            }
        }
        /* The UV rows describe an infinite prism. Start the projection at
         * the ship's tilted quad, so it hits the road and the lower border
         * but cannot project backwards onto the roof of a tunnel. */
        float *plane = out[ship].caster_plane;
        for (unsigned a = 0; a < 3; a++) {
            const unsigned b = (a + 1) % 3, c = (a + 2) % 3;
            plane[a] = axis[0][b] * axis[1][c] - axis[0][c] * axis[1][b];
        }
        if (plane[0] * normal[0] + plane[1] * normal[1] + plane[2] * normal[2] < 0)
            for (unsigned a = 0; a < 3; a++) plane[a] = -plane[a];
        plane[3] = -(plane[0] * center[0] + plane[1] * center[1] + plane[2] * center[2]);
        out[ship].material[0] = shadow->uv[0];
        out[ship].material[1] = shadow->uv[1];
        out[ship].material[2] = (shadow->tpage & 511u) | (shadow->clut & 32767u) << 9 |
                                (uint32_t)SCENE_DRAW_TEXTURED << 24;
        /* PAL 2X-8X: a breathing shadow's share of the way to the next update. */
        const float ramp = motion->steps > 1 ? (float)motion->phase / motion->steps : 0;
        out[ship].material[3] = 0;
        for (unsigned c = 0; c < 3; c++)
            out[ship].material[3] |= (uint32_t)(shadow->rgb[c] + (shadow->next_rgb[c] - shadow->rgb[c]) * ramp + 0.5f) << (8 * c);
        continue;
degenerate:
        out[ship] = (RShadowProjection){0};
    }
}

RTrackRange r_track_range(const RTrack *track, unsigned view)
{
    return track->ranges[view];
}

uint32_t r_track_first(const RTrack *track, size_t draw)
{
    return track->draw_first[draw];
}

#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
/* A sorted semi range may start inside a face. Locate its draw without
 * expanding the visibility list to a second, per-triangle index buffer. */
static size_t track_start(const RTrack *track, const DecodedScene *scene, uint32_t first)
{
    for (unsigned v = 0; v < scene->view_count; ++v) {
        const RTrackRange range = track->ranges[v];
        if (first - range.first >= range.count) continue;
        size_t lo = scene->views[v].first, hi = scene->views[v].sky_first;
        while (lo + 1 < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (track->draw_first[mid] <= first) lo = mid;
            else hi = mid;
        }
        return lo;
    }
    return scene->draw_count;
}

static void track_position(const RTrackCamera *camera, const RTrackVertex *vertex,
                           float motion, float world[3], float xyz[3])
{
    for (unsigned a = 0; a < 3; ++a)
        world[a] = (float)((int64_t)vertex->xyz[a] + camera->origin[a]) +
                   ((vertex->fraction >> (4 * a)) & 15u) / 16.0f;
    world[1] += ((int32_t)vertex->fraction >> 12) * motion;
    for (unsigned a = 0; a < 3; ++a) {
        const float *row = camera->row[a];
        xyz[a] = (row[0] * world[0] + row[1] * world[1] + row[2] * world[2]) / 8192.0f;
    }
    xyz[1] *= camera->row[1][3];
    xyz[2] += camera->row[2][3];
}

static void track_color(uint8_t color[4], uint32_t rgb, unsigned pulse, float phase)
{
    for (unsigned a = 0; a < 3; ++a) color[a] = (rgb >> (8 * a)) & 255u;
    color[3] = 255;
    if (!phase) return;
    if (pulse & 32768u) {
        static const int base[2][3] = {{251, 5, 163}, {0, 163, 129}}, gold[] = {229, 200, 0};
        const int *start = base[(pulse >> 12) & 1u];
        const float t = SDL_fabsf(SDL_sinf(((pulse & 4095u) + 128 * phase) * (6.2831853f / 4096)));
        for (unsigned a = 0; a < 3; ++a)
            color[a] = (uint8_t)(start[a] + (gold[a] - start[a]) * t + 0.5f);
    } else if (pulse & 16384u) {
        static const int pit[] = {16, 96, 192};
        for (unsigned a = 0; a < 3; ++a) {
            const float next = (pulse & 255u) * pit[a] / 256.0f;
            color[a] = (uint8_t)(color[a] + (next - color[a]) * phase + 0.5f);
        }
    }
}

static const unsigned strip_corner[] = {0, 1, 2, 1, 3, 2};

/* Append static faces in first-visible order. Lists change at retail draw
 * distance, so cache by mesh rather than by position in the current list.
 * Each full buffer holds at least 128 meshes, even if all are strips. */
enum { GL_TRACK_INDICES = STRIP_INDICES * 128, GL_TRACK_VERTICES = STRIP_VERTICES * 128 };
typedef struct {
    GLuint buffer;
    uint32_t revision, rgb;
    uint16_t first, bank;
    bool exact, native, visible, cull;
    bool tinted;
    uint8_t tint[4];
} GLTrackMesh;

struct RGLTrack {
    uint64_t resource_epoch;
    uint32_t generation, capacity;
    GLTrackMesh *meshes;
    GLuint indices;
    GLuint buffers[SCENE_MESH_SKY / 128 + 1];
    unsigned count, used;
    GLuint upload;
    unsigned first, pending;
    RGLPacked vertices[STRIP_VERTICES * CHUNK_MESHES];
    RGLVertex *shadows;
    unsigned shadow_count, shadow_cap;
    bool recording;
};

void r_gl_track_release(RGL *gl)
{
    RGLTrack *cache = gl->track;
    if (!cache) return;
    gl->DeleteBuffers(1, &cache->indices);
    if (cache->count) gl->DeleteBuffers(cache->count, cache->buffers);
    free(cache->meshes);
    free(cache->shadows);
    free(cache);
    gl->track = NULL;
}

static RGLTrack *track_cache(RGL *gl, const RTrack *track)
{
    RGLTrack *cache = gl->track;
    if (cache && (cache->resource_epoch != track->resource_epoch || cache->generation != track->generation)) {
        r_gl_track_release(gl);
        cache = NULL;
    }
    if (!cache) {
        cache = calloc(1, sizeof *cache);
        if (!cache) return NULL;
        cache->resource_epoch = track->resource_epoch;
        cache->generation = track->generation;
        /* Every strip and fan uses the same quad diagonal. One immutable
         * index buffer addresses any resident VBO, including partial runs. */
        uint16_t indices[GL_TRACK_INDICES];
        for (unsigned i = 0; i < GL_TRACK_INDICES; i += 6)
            for (unsigned k = 0; k < 6; ++k) indices[i + k] = i / 6 * 4 + strip_corner[k];
        gl->GenBuffers(1, &cache->indices);
        gl->BindBuffer(GL_ELEMENT_ARRAY_BUFFER, cache->indices);
        gl->BufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof indices, indices, GL_STATIC_DRAW);
        gl->track = cache;
    }
    if (track->surface_count > cache->capacity) {
        const unsigned cap = grown(cache->capacity, track->surface_count);
        GLTrackMesh *meshes = realloc(cache->meshes, cap * sizeof *meshes);
        if (!meshes) return NULL;
        memset(meshes + cache->capacity, 0, (cap - cache->capacity) * sizeof *meshes);
        cache->meshes = meshes;
        cache->capacity = cap;
    }
    return cache;
}

static bool pack_position(RGLPacked *out, const RTrackVertex *src)
{
    /* Only subtract the camera in the shader if the world position survives
     * the conversion. Otherwise keep the CPU's camera-relative arithmetic. */
    for (unsigned a = 0; a < 3; ++a) {
        const double p = src->xyz[a] + ((src->fraction >> (4 * a)) & 15u) / 16.0;
        out->xyz[a] = (float)p;
        if (out->xyz[a] != p) return false;
    }
    return true;
}

static bool pack_mesh(RGL *gl, GLTrackMesh *mesh, RGLPacked *out, const RTrackVertex *src,
                      const SceneTextureTile *tiles)
{
    RGLPacked vertex = {0};
    if (!tiles) {
        RGLPacked batch[BATCH_VERTICES];
        mesh->native = r_gl_pack_material(gl, &vertex, src->material);
        for (unsigned k = 0; k < BATCH_VERTICES; ++k) {
            if (!pack_position(&vertex, src + k)) return false;
            vertex.uv[0] = (src[k].uv & 1023u) * 0.25f;
            vertex.uv[1] = (src[k].uv >> 10) * 0.25f;
            track_color(vertex.color, src[k].surface, 0, 0);
            batch[k] = vertex;
        }
        /* Pair consecutive fan triangles (k,k+1,5), (k+1,k+2,5). */
        for (unsigned k = 0; k < BATCH_INDICES / 3; k += 2) {
            *out++ = batch[k];
            *out++ = batch[k + 1];
            *out++ = batch[5];
            *out++ = batch[k + 2];
        }
        return true;
    }
    track_color(vertex.color, mesh->rgb, 0, 0);
    mesh->native = true;
    for (unsigned t = 0; t < SCENE_TRACK_TILES; ++t) {
        const SceneTextureTile *tile = &tiles[t];
        const uint32_t material = (tile->tpage & 511u) | (tile->clut & 32767u) << 9 | SCENE_DRAW_TEXTURED << 24;
        if (r_gl_atlas_tile(gl, tile, vertex.page))
            vertex.flags[0] = 5; /* decoded, as in r_gl_pack_material */
        else if (!r_gl_pack_material(gl, &vertex, material))
            mesh->native = false;
        for (unsigned k = 0; k < 4; ++k) {
            if (!pack_position(&vertex, src++)) return false;
            vertex.uv[0] = tile->uv[k] & 255u;
            vertex.uv[1] = tile->uv[k] >> 8;
            *out++ = vertex;
        }
    }
    return true;
}

static void track_flush(RGL *gl, RGLTrack *cache)
{
    if (!cache->pending) return;
    gl->BindBuffer(GL_ARRAY_BUFFER, cache->upload);
    gl->BufferSubData(GL_ARRAY_BUFFER, cache->first * sizeof(RGLPacked),
                      cache->pending * sizeof(RGLPacked), cache->vertices);
    cache->pending = 0;
}

static const GLTrackMesh *resident_mesh(RGL *gl, RGLTrack *cache, const RTrack *track,
                                        const DecodedScene *scene, const RTrackCamera *camera,
                                        const TrackMesh *slot, bool strip)
{
    const RTrackVertex *src = track->cpu + slot->first;
    GLTrackMesh *mesh = &cache->meshes[slot->surface];
    const SceneTextureTile *tiles = NULL;
    if (strip) {
        const TrackSurface face = track->saved[camera->origin[3] + slot->surface];
        if (face.motion && face.motion == camera->serial) return NULL;
        if (mesh->revision && mesh->bank != (uint16_t)face.bank) return NULL;
        mesh->bank = (uint16_t)face.bank;
        if (!mesh->revision) mesh->rgb = face.rgb;
        /* Pulsing pads change one colour, not their geometry. Override
         * the baked attribute per view instead of streaming 96 vertices. */
        mesh->tinted = (face.bank >> 16) || mesh->rgb != face.rgb;
        if (mesh->tinted) track_color(mesh->tint, face.rgb, face.bank >> 16, camera->pal_phase);
        tiles = scene->track_banks[mesh->bank];
    }
    if (mesh->revision != slot->revision) {
        if (!strip) {
            const unsigned flags = src->material >> 24;
            if ((flags & ~(SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI | SCENE_DRAW_CULL)) ||
                ((flags & SCENE_DRAW_SEMI) && !(flags & SCENE_DRAW_TEXTURED))) return NULL;
            mesh->cull = flags & SCENE_DRAW_CULL;
        }
        const unsigned n = strip ? STRIP_INDICES : BATCH_INDICES;
        if (!mesh->buffer) {
            if (!cache->count || cache->used + n > GL_TRACK_INDICES) {
                GLuint buffer;
                gl->GenBuffers(1, &buffer);
                gl->BindBuffer(GL_ARRAY_BUFFER, buffer);
                gl->BufferData(GL_ARRAY_BUFFER, GL_TRACK_VERTICES * sizeof(RGLPacked), NULL, GL_STATIC_DRAW);
                cache->buffers[cache->count++] = buffer;
                cache->used = 0;
            }
            mesh->buffer = cache->buffers[cache->count - 1];
            mesh->first = cache->used;
            cache->used += n;
        }
        const unsigned first = mesh->first / 6 * 4, vertices = n / 6 * 4;
        if (cache->upload != mesh->buffer || cache->first + cache->pending != first ||
            cache->pending + vertices > SDL_arraysize(cache->vertices)) track_flush(gl, cache);
        if (!cache->pending) {
            cache->first = first;
            cache->upload = mesh->buffer;
        }
        mesh->revision = slot->revision;
        mesh->exact = pack_mesh(gl, mesh, cache->vertices + cache->pending, src, tiles);
        if (mesh->exact) cache->pending += vertices;
    }
    return mesh->exact ? mesh : NULL;
}

/* Perspective preserves straight edges. A static strip has a complete
 * 4x4 tessellation with straight outer edges. Use only convex projected
 * outlines entirely in front of the near plane and opaque at every texel. */
typedef struct { float x[4], y[4], far, area; } Occluder;
enum { MAX_OCCLUDERS = 8 };

static void add_occluder(Occluder bars[MAX_OCCLUDERS], const SceneMesh *mesh, const RTrackCamera *cam)
{
    static const unsigned perimeter[] = {0, 1, 3, 2};
    Occluder b = {0};
    for (unsigned i = 0; i < 4; ++i) {
        const int32_t *p = mesh->xyz[perimeter[i]];
        float w[3], q[3];
        for (unsigned k = 0; k < 3; ++k) w[k] = (float)p[k] + cam->origin[k];
        const float *depth = cam->row[2];
        q[2] = (w[0] * depth[0] + w[1] * depth[1] + w[2] * depth[2]) / 8192 + depth[3];
        if (q[2] < 128 || q[2] > 8192) return;
        for (unsigned k = 0; k < 2; ++k) {
            const float *r = cam->row[k];
            q[k] = (w[0] * r[0] + w[1] * r[1] + w[2] * r[2]) / 8192;
        }
        b.x[i] = q[0] / q[2];
        b.y[i] = q[1] * cam->row[1][3] / q[2];
        b.far = SDL_max(b.far, q[2]);
    }
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4, k = (i + 2) % 4;
        const float turn = (b.x[j] - b.x[i]) * (b.y[k] - b.y[i]) - (b.y[j] - b.y[i]) * (b.x[k] - b.x[i]);
        if (!turn || (i && turn * b.area <= 0)) return;
        b.area += turn;
    }
    if (SDL_fabsf(b.area) < 0.03f) return;
    unsigned small = 0;
    for (unsigned i = 1; i < MAX_OCCLUDERS; ++i)
        if (SDL_fabsf(bars[i].area) < SDL_fabsf(bars[small].area)) small = i;
    if (SDL_fabsf(bars[small].area) < SDL_fabsf(b.area)) bars[small] = b;
}

/* Project the bounding box into the same camera-space slopes as the strip.
 * For center X/Z and offsets dx,dz, the change in slope is bounded by
 * (|dx| + |X/Z| |dz|) / Zmin. Leave room for rounding and rasterization. */
static bool occluded(const TrackChunk *chunk, const RTrackCamera *camera, const Occluder bars[MAX_OCCLUDERS])
{
    float center[3], extent[3], q[3], radius[3];
    for (unsigned a = 0; a < 3; ++a) {
        const float lo = chunk->box.lo[a], hi = chunk->box.hi[a];
        if (lo < -16777216 || hi > 16777216) return false;
        center[a] = (lo + hi) * 0.5f + camera->origin[a];
        extent[a] = (hi - lo) * 0.5f;
    }
    for (unsigned a = 0; a < 3; ++a) {
        q[a] = radius[a] = 0;
        for (unsigned k = 0; k < 3; ++k) {
            const float m = camera->row[a][k] * (a == 1 ? camera->row[1][3] : 1) / 8192;
            q[a] += m * center[k];
            radius[a] += SDL_fabsf(m) * extent[k];
        }
    }
    q[2] += camera->row[2][3];
    const float z = q[2] - radius[2];
    if (z < 256) return false;
    const float x = q[0] / q[2], y = q[1] / q[2];
    const float w = (radius[0] + SDL_fabsf(x) * radius[2]) / z + 0.005f;
    const float h = (radius[1] + SDL_fabsf(y) * radius[2]) / z + 0.005f;
    for (unsigned b = 0; b < MAX_OCCLUDERS && bars[b].area; ++b) {
        const Occluder *bar = bars + b;
        /* Leave a gap even with a 16-bit depth attachment and GEQUAL. */
        if (z <= bar->far * 1.08f + 128) continue;
        unsigned k = 0;
        for (; k < 4; ++k) {
            const unsigned j = (k + 1) % 4;
            const float dx = bar->x[j] - bar->x[k], dy = bar->y[j] - bar->y[k];
            const float side = dx * (y - bar->y[k]) - dy * (x - bar->x[k]);
            if ((bar->area < 0 ? -side : side) <= SDL_fabsf(dx) * h + SDL_fabsf(dy) * w) break;
        }
        if (k == 4) return true;
    }
    return false;
}

/* Updating a VBO already used by this picture can force a tile renderer
 * to finish and reload the framebuffer for each patch. Stage the visible
 * strips and batches together before drawing any of this view's track. */
RGaps r_gl_track_stage(RGL *gl, const RTrack *track, const DecodedScene *scene,
                       const RTrackCamera *camera, unsigned view, RGaps gaps)
{
    RGLTrack *cache = track_cache(gl, track);
    if (!cache) return gaps;
    const RTrackRange range = track->ranges[view];
    uint32_t indices = range.count;
    for (unsigned i = 0; i < gaps.count; ++i) indices -= gaps.items[i].end - gaps.items[i].first;
    /* Only dense views amortize a second pass over the visible groups. */
    bool dense = indices >= 3 * 49152;
    for (unsigned a = 0; dense && a < 3; ++a)
        if ((double)(float)camera->origin[a] != camera->origin[a]) dense = false;
    Occluder bars[MAX_OCCLUDERS] = {0};
    uint32_t first = range.first;
    const uint32_t end = first + range.count;
    unsigned gap = 0;
    for (size_t i = track_start(track, scene, first); first < end; ++i) {
        const uint32_t id = scene->draws[i].mesh;
        while (gap < gaps.count && gaps.items[gap].end <= first) ++gap;
        const bool hidden = gap < gaps.count && gaps.items[gap].first <= first;
        first += id < SCENE_MESH_BATCH ? STRIP_INDICES : BATCH_INDICES;
        if (hidden) continue;
        const TrackMesh *slot = &track->meshes[id];
        GLTrackMesh *mesh = &cache->meshes[slot->surface];
        mesh->visible = resident_mesh(gl, cache, track, scene, camera, slot, id < SCENE_MESH_BATCH) != NULL;
        if (dense && mesh->visible && id < SCENE_MESH_BATCH && r_gl_opaque_bank(gl, scene, mesh->bank))
            add_occluder(bars, &scene->meshes[id], camera);
    }
    track_flush(gl, cache);
    if (!bars[0].area) return gaps;
    /* Scratch is reused between views, not by the parallel per-view lists.
     * Keep the original gaps for road lighting and all transparent passes. */
    RGaps opaque = { .items = track->gaps + track->chunk_cap };
    gap = 0;
    for (unsigned i = track->chunk_start[view]; i < track->chunk_start[view + 1]; ++i) {
        const TrackChunk *chunk = &track->chunks[i];
        while (gap < gaps.count && gaps.items[gap].end <= chunk->first) ++gap;
        if ((gap < gaps.count && gaps.items[gap].first <= chunk->first) || occluded(chunk, camera, bars))
            r_skip(&opaque, chunk->first, chunk->count);
    }
    return opaque;
}

void r_gl_track(RGL *gl, const RTrack *track, const DecodedScene *scene, const RTrackCamera *camera,
                uint32_t first, uint32_t count)
{
    if (!count) return;
    RGLTrack *cache = gl->track;
    if (cache && cache->capacity < track->surface_count) cache = NULL;
    for (unsigned a = 0; a < 3; ++a)
        if ((double)(float)camera->origin[a] != camera->origin[a]) cache = NULL;
    if (cache) gl->BindBuffer(GL_ELEMENT_ARRAY_BUFFER, cache->indices);
    GLuint buffer = 0;
    unsigned start = 0, length = 0;
    bool cull = false, native = false;
    size_t draw = track_start(track, scene, first);
    const uint32_t end = first + count;
    while (first < end) {
        const uint32_t id = scene->draws[draw].mesh;
        const TrackMesh *slot = &track->meshes[id];
        const RTrackVertex *src = track->cpu + slot->first;
        const uint32_t base = track->draw_first[draw++];
        const bool strip = id < SCENE_MESH_BATCH;
        const GLTrackMesh *mesh = cache ? &cache->meshes[slot->surface] : NULL;
        if (mesh && !mesh->visible) mesh = NULL;
        const bool backface = mesh && mesh->cull;
        const unsigned offset = mesh ? mesh->first + first - base : 0;
        if (length && (!mesh || mesh->tinted || mesh->buffer != buffer || backface != cull || offset != start + length)) {
            r_gl_resident(gl, buffer, start, length, camera, cull, native, NULL);
            length = 0;
        }
        if (mesh) {
            if (mesh->tinted) {
                const uint32_t next = SDL_min(end, base + STRIP_INDICES);
                r_gl_resident(gl, mesh->buffer, offset, next - first, camera, backface, mesh->native, mesh->tint);
                first = next;
                continue;
            }
            if (!length) {
                buffer = mesh->buffer;
                start = offset;
                cull = backface;
                native = true;
            }
            const uint32_t next = SDL_min(end, base + (strip ? STRIP_INDICES : BATCH_INDICES));
            length += next - first;
            /* Specialize whole runs, never split a contiguous draw for shading. */
            native &= mesh->native;
            first = next;
            continue;
        }
        float world[3];
        if (id >= SCENE_MESH_BATCH) {
            RGLVertex batch[BATCH_VERTICES];
            for (unsigned k = 0; k < BATCH_VERTICES; ++k) {
                track_position(camera, src + k, 0, world, batch[k].xyz);
                batch[k].material = src[k].material;
                batch[k].uv[0] = (src[k].uv & 1023u) * 0.25f;
                batch[k].uv[1] = (src[k].uv >> 10) * 0.25f;
                track_color(batch[k].color, src[k].surface, 0, 0);
            }
            for (; first < end && first < base + BATCH_INDICES; first += 3) {
                const unsigned t = (first - base) / 3;
                r_gl_triangle(gl, (RGLVertex[]){batch[t], batch[t + 1], batch[5]}, NULL);
            }
            continue;
        }
        const TrackSurface face = track->saved[camera->origin[3] + slot->surface];
        const float motion = face.motion == camera->serial ? camera->previous_weight / 16 : 0;
        uint8_t color[4];
        track_color(color, face.rgb, face.bank >> 16, camera->pal_phase);
        const unsigned bank = face.bank & 65535u;
        while (first < end && first < base + STRIP_INDICES) {
            const unsigned t = (first - base) / 6;
            const SceneTextureTile *tile = &scene->track_banks[bank][t];
            RGLVertex quad[4];
            for (unsigned k = 0; k < 4; ++k) {
                track_position(camera, src + t * 4 + k, motion, world, quad[k].xyz);
                memcpy(quad[k].color, color, sizeof color);
                quad[k].material = scene->bank_present[bank] ?
                    (tile->tpage & 511u) | (tile->clut & 32767u) << 9 | SCENE_DRAW_TEXTURED << 24 : 0;
                quad[k].uv[0] = tile->uv[k] & 255u;
                quad[k].uv[1] = tile->uv[k] >> 8;
            }
            for (; first < end && first < base + (t + 1) * 6; first += 3) {
                const unsigned *c = strip_corner + (first - base) % 6;
                r_gl_triangle(gl, (RGLVertex[]){quad[c[0]], quad[c[1]], quad[c[2]]}, NULL);
            }
        }
    }
    if (length) r_gl_resident(gl, buffer, start, length, camera, cull, native, NULL);
}

/* Clip in the receiver's plane before projecting. A unit-square shadow
 * needs four edges plus its caster plane; each glow quadrant is a triangle.
 * Five half-spaces can grow a triangle to at most eight vertices. */
typedef struct { float xyz[3], u, v, height; } RoadPoint;

static float road_distance(const RoadPoint *p, unsigned edge, bool glow)
{
    switch (edge) {
    case 0: return p->u;
    case 1: return p->v;
    case 2: return glow ? 1 - p->u - p->v : 1 - p->u;
    case 3: return 1 - p->v;
    default: return -p->height;
    }
}

static void road_triangle(RGL *gl, const RoadPoint quad[4], const unsigned *corners,
                          const RShadowProjection *shadow, uint32_t rgb, int sx, int sy)
{
    RoadPoint polygon[2][8];
    for (unsigned i = 0; i < 3; ++i) {
        RoadPoint *p = &polygon[0][i];
        *p = quad[corners[i]];
        p->u *= sx;
        p->v *= sy;
    }
    unsigned count = 3;
    for (unsigned edge = 0; edge < (shadow ? 5u : 3u); ++edge) {
        const RoadPoint *src = polygon[edge & 1];
        RoadPoint *dst = polygon[1 - (edge & 1)];
        unsigned n = 0;
        const RoadPoint *a = &src[count - 1];
        float da = road_distance(a, edge, !shadow);
        for (unsigned i = 0; i < count; ++i) {
            const RoadPoint *b = &src[i];
            const float db = road_distance(b, edge, !shadow);
            if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
                const float t = da / (da - db);
                RoadPoint *p = &dst[n++];
                for (unsigned k = 0; k < 3; ++k)
                    p->xyz[k] = a->xyz[k] + (b->xyz[k] - a->xyz[k]) * t;
                p->u = a->u + (b->u - a->u) * t;
                p->v = a->v + (b->v - a->v) * t;
                p->height = a->height + (b->height - a->height) * t;
            }
            if (db >= 0) dst[n++] = *b;
            a = b;
            da = db;
        }
        if (n < 3) return;
        count = n;
    }
    RGLVertex vertices[8];
    for (unsigned i = 0; i < count; ++i) {
        const RoadPoint *p = &polygon[1][i];
        RGLVertex *v = &vertices[i];
        /* Bias along the sight line so coverage stays on the receiver. */
        for (unsigned k = 0; k < 3; ++k) v->xyz[k] = p->xyz[k] * 0.9999f;
        v->material = SCENE_DRAW_SEMI << 24;
        if (shadow) {
            v->material |= shadow->material[2] | SCENE_DRAW_CULL << 24;
            for (unsigned k = 0; k < 2; ++k) {
                const int lo = (shadow->material[0] >> (8 * k)) & 255u;
                const int hi = (shadow->material[1] >> (8 * k)) & 255u;
                v->uv[k] = lo + (hi - lo) * (k ? p->v : p->u);
            }
            track_color(v->color, rgb, 0, 0);
        } else {
            v->uv[0] = v->uv[1] = 0;
            const float weight = SDL_clamp(1 - p->u - p->v, 0.0f, 1.0f);
            for (unsigned k = 0; k < 3; ++k)
                v->color[k] = (uint8_t)(((rgb >> (8 * k)) & 255u) * weight + 0.5f);
            v->color[3] = 255;
        }
        if (i < 2) continue;
        const RGLVertex triangle[3] = {vertices[0], vertices[i - 1], *v};
        r_gl_triangle(gl, triangle, NULL);
        RGLTrack *cache = gl->track;
        if (!shadow || !cache || !cache->recording) continue;
        if (cache->shadow_count + 3 > cache->shadow_cap) {
            const unsigned cap = cache->shadow_cap ? cache->shadow_cap * 2 : 768;
            RGLVertex *saved = realloc(cache->shadows, cap * sizeof *saved);
            if (!saved) {
                cache->recording = false;
                continue;
            }
            cache->shadows = saved;
            cache->shadow_cap = cap;
        }
        memcpy(cache->shadows + cache->shadow_count, triangle, sizeof triangle);
        cache->shadow_count += 3;
    }
}

static bool road_receiver(const RRoadGlow *glow, uint32_t face)
{
    for (unsigned i = 0; i < 2; ++i)
        for (unsigned j = 0; j < 4; ++j) {
            const uint32_t span = glow->receivers[i][j];
            if (face - (span & 65535u) < (span >> 16)) return true;
        }
    return false;
}

void r_gl_road_lighting(RGL *gl, const RTrack *track, const DecodedScene *scene,
                        const RTrackCamera *camera, const RRoadLighting *road, const SDL_Rect *clip,
                        RTrackRange range, RGaps gaps)
{
    if (!range.count) return;
    uint32_t casters = 0;
    for (unsigned j = 0; j < SCENE_SHIP_COUNT; ++j)
        if (road->shadows[j].material[2]) casters |= 1u << j;
    RGLTrack *cache = gl->track;
    if (cache) {
        cache->shadow_count = 0;
        cache->recording = true;
    }
    const uint32_t end = range.first + range.count;
    const size_t start = track_start(track, scene, range.first);
    /* Opaque shadow texels, subtractive shadow texels, then engine light. */
    const unsigned blends[] = {0, 3, 2};
    for (unsigned pass = casters ? 0 : 2; pass < 3; ++pass) {
        const bool glow = pass == 2;
        if (glow && !road->glow_count) break;
        r_gl_pass(gl, clip, camera->projection, RGL_WORLD, blends[pass]);
        /* The two shadow passes differ only in which texels survive.
         * Reuse the clipped triangles in order, unless scratch ran out. */
        if (pass == 1 && cache && cache->recording) {
            for (unsigned i = 0; i < cache->shadow_count; i += 3)
                r_gl_triangle(gl, cache->shadows + i, NULL);
            continue;
        }
        unsigned gap = 0;
        uint32_t first = range.first;
        for (size_t i = start; first < end; ++i) {
            const uint32_t id = scene->draws[i].mesh;
            while (gap < gaps.count && gaps.items[gap].end <= first) ++gap;
            const bool hidden = gap < gaps.count && gaps.items[gap].first <= first;
            first += id < SCENE_MESH_BATCH ? STRIP_INDICES : BATCH_INDICES;
            if (hidden || id >= SCENE_MESH_BATCH) continue;
            const TrackMesh *slot = &track->meshes[id];
            const TrackSurface face = track->saved[range.surface_base + slot->surface];
            const uint32_t floor = face.shadows >> 16;
            uint32_t mask = face.shadows & casters;
            if (glow) {
                if (!floor) continue;
                mask = 0;
                for (unsigned j = 0; j < road->glow_count; ++j)
                    if (road_receiver(&road->glows[j], floor - 1)) mask |= 1u << j;
            }
            if (!mask) continue;
            const float motion = face.motion == camera->serial ? camera->previous_weight / 16 : 0;
            /* Tiles duplicate their edge vertices for UV seams, but the
             * receiver uses only the underlying 5x5 position grid. */
            struct RoadVertex { float world[3], xyz[3]; } grid[5][5];
            for (unsigned y = 0; y < 5; ++y)
                for (unsigned x = 0; x < 5; ++x) {
                    const unsigned tile = SDL_min(y, 3u) * 4 + SDL_min(x, 3u);
                    const unsigned k = (y == 4) * 2 + (x == 4);
                    track_position(camera, track->cpu + slot->first + tile * 4 + k, motion,
                                   grid[y][x].world, grid[y][x].xyz);
                }
            /* Adjacent tiles share projected coordinates too. Keep tile-major
             * draw order, but only visit casters that touch each tile. */
            RoadPoint projected[SCENE_SHIP_COUNT][25];
            uint32_t touching[SCENE_TRACK_TILES] = {0};
            for (unsigned j = 0, bits = mask; bits; ++j, bits >>= 1) {
                if (!(bits & 1u)) continue;
                const RShadowProjection *shadow = &road->shadows[j];
                const RRoadGlow *light = &road->glows[j];
                const float *u = glow ? light->across : shadow->uv[0];
                const float *v = glow ? light->along : shadow->uv[1];
                const float lo = glow ? -1 : 0;
                unsigned outside[25], common = 31;
                for (unsigned i = 0; i < 25; ++i) {
                    const struct RoadVertex *point = &grid[i / 5][i % 5];
                    RoadPoint *p = &projected[j][i];
                    memcpy(p->xyz, point->xyz, sizeof p->xyz);
                    p->u = glow ? 0 : u[3];
                    p->v = glow ? 0 : v[3];
                    p->height = glow ? 0 : shadow->caster_plane[3];
                    for (unsigned a = 0; a < 3; ++a) {
                        const float d = point->world[a] - (glow ? light->center[a] : 0);
                        p->u += d * u[a];
                        p->v += d * v[a];
                        if (!glow) p->height += d * shadow->caster_plane[a];
                    }
                    outside[i] = (p->u < lo) | ((p->v < lo) << 1) | ((p->u > 1) << 2) |
                                 ((p->v > 1) << 3) | ((p->height > 0) << 4);
                    common &= outside[i];
                }
                if (common) continue;
                for (unsigned t = 0; t < SCENE_TRACK_TILES; ++t) {
                    const unsigned i = t + t / 4;
                    if (!(outside[i] & outside[i + 1] & outside[i + 5] & outside[i + 6]))
                        touching[t] |= 1u << j;
                }
            }
            for (unsigned t = 0; t < SCENE_TRACK_TILES; ++t) {
                const unsigned i = t + t / 4;
                for (unsigned j = 0, bits = touching[t]; bits; ++j, bits >>= 1) {
                    if (!(bits & 1u)) continue;
                    const RoadPoint *p = projected[j] + i;
                    const RoadPoint quad[4] = {p[0], p[1], p[5], p[6]};
                    const RShadowProjection *shadow = glow ? NULL : &road->shadows[j];
                    const uint32_t rgb = glow ? (uint32_t)road->glows[j].center[3] : shadow->material[3];
                    for (unsigned q = 0; q < (glow ? 4u : 1u); ++q)
                        for (unsigned n = 0; n < 6; n += 3)
                            road_triangle(gl, quad, strip_corner + n, shadow, rgb, q & 1 ? -1 : 1, q & 2 ? -1 : 1);
                }
            }
        }
    }
}
#endif
