#include "r_models.h"

#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t xy, z; } ModelPoint;
/* PAL 2X-8X: color bit 24: by the next update every corner's colour moves
 * as color[0] moves to the RGB in corner[0..2]'s top bytes. fade (done | total << 8 | U << 16 | V << 24
 * shift, 0: none): the texture fades into fade_material across the frame's
 * PAL updates. */
typedef struct {
    uint32_t pose, material;
    uint32_t corner[4], color[4];
    uint32_t fade_material, fade;
} ModelFace;
/* In the active Reflector, the indexed texture stores a sweep coordinate. */
#define MODEL_REFLECTOR_SWEEP (UINT32_C(1) << 31)
typedef struct { const SceneModelFace *face; uint32_t pose, first; } ModelSemi;
typedef struct { RModelDraws draws; uint32_t pose, semi_first, semi_end; } ModelView;
typedef struct { SDL_GPUBuffer *buffer; uint32_t cap; } ModelBuffer;

_Static_assert(sizeof(ModelPoint) == 8 && sizeof(ModelFace) == 48 && sizeof(ModelPose) == 64 &&
               sizeof(RWallPlane) == 16 && offsetof(RModelCamera, pal_phase) == 64 && sizeof(RContacts) <= 4096 &&
               R_CONTACT_PLANES < 256,
               "GPU model storage layout");

struct RModels {
    SDL_GPUDevice *device;
    ModelBuffer points, faces, indices, poses;
    SDL_GPUBuffer *old_points;
    SDL_GPUTransferBuffer *staging;
    uint32_t staging_cap;
    uint8_t *mapped;
    uint32_t pose_offset, face_offset, point_offset, face_bytes, index_bytes;
    uint32_t point_first, point_count, point_bytes, pose_count;
    uint32_t serial, generation;
    uint64_t resource_epoch;
    ModelView view[SCENE_VIEWS_MAX];
    ModelSemi *semis;
    size_t semi_cap;
};

RModels *r_models_create(SDL_GPUDevice *device)
{
    RModels *r = calloc(1, sizeof *r);
    if (!r) { SDL_OutOfMemory(); return NULL; }
    r->device = device;
    return r;
}

void r_models_destroy(RModels *r)
{
    if (!r) return;
    if (r->points.buffer) SDL_ReleaseGPUBuffer(r->device, r->points.buffer);
    if (r->old_points) SDL_ReleaseGPUBuffer(r->device, r->old_points);
    if (r->faces.buffer) SDL_ReleaseGPUBuffer(r->device, r->faces.buffer);
    if (r->indices.buffer) SDL_ReleaseGPUBuffer(r->device, r->indices.buffer);
    if (r->poses.buffer) SDL_ReleaseGPUBuffer(r->device, r->poses.buffer);
    if (r->staging) SDL_ReleaseGPUTransferBuffer(r->device, r->staging);
    free(r->semis);
    free(r);
}

static uint32_t grow(uint32_t cap, uint32_t bytes)
{
    if (!cap) cap = 4096;
    while (cap < bytes) cap *= 2;
    return cap;
}

static bool reserve(RModels *r, ModelBuffer *b, uint32_t bytes, SDL_GPUBufferUsageFlags usage,
                    SDL_GPUBuffer **preserve)
{
    if (bytes <= b->cap) return true;
    const uint32_t cap = grow(b->cap, bytes);
    SDL_GPUBuffer *buffer = SDL_CreateGPUBuffer(r->device, &(SDL_GPUBufferCreateInfo){ .usage = usage, .size = cap });
    if (!buffer) return false;
    if (preserve) *preserve = b->buffer;
    else if (b->buffer) SDL_ReleaseGPUBuffer(r->device, b->buffer);
    *b = (ModelBuffer){ buffer, cap };
    return true;
}

static bool cockpit_owner(uint32_t owner)
{
    const uint32_t part = owner - SCENE_OWNER_SHIP;
    return part < SCENE_SHIP_COUNT * 4 && part % 4 == 3;
}

/* Generate the ordered face/corner draw once per scene, not per interpolated
 * presentation. An index identifies a corner (face * 4 + corner), so a quad's
 * two triangles share shader work without reading unused triangle corners. */
static void stage_faces(RModels *r, const DecodedScene *scene)
{
    static const uint8_t order[6] = { 0, 1, 2, 1, 3, 2 };
    uint32_t *indices = (void *)r->mapped;
    ModelFace *faces = (void *)(r->mapped + r->face_offset);
    uint32_t face_count = 0, index_count = 0, pose = 0, semi = 0;
    for (unsigned v = 0; v < scene->view_count; v++) {
        const DecodedView *view = &scene->views[v];
        ModelView *gpu = &r->view[v];
        *gpu = (ModelView){ .draws.all.first = index_count, .pose = pose, .semi_first = semi };
        for (size_t at = view->remastered.instances_first; at < view->remastered.instances_end; pose++) {
            const SceneInstance *instance = (const void *)(scene->remastered.instances + at);
            at += instance->head.bytes;
            const SceneModelFace *src = (const void *)(instance + 1);
            const size_t count = (instance->head.bytes - sizeof *instance) / sizeof *src;
            const uint32_t shell = instance->owner - SCENE_OWNER_SHIP_EFFECT;
            const bool reflector = shell < SCENE_SHIP_COUNT * 2 && shell % 2 == SCENE_SHIP_EFFECT_REFLECTOR;
            const uint32_t first = index_count;
            for (size_t f = 0; f < count; f++, src++, face_count++) {
                ModelFace *out = &faces[face_count];
                out->pose = pose;
                out->material = (src->tpage & 511u) | (src->clut & 32767u) << 9 |
                                (uint32_t)(src->flags & ~(SCENE_DRAW_RAMP | SCENE_DRAW_FADE)) << 24;
                if (r_screen_material(src)) out->material |= 1u << 30;
                const bool ramp = src->flags & SCENE_DRAW_RAMP;
                for (unsigned k = 0; k < src->corners; k++) {
                    const uint8_t *rgb = src->color[k];
                    out->corner[k] = src->indices[k] | (uint32_t)src->uv[k] << 8;
                    out->color[k] = rgb[0] | (uint32_t)rgb[1] << 8 | (uint32_t)rgb[2] << 16 | (ramp ? 1u << 24 : 0);
                }
                if (ramp)
                    for (unsigned a = 0; a < 3; a++) out->corner[a] |= (uint32_t)src->next_rgb[a] << 24;
                const bool fade = (src->flags & SCENE_DRAW_FADE) && scene->motion.steps > 1;
                out->fade_material = (src->next_tpage & 511u) | (src->next_clut & 32767u) << 9 |
                                     (reflector && fade ? MODEL_REFLECTOR_SWEEP : 0);
                out->fade = fade ? src->done | (uint32_t)src->total << 8 |
                    (uint32_t)src->next_shift[0] << 16 | (uint32_t)src->next_shift[1] << 24 : 0;
                if (src->flags & SCENE_DRAW_SEMI)
                    r->semis[semi++] = (ModelSemi){ src, pose, index_count };
                const unsigned n = src->corners == 4 ? 6 : 3;
                for (unsigned k = 0; k < n; k++) indices[index_count++] = face_count * 4 + order[k];
            }
            if (cockpit_owner(instance->owner))
                gpu->draws.cockpit = (RModelRange){first, index_count - first};
        }
        gpu->draws.all.count = index_count - gpu->draws.all.first;
        gpu->semi_end = semi;
    }
    r->index_bytes = index_count * sizeof(uint32_t);
}

bool r_models_prepare(RModels *r, const DecodedScene *scene)
{
    const bool reset = r->generation != scene->generation || r->resource_epoch != scene->resource_epoch;
    const bool fresh = reset || r->serial != scene->draw_version;
    if (reset) r->point_count = 0;
    r->generation = scene->generation;
    r->resource_epoch = scene->resource_epoch;
    r->serial = scene->draw_version;
    if (!scene->remastered.model_faces) {
        memset(r->view, 0, sizeof r->view);
        return true;
    }

    const SDL_GPUBufferUsageFlags storage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    r->face_bytes = r->index_bytes = r->point_bytes = 0;
    if (fresh) {
        r->pose_count = scene->remastered.model_instances;
        if (scene->remastered.model_semis > r->semi_cap) {
            ModelSemi *semis = realloc(r->semis, scene->remastered.model_semis * sizeof *semis);
            if (!semis) return SDL_OutOfMemory();
            r->semis = semis;
            r->semi_cap = scene->remastered.model_semis;
        }
        r->face_bytes = scene->remastered.model_faces * sizeof(ModelFace);
        const uint32_t max_indices = scene->remastered.model_faces * 6 * sizeof(uint32_t);
        if (!reserve(r, &r->indices, max_indices, SDL_GPU_BUFFERUSAGE_INDEX, NULL) ||
            !reserve(r, &r->faces, r->face_bytes, storage, NULL) ||
            !reserve(r, &r->poses, r->pose_count * sizeof(ModelPose), storage, NULL) ||
            !reserve(r, &r->points, scene->point_count * sizeof(ModelPoint), storage, &r->old_points))
            return false;
        r->point_first = r->point_count;
        r->point_bytes = (scene->point_count - r->point_first) * sizeof(ModelPoint);
        r->point_count = scene->point_count;
        r->face_offset = max_indices;
    } else {
        r->face_offset = 0;
    }
    r->point_offset = r->face_offset + r->face_bytes;
    r->pose_offset = r->point_offset + r->point_bytes;
    const uint32_t bytes = r->pose_offset + r->pose_count * sizeof(ModelPose);
    if (bytes > r->staging_cap) {
        const uint32_t cap = grow(r->staging_cap, bytes);
        SDL_GPUTransferBuffer *staging = SDL_CreateGPUTransferBuffer(r->device, &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = cap });
        if (!staging) return false;
        if (r->staging) SDL_ReleaseGPUTransferBuffer(r->device, r->staging);
        r->staging = staging;
        r->staging_cap = cap;
    }
    r->mapped = SDL_MapGPUTransferBuffer(r->device, r->staging, true);
    if (!r->mapped) return false;
    if (fresh) stage_faces(r, scene);
    ModelPoint *points = (void *)(r->mapped + r->point_offset);
    for (uint32_t i = 0; i < r->point_bytes / sizeof(ModelPoint); i++) {
        const int16_t *p = scene->points[r->point_first + i];
        points[i] = (ModelPoint){ (uint16_t)p[0] | (uint32_t)(uint16_t)p[1] << 16, (uint16_t)p[2] };
    }
    return true;
}


typedef struct { float normal[3], distance, lift; } WreckSupport;

/* Fit all exterior parts to their own floor as one rigid assembly. Use the
 * presentation pose (after interpolation), never change simulation or depth. */
static void support_wrecks(WreckSupport supports[SCENE_SHIP_COUNT], const DecodedScene *scene, const DecodedView *view,
                           const SceneView *camera, const SceneRacePose *const live[SCENE_SHIP_COUNT], double blend)
{
    for (unsigned mask = view->remastered.supported_wrecks; mask; mask &= mask - 1) {
        const unsigned ship = __builtin_ctz(mask);
        const SceneWallPlane *floor = &view->remastered.wreck_floors[ship];
        WreckSupport *support = &supports[ship];
        *support = (WreckSupport){0};
        const float x = floor->normal[0], y = floor->normal[1], z = floor->normal[2];
        const float length = SDL_sqrtf(x * x + y * y + z * z);
        if (!length) continue;
        for (unsigned a = 0; a < 3; a++) {
            const float n = floor->normal[a] / length;
            support->normal[a] = n;
            support->distance += n * ((int64_t)floor->point[a] + camera->position[a]) * 0.5f;
        }
    }
    for (size_t at = view->remastered.instances_first; at < view->remastered.instances_end;) {
        const SceneInstance *part = (const void *)(scene->remastered.instances + at);
        at += part->head.bytes;
        const uint32_t slot = part->owner - SCENE_OWNER_SHIP, ship = slot / 4;
        if (ship >= SCENE_SHIP_COUNT || slot % 4 == 3 || !(view->remastered.supported_wrecks & (1u << ship))) continue;
        ModelPose pose;
        pose_model(&pose, scene, camera, part, live[ship], NULL, blend, true);
        WreckSupport *support = &supports[ship];
        float base = support->distance, normal[3] = {0};
        for (unsigned a = 0; a < 3; a++) {
            base -= support->normal[a] * pose.row[a][3];
            for (unsigned k = 0; k < 3; k++) normal[k] += support->normal[a] * pose.row[a][k];
        }
        const SceneModelFace *faces = (const void *)(part + 1);
        const size_t count = (part->head.bytes - sizeof *part) / sizeof *faces;
        for (size_t f = 0; f < count; f++)
            for (unsigned k = 0; k < faces[f].corners; k++) {
                const int16_t *p = scene->points[pose.first + faces[f].indices[k]];
                const float gap = base - (normal[0] * p[0] + normal[1] * p[1] + normal[2] * p[2]);
                support->lift = SDL_max(support->lift, gap);
            }
    }
}

static float sort_depth(const DecodedScene *scene, const ModelPose *pose, const SceneModelFace *face,
                        const float z[4], double blend)
{
    const bool resolved = pose->flags & POSE_RESOLVED;
    float depth = 0;
    for (unsigned k = 0; k < face->corners; k++) {
        const unsigned vertex = face->indices[k];
        const int16_t *p = scene->points[pose->first + vertex];
        float x[3] = { p[0], p[1], p[2] };
        if (pose->previous != UINT32_MAX) {
            const int16_t *old = scene->points[pose->previous + vertex];
            for (unsigned a = 0; a < 3; a++) x[a] = (float)(old[a] + (p[a] - old[a]) * blend);
        }
        float point[3];
        for (unsigned a = resolved ? 2 : 0; a < 3; a++) {
            const float *row = pose->row[a];
            point[a] = row[3] + (row[0] * x[0] + row[1] * x[1] + row[2] * x[2]);
        }
        depth += resolved ? point[2] : z[0] * point[0] + z[1] * point[1] + z[2] * point[2] + z[3];
    }
    return depth / face->corners;
}

RModelDraws r_models_view(RModels *r, const DecodedScene *scene, const DecodedView *view, const SceneView *projection,
                         const float rotation[9], const ResolvedView live_view[2], double blend,
                         RModelCamera *camera, const RContactRanges *contacts, SemiDraw *semis, size_t *semi_count)
{
    const ModelView *gpu = &r->view[projection->view];
    if (!gpu->draws.all.count) return gpu->draws;
    for (unsigned a = 0; a < 3; a++) {
        const float scale = a == 1 ? projection->aspect * (1.0f / (256 * 4096)) : 1.0f / 4096;
        for (unsigned k = 0; k < 3; k++) camera->row[a][k] = rotation[a * 3 + k] * scale;
    }
    camera->row[2][3] = projection->distance >> 1;
    camera->pal_phase = scene->motion.steps > 1 ? (float)scene->motion.phase / scene->motion.steps : 0;
    const SceneRacePose *live_poses[SCENE_SHIP_COUNT];
    for (unsigned ship = 0; ship < SCENE_SHIP_COUNT; ++ship) live_poses[ship] = scene_live_pose(&scene->motion, ship);
    WreckSupport supports[SCENE_SHIP_COUNT];
    if (view->remastered.supported_wrecks) support_wrecks(supports, scene, view, projection, live_poses, blend);
    ModelPose *poses = (void *)(r->mapped + r->pose_offset);
    uint32_t pose = gpu->pose, i = gpu->semi_first;
    for (size_t at = view->remastered.instances_first; at < view->remastered.instances_end; pose++) {
        const SceneInstance *instance = (const void *)(scene->remastered.instances + at);
        at += instance->head.bytes;
        ModelPose transform;
        /* Fourth slot is cockpit geometry, not an exterior hull part. */
        const uint32_t part = instance->owner - SCENE_OWNER_SHIP;
        const uint32_t shell = instance->owner - SCENE_OWNER_SHIP_EFFECT;
        const bool status = shell < SCENE_SHIP_COUNT * 2;
        const uint32_t ship = status ? shell / 2 : part / 4;
        const SceneRacePose *live = ship < SCENE_SHIP_COUNT ? live_poses[ship] : NULL;
        pose_model(&transform, scene, projection, instance, live, live_view, blend, ship < SCENE_SHIP_COUNT);
        const bool hull = status || (part < SCENE_SHIP_COUNT * 4 && part % 4 != 3);
        if (hull && (view->remastered.supported_wrecks & (1u << ship))) {
            const WreckSupport *support = &supports[ship];
            for (unsigned a = 0; a < 3; a++)
                transform.row[a][3] += support->normal[a] * support->lift;
        }
        const uint32_t range = hull ? contacts->ship[ship] : r_contact_range(contacts, instance->owner);
        transform.flags |= (range & 255u) << 8 | (range & 0xffff0000u);
        if (status) transform.flags |= POSE_SHELL;
        poses[pose] = transform;
        /* Depth keys use the CPU copy, not the write-combined staging map. */
        for (; i < gpu->semi_end && r->semis[i].pose == pose; i++) {
            const ModelSemi *semi = &r->semis[i];
            const SceneModelFace *face = semi->face;
            const float depth = sort_depth(scene, &transform, face, camera->row[2], blend);
            semis[(*semi_count)++] = (SemiDraw){ semi->first, face->corners == 4 ? 6 : 3,
                                               1u + ((face->tpage >> 5) & 3u), depth,
                                               cockpit_owner(instance->owner) ? R_COCKPIT : R_MODEL };
        }
    }
    return gpu->draws;
}

static void upload(RModels *r, SDL_GPUCopyPass *copy, ModelBuffer dst, uint32_t at, uint32_t offset,
                   uint32_t bytes, bool cycle)
{
    SDL_UploadToGPUBuffer(copy, &(SDL_GPUTransferBufferLocation){ r->staging, at },
                          &(SDL_GPUBufferRegion){ dst.buffer, offset, bytes }, cycle);
}

void r_models_upload(RModels *r, SDL_GPUCopyPass *copy)
{
    if (!r->mapped) return;
    SDL_UnmapGPUTransferBuffer(r->device, r->staging);
    r->mapped = NULL;
    const uint32_t prefix = r->point_first * sizeof(ModelPoint);
    if (r->old_points) {
        if (prefix)
            SDL_CopyGPUBufferToBuffer(copy, &(SDL_GPUBufferLocation){ .buffer = r->old_points },
                &(SDL_GPUBufferLocation){ .buffer = r->points.buffer }, prefix, false);
        SDL_ReleaseGPUBuffer(r->device, r->old_points);
        r->old_points = NULL;
    }
    if (r->point_bytes) upload(r, copy, r->points, r->point_offset, prefix, r->point_bytes, false);
    if (r->index_bytes) upload(r, copy, r->indices, 0, 0, r->index_bytes, true);
    if (r->face_bytes) upload(r, copy, r->faces, r->face_offset, 0, r->face_bytes, true);
    upload(r, copy, r->poses, r->pose_offset, 0, r->pose_count * sizeof(ModelPose), true);
}

void r_models_bind(const RModels *r, SDL_GPURenderPass *pass)
{
    SDL_BindGPUIndexBuffer(pass, &(SDL_GPUBufferBinding){ .buffer = r->indices.buffer }, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_BindGPUVertexStorageBuffers(pass, 0, (SDL_GPUBuffer *const[]){ r->points.buffer, r->faces.buffer, r->poses.buffer }, 3);
}
