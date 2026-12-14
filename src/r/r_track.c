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
};
#define STRIP (1u << 31)

typedef struct { uint32_t first, revision, surface; } TrackMesh;
/* Mesh slots are shared by all views. Strip materials are per view; the
 * authored circuit-batch materials are static for a circuit. */
typedef struct { uint32_t bank, rgb, shadows, motion; } TrackSurface;
typedef struct { uint32_t vertex, index; } TrackVisible;
_Static_assert(SCENE_SHIP_COUNT <= 16 && sizeof(TrackSurface) == 16 && sizeof(RShadowProjection) == 64,
               "GPU track and shadow storage layout");

/* Uploads staged by r_track_prepare. They are recorded into the world's
 * copy pass, so a new scene costs one copy pass and one barrier. */
typedef struct {
    SDL_GPUBuffer *old;
    size_t patch_count;
    uint32_t old_count, visible_count, visibility_bytes, surface_bytes, bank_offset, geometry_offset;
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
    RTrackRange ranges[R_VIEWS_MAX];
    uint32_t *draw_first;
    const SceneDraw **patches;
    size_t draw_cap, patch_cap;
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

static void build_strip(RTrackVertex *out, const SceneMesh *mesh, uint32_t surface, const RTrackMotion *motion)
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

static void shadow_receivers(RTrack *track, const RView *view, bool clear)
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

bool r_track_prepare(RTrack *track, const RScene *scene)
{
    /* Staged work from a frame that failed before its copy pass is dropped
     * with that frame's command buffer. */
    if (track->pending.old) SDL_ReleaseGPUBuffer(track->device, track->pending.old);
    memset(&track->pending, 0, sizeof track->pending);
    const bool reset = scene->resource_epoch != track->resource_epoch || scene->generation != track->generation;
    if (!reset && track->serial == scene->draw_version) return true;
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
    memset(track->ranges, 0, sizeof track->ranges);
    const uint32_t old_count = track->vertex_count;
    uint32_t patched = 0, index_count = 0, visible_count = 0;
    size_t patch_count = 0;
    for (unsigned v = 0; v < scene->view_count; v++) {
        const RView *view = &scene->views[v];
        track->ranges[v].first = index_count;
        visible_count += view->sky_first - view->first;
        for (size_t i = view->first; i < view->sky_first; i++) {
            const SceneDraw *draw = &scene->draws[i];
            const bool strip = draw->mesh < SCENE_MESH_BATCH;
            const uint32_t vertices = strip ? STRIP_VERTICES : BATCH_VERTICES;
            const uint32_t revision = scene->meshes[draw->mesh].revision;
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
    if (!index_count) return true;
    if (scene->draw_count > track->draw_cap) {
        size_t cap = track->draw_cap ? track->draw_cap : 512;
        while (cap < scene->draw_count) cap *= 2;
        uint32_t *first = realloc(track->draw_first, cap * sizeof *first);
        if (!first) return SDL_OutOfMemory();
        track->draw_first = first;
        track->draw_cap = cap;
    }
    const uint32_t vertex_bytes = track->vertex_count * sizeof(RTrackVertex);
    const uint32_t index_bytes = index_count * sizeof(uint32_t);
    const uint32_t visibility_bytes = visible_count * sizeof(TrackVisible);
    const uint32_t surface_bytes = SDL_max(track->surface_count * scene->view_count, 1) * sizeof(TrackSurface);
    const bool update_banks = !track->banks || track->bank_version != scene->track_bank_version;
    if (!track->banks && !(track->banks = create_buffer(track, BANK_BYTES, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ)))
        return false;
    const uint32_t bank_offset = visibility_bytes + surface_bytes;
    const uint32_t geometry_offset = bank_offset + (update_banks ? BANK_BYTES : 0);
    if (!scratch(track, index_bytes, visibility_bytes, surface_bytes, geometry_offset + patched * sizeof(RTrackVertex)))
        return false;
    uint8_t *mapped = SDL_MapGPUTransferBuffer(track->device, track->upload, true);
    if (!mapped) return false;
    TrackVisible *visible = (void *)mapped;
    TrackSurface *surfaces = (void *)(mapped + visibility_bytes);
    /* Only the strip slots referenced by this field's indices are read. */
    for (unsigned v = 0; v < scene->view_count; v++) {
        const RView *view = &scene->views[v];
        track->ranges[v].surface_base = v * track->surface_count;
        shadow_receivers(track, view, false);
        uint32_t index = track->ranges[v].first;
        for (size_t i = view->first; i < view->sky_first; i++) {
            const SceneDraw *draw = &scene->draws[i];
            const TrackMesh *mesh = &track->meshes[draw->mesh];
            const bool strip = draw->mesh < SCENE_MESH_BATCH;
            if (draw->flags & SCENE_DRAW_SEMI)
                track->draw_first[i] = index;
            *visible++ = (TrackVisible){ mesh->first | (strip ? STRIP : 0), index };
            index += strip ? STRIP_INDICES : BATCH_INDICES;
            if (strip)
                surfaces[track->ranges[v].surface_base + mesh->surface] = (TrackSurface){
                    draw->bank | (uint32_t)draw->pad_pulse << 16,
                    draw->color[0][0] | (uint32_t)draw->color[0][1] << 8 | (uint32_t)draw->color[0][2] << 16,
                    /* Shadows wrap onto the borders; engine reflections stay on the floor. */
                    track->shadow_receivers[draw->mesh / 2] |
                        ((draw->flags & SCENE_DRAW_FLOOR) ? (draw->mesh / 2 + 1) << 16 : 0),
                    scene->track_motion[draw->mesh].serial };
        }
        shadow_receivers(track, view, true);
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
        .old = old, .patch_count = patch_count, .old_count = old_count, .visible_count = visible_count,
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
    upload(copy, track, 0, track->visibility, 0, visibility_bytes, true);
    upload(copy, track, visibility_bytes, track->surfaces, 0, track->pending.surface_bytes, true);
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
                     const RView *view, const RView *previous, const SceneRaceMotion *motion, float blend)
{
    /* A ship without a live pose still uses the same PAL endpoint pair as
     * its hull; advance both on the published substep. */
    if (motion->steps > 1) blend = (float)motion->phase / motion->steps;
    for (unsigned ship = 0; ship < SCENE_SHIP_COUNT; ship++) {
        const SceneShadow *shadow = &view->shadows[ship];
        if (!shadow->head.type) continue;
        const SceneShadow *old = &previous->shadows[ship];
        const SceneRacePose *live = r_scene_live_pose(motion, ship);
        const bool live_step = live && (motion->phase || live->pitch_fraction);
        float center[3], axis[2][3], normal[3];
        for (unsigned a = 0; a < 3; a++) {
            center[a] = (float)((int64_t)shadow->center[a] + projection->position[a]);
            axis[0][a] = shadow->across[a];
            axis[1][a] = shadow->aft[a];
            normal[a] = shadow->normal[a];
            if (live_step) {
                center[a] += (float)((int64_t)live->position[a] - live->origin[a]);
                normal[a] = live->floor_normal[a];
                axis[0][a] = axis[1][a] = 0;
                for (unsigned k = 0; k < 3; ++k) {
                    const float turn = live->rotation[a * 3 + k] * (1.0f / 4096);
                    axis[0][a] += turn * shadow->across[k];
                    axis[1][a] += turn * shadow->aft[k];
                }
            } else if (!live && blend < 1 && old->head.type) {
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
