#include "r_track.h"
#include "r_shader.h"
#include "r_track_indices.h"

#include <stdlib.h>
#include <string.h>

enum {
    STRIP_VERTICES = SCENE_TRACK_TILES * 4, STRIP_INDICES = SCENE_TRACK_TILES * 6,
    BATCH_VERTICES = 6, BATCH_INDICES = 12,
    STRIP_TRIANGLES = STRIP_INDICES / 3,
    BANK_BYTES = SCENE_TRACK_BANKS * SCENE_TRACK_TILES * 3 * sizeof(uint32_t),
    CHUNK_MESHES = 16,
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
    SDL_ReleaseGPUComputePipeline(track->device, track->expand);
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
    const uint32_t needed = visible / CHUNK_MESHES + scene->view_count;
    if (needed > track->chunk_cap) {
        TrackChunk *chunks = realloc(track->chunks, needed * sizeof *chunks);
        if (!chunks) return SDL_OutOfMemory();
        track->chunks = chunks;
        RGap *gaps = realloc(track->gaps, needed * sizeof *gaps);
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
            const size_t end = SDL_min(i + CHUNK_MESHES, view->sky_first);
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
    if (!track->full_world || !track->ranges[view].count) return (RGaps){0};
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
        SurfaceSpan *spans = realloc(track->spans, cap * sizeof *spans);
        if (!spans) return SDL_OutOfMemory();
        track->spans = spans;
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
                else if (scene->full_world && slot->revision != revision) {
                    /* Mesh slots can occur in both views. Refit every
                     * affected chunk, but stage the new vertices once. */
                    const uint32_t chunk = track->chunk_start[v] + (i - view->first) / CHUNK_MESHES;
                    track->chunks[chunk].dirty = true;
                    slot->revision = revision;
                }
            }
            ++ordinal;
            if (draw->flags & SCENE_DRAW_SEMI) track->draw_first[i] = index_count;
            const bool strip = draw->mesh < SCENE_MESH_BATCH;
            const uint32_t vertices = strip ? STRIP_VERTICES : BATCH_VERTICES;
            TrackMesh *mesh = &track->meshes[draw->mesh];
            index_count += strip ? STRIP_INDICES : BATCH_INDICES;
            if (mesh->revision == revision) continue;
            if (!mesh->revision) {
                mesh->first = track->vertex_count;
                track->vertex_count += vertices;
                if (strip) mesh->surface = track->surface_count++;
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
    if (scene->full_world && (!reuse || patch_count) && !build_chunks(track, scene, visible_count, reuse)) return false;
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
    if (rebuild) memset(track->saved, 0, surface_size);
    uint32_t surface_bytes = 0;
    uint32_t spans = changed_surfaces(track, scene, &surface_bytes);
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
