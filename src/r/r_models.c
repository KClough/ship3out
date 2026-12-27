#include "r_models.h"
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
#include "r_gl_api.h"
#endif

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
typedef struct { SDL_GPUBuffer *buffer; uint32_t cap; void *cpu; } ModelBuffer;
typedef struct { uint32_t first, count; size_t instance; } ModelSpan;

/* A scenery face embeds a pose index, so each view needs its own slot.
 * Faces and poses have stable prefixes; only the index stream is in draw
 * order. Keep the expanded corners to splice a moved object back into it. */
typedef struct {
    uint32_t face, pose, frame;
    RModelRange indices, semis;
} SceneryModel;

typedef struct {
    SceneryModel (*models)[SCENE_VIEWS_MAX];
    size_t cap;
    uint32_t *indices;
    uint32_t faces, poses, semis, frame;
    bool fade;
} ModelScenery;

_Static_assert(sizeof(ModelPoint) == 8 && sizeof(ModelFace) == 48 && sizeof(ModelPose) == 64 &&
               sizeof(RWallPlane) == 16 && offsetof(RModelCamera, pal_phase) == 64 && sizeof(RContacts) <= 4096 &&
               R_CONTACT_PLANES < 256,
               "GPU model storage layout");

/* One pair per view, advanced by scene/substep, not by redraws. */
typedef struct {
    uint32_t serial;
    float phase; /* fraction of a PAL tick */
    unsigned ships;
    float from[SCENE_SHIP_COUNT][3], to[SCENE_SHIP_COUNT][3];
} DirectorLift;

struct RModels {
    SDL_GPUDevice *device;
    ModelBuffer points, faces, indices, poses;
    ModelBuffer spans; /* GL: complete index run and source instance for each pose. */
    SDL_GPUBuffer *old_points, *old_faces;
    SDL_GPUTransferBuffer *staging;
    uint32_t staging_cap;
    uint8_t *mapped;
    uint32_t pose_offset, face_offset, point_offset, face_bytes, index_bytes;
    uint32_t point_first, point_count, point_bytes, pose_count;
    uint32_t face_first;
    ModelScenery scenery;
    RModelRange *edits;
    RGap *gaps;
    size_t edit_count, edit_cap;
    uint32_t serial, generation;
    uint64_t resource_epoch;
    ModelView view[SCENE_VIEWS_MAX];
    DirectorLift director[SCENE_VIEWS_MAX];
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
    if (r->old_faces) SDL_ReleaseGPUBuffer(r->device, r->old_faces);
    if (r->indices.buffer) SDL_ReleaseGPUBuffer(r->device, r->indices.buffer);
    if (r->poses.buffer) SDL_ReleaseGPUBuffer(r->device, r->poses.buffer);
    if (r->staging) SDL_ReleaseGPUTransferBuffer(r->device, r->staging);
    free(r->indices.cpu);
    free(r->faces.cpu);
    free(r->poses.cpu);
    free(r->spans.cpu);
    free(r->scenery.models);
    free(r->scenery.indices);
    free(r->edits);
    free(r->gaps);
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
    if (!r->device) {
        void *data = realloc(b->cpu, cap);
        if (!data) return SDL_OutOfMemory();
        b->cpu = data;
        b->cap = cap;
        return true;
    }
    SDL_GPUBuffer *buffer = SDL_CreateGPUBuffer(r->device, &(SDL_GPUBufferCreateInfo){ .usage = usage, .size = cap });
    if (!buffer) return false;
    if (preserve) *preserve = b->buffer;
    else if (b->buffer) SDL_ReleaseGPUBuffer(r->device, b->buffer);
    *b = (ModelBuffer){ .buffer = buffer, .cap = cap };
    return true;
}

static bool cockpit_owner(uint32_t owner)
{
    const uint32_t part = owner - SCENE_OWNER_SHIP;
    return part < SCENE_SHIP_COUNT * 4 && part % 4 == 3;
}

static SceneryModel *scenery_model(ModelScenery *s, const SceneInstance *instance, unsigned view)
{
    const uint32_t id = instance->owner - SCENE_OWNER_TRACK;
    if (instance->mode != SCENE_MODEL_WORLD || id >= s->cap || id >= INT16_MAX) return NULL;
    return &s->models[id][view];
}

/* Reserve the resident prefix before packing this scene's dynamic suffix.
 * Only walk instance headers here; a referenced model's faces are immutable
 * for the lifetime of the decoder's scenery bank. */
static bool plan_scenery(RModels *r, const DecodedScene *scene, uint32_t *faces)
{
    const RemasteredSceneData *data = &scene->remastered;
    ModelScenery *s = &r->scenery;
    if (scene->scenery_cap > s->cap) {
        SceneryModel (*models)[SCENE_VIEWS_MAX] = realloc(s->models, scene->scenery_cap * sizeof *models);
        if (!models) return SDL_OutOfMemory();
        memset(models + s->cap, 0, (scene->scenery_cap - s->cap) * sizeof *models);
        s->models = models;
        s->cap = scene->scenery_cap;
    }
    for (unsigned v = 0; v < scene->view_count; ++v) {
        const RemasteredViewData *view = &scene->views[v].remastered;
        for (size_t at = view->instances_first; at < view->instances_end;) {
            const SceneInstance *instance = (const void *)(data->instances + at);
            at += instance->head.bytes;
            SceneryModel *model = scenery_model(s, instance, v);
            if (!model) continue;
            const uint32_t count = (instance->head.bytes - sizeof *instance) / sizeof(SceneModelFace);
            *faces -= count;
            --r->pose_count;
            if (!model->indices.count && model->frame != s->frame) {
                const ResidentScenery *item = &scene->scenery[instance->owner - SCENE_OWNER_TRACK];
                model->face = s->faces;
                model->pose = s->poses++;
                model->semis = (RModelRange){s->semis, item->semis};
                model->frame = s->frame;
                s->faces += count;
                s->semis += item->semis;
            }
        }
    }
    *faces += s->faces;
    r->pose_count += s->poses;
    if (s->faces > r->face_first) {
        uint32_t *indices = realloc(s->indices, s->faces * 6 * sizeof *indices);
        if (!indices) return SDL_OutOfMemory();
        s->indices = indices;
    }
    if (data->model_instances > r->edit_cap) {
        if (r->device) {
            RModelRange *edits = realloc(r->edits, data->model_instances * sizeof *edits);
            if (!edits) return SDL_OutOfMemory();
            r->edits = edits;
        }
        RGap *gaps = realloc(r->gaps, data->model_instances * sizeof *gaps);
        if (!gaps) return SDL_OutOfMemory();
        r->gaps = gaps;
        r->edit_cap = data->model_instances;
    }
    return true;
}

/* An index identifies a corner (face * 4 + corner), so a quad's two
 * triangles share shader work without reading unused triangle corners. */
static uint32_t pack_model(RModels *r, const SceneInstance *instance, bool interpolate, uint32_t pose,
                           uint32_t first_face, uint32_t *indices, uint32_t first_index, uint32_t *semi)
{
    static const uint8_t order[6] = { 0, 1, 2, 1, 3, 2 };
    ModelFace *faces = r->device ? (void *)(r->mapped + r->face_offset) : r->faces.cpu;
    const uint32_t base = r->device ? first_face - r->face_first : first_face;
    const SceneModelFace *src = (const void *)(instance + 1);
    const size_t count = (instance->head.bytes - sizeof *instance) / sizeof *src;
    const uint32_t shell = instance->owner - SCENE_OWNER_SHIP_EFFECT;
    const bool reflector = shell < SCENE_SHIP_COUNT * 2 && shell % 2 == SCENE_SHIP_EFFECT_REFLECTOR;
    uint32_t index_count = 0;
    for (size_t f = 0; f < count; f++, src++) {
        ModelFace *out = &faces[base + f];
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
        const bool fade = (src->flags & SCENE_DRAW_FADE) && interpolate;
        out->fade_material = (src->next_tpage & 511u) | (src->next_clut & 32767u) << 9 |
                             (reflector && fade ? MODEL_REFLECTOR_SWEEP : 0);
        out->fade = fade ? src->done | (uint32_t)src->total << 8 |
            (uint32_t)src->next_shift[0] << 16 | (uint32_t)src->next_shift[1] << 24 : 0;
        if (src->flags & SCENE_DRAW_SEMI)
            r->semis[(*semi)++] = (ModelSemi){ src, pose, first_index + index_count };
        const unsigned n = src->corners == 4 ? 6 : 3;
        for (unsigned k = 0; k < n; k++) indices[index_count++] = (first_face + f) * 4 + order[k];
    }
    return index_count;
}

static void stage_faces(RModels *r, const DecodedScene *scene, bool new_indices)
{
    ModelScenery *s = &r->scenery;
    uint32_t *indices = r->device ? (void *)r->mapped : r->indices.cpu;
    ModelSpan *spans = r->spans.cpu;
    uint32_t face = s->faces, index = 0, pose = s->poses, semi = s->semis;
    size_t gap_base = 0;
    for (unsigned v = 0; v < scene->view_count; v++) {
        const DecodedView *view = &scene->views[v];
        ModelView *gpu = &r->view[v];
        *gpu = (ModelView){ .draws.all.first = index, .pose = pose, .semi_first = semi };
        if (s->faces) gpu->draws.gaps.items = r->gaps + gap_base;
        for (size_t at = view->remastered.instances_first; at < view->remastered.instances_end;) {
            const SceneInstance *instance = (const void *)(scene->remastered.instances + at);
            at += instance->head.bytes;
            const uint32_t first = index;
            const size_t instance_at = at - instance->head.bytes;
            SceneryModel *model = scenery_model(s, instance, v);
            if (model) {
                ++gap_base;
                uint32_t *corners = s->indices + model->face * 6;
                if (!model->indices.count) {
                    const ResidentScenery *item = &scene->scenery[instance->owner - SCENE_OWNER_TRACK];
                    uint32_t dst = model->semis.first;
                    model->indices.count = pack_model(r, item->instance, s->fade, model->pose, model->face,
                                                      corners, 0, &dst);
                }
                /* Semi keys follow the current submission order. The cached
                 * faces point into the resident bank, not a recycled scene. */
                for (uint32_t i = 0; i < model->semis.count; ++i) {
                    ModelSemi draw = r->semis[model->semis.first + i];
                    draw.first += index;
                    r->semis[semi++] = draw;
                }
                index += model->indices.count;
                const bool retained = !new_indices && model->frame + 1 == s->frame && model->indices.first == first;
                model->frame = s->frame;
                model->indices.first = first;
                if (spans) spans[model->pose] = (ModelSpan){first, index - first, instance_at};
                if (retained) continue;
                memcpy(indices + first, corners, model->indices.count * sizeof *indices);
            } else {
                index += pack_model(r, instance, scene->motion.steps > 1, pose++, face, indices + first, first, &semi);
                if (spans) spans[pose - 1] = (ModelSpan){first, index - first, instance_at};
                face += (instance->head.bytes - sizeof *instance) / sizeof(SceneModelFace);
                if (cockpit_owner(instance->owner))
                    gpu->draws.cockpit = (RModelRange){ first, index - first };
            }
            if (s->faces && r->device) {
                RModelRange *last = r->edit_count ? &r->edits[r->edit_count - 1] : NULL;
                if (last && last->first + last->count == first) last->count += index - first;
                else r->edits[r->edit_count++] = (RModelRange){first, index - first};
            }
        }
        gpu->draws.all.count = index - gpu->draws.all.first;
        gpu->semi_end = semi;
    }
    if (!s->faces) r->index_bytes = index * sizeof(uint32_t);
}

bool r_models_prepare(RModels *r, const DecodedScene *scene)
{
    const bool reset = r->generation != scene->generation || r->resource_epoch != scene->resource_epoch;
    const bool invalidate = r->scenery.cap && (!scene->resident_world || r->scenery.fade != (scene->motion.steps > 1));
    const bool fresh = reset || invalidate || r->serial != scene->draw_version;
    if (reset) r->point_count = 0;
    if (fresh)
        for (unsigned v = 0; v < SCENE_VIEWS_MAX; ++v)
            if (reset || v >= scene->view_count || !scene->views[v].remastered.director_ships)
                r->director[v].ships = 0;
    ModelScenery *s = &r->scenery;
    if (reset || invalidate) {
        free(s->models);
        free(s->indices);
        *s = (ModelScenery){0};
    }
    r->generation = scene->generation;
    r->resource_epoch = scene->resource_epoch;
    r->serial = scene->draw_version;
    if (!scene->remastered.model_faces) {
        memset(r->view, 0, sizeof r->view);
        return true;
    }

    const SDL_GPUBufferUsageFlags storage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    r->face_bytes = r->index_bytes = r->point_bytes = r->edit_count = 0;
    bool new_indices = false;
    if (fresh) {
        uint32_t faces = scene->remastered.model_faces;
        r->face_first = s->faces;
        r->pose_count = scene->remastered.model_instances;
        if (scene->resident_world && scene->scenery_cap) {
            ++s->frame;
            s->fade = scene->motion.steps > 1;
            if (!plan_scenery(r, scene, &faces)) return false;
        }
        const size_t semis_needed = s->semis + scene->remastered.model_semis;
        if (semis_needed > r->semi_cap) {
            ModelSemi *semis = realloc(r->semis, semis_needed * sizeof *semis);
            if (!semis) return SDL_OutOfMemory();
            r->semis = semis;
            r->semi_cap = semis_needed;
        }
        r->face_bytes = (faces - r->face_first) * sizeof(ModelFace);
        const uint32_t max_indices = scene->remastered.model_faces * 6 * sizeof(uint32_t);
        new_indices = max_indices > r->indices.cap;
        if (!reserve(r, &r->indices, max_indices, SDL_GPU_BUFFERUSAGE_INDEX, NULL) ||
            !reserve(r, &r->faces, faces * sizeof(ModelFace), storage, &r->old_faces) ||
            !reserve(r, &r->poses, r->pose_count * sizeof(ModelPose), storage, NULL))
            return false;
        /* CPU draws read the decoder's points directly. realloc preserves
         * both the resident face prefix and unchanged index ranges. */
        if (!r->device) {
            if (!reserve(r, &r->spans, r->pose_count * sizeof(ModelSpan), 0, NULL)) return false;
            stage_faces(r, scene, false);
            return true;
        }
        if (!reserve(r, &r->points, scene->point_count * sizeof(ModelPoint), storage, &r->old_points))
            return false;
        r->point_first = r->point_count;
        r->point_bytes = (scene->point_count - r->point_first) * sizeof(ModelPoint);
        r->point_count = scene->point_count;
        r->face_offset = max_indices;
    } else {
        if (!r->device) return true;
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
    if (fresh) stage_faces(r, scene, new_indices);
    ModelPoint *points = (void *)(r->mapped + r->point_offset);
    for (uint32_t i = 0; i < r->point_bytes / sizeof(ModelPoint); i++) {
        const int16_t *p = scene->points[r->point_first + i];
        points[i] = (ModelPoint){ (uint16_t)p[0] | (uint32_t)(uint16_t)p[1] << 16, (uint16_t)p[2] };
    }
    return true;
}


typedef struct {
    float up[3], lift;
    RWallPlane floor[SCENE_DIRECTOR_FLOORS];
    unsigned count;
} HullSupport;

enum { HOVER_EASE = 16, MAX_HOVER_LIFT = 96, LIFT_PER_TICK = 18 }; /* half-world units */

/* Fit all exterior parts as a rigid assembly. Wrecks use the presented
 * pose; director ships use the endpoint so redraws cannot change the fit. */
static void fit_hulls(HullSupport supports[SCENE_SHIP_COUNT], unsigned fit, const DecodedScene *scene,
                      const RemasteredViewData *data, const SceneView *camera,
                      const SceneRacePose *const live[SCENE_SHIP_COUNT], double blend)
{
    for (unsigned mask = fit; mask; mask &= mask - 1) {
        const unsigned ship = __builtin_ctz(mask);
        HullSupport *support = &supports[ship];
        *support = (HullSupport){0};
        if (!data->ship_floor_count[ship]) continue;
        const SceneWallPlane *floors = data->ship_floors[ship];
        const float x = floors->normal[0], y = floors->normal[1], z = floors->normal[2];
        const float length = SDL_sqrtf(x * x + y * y + z * z);
        if (!length) continue;
        for (unsigned a = 0; a < 3; ++a) support->up[a] = floors->normal[a] / length;
        /* Measure every gap along the same axis, even across a bend. */
        for (unsigned i = 0; i < data->ship_floor_count[ship]; ++i) {
            const SceneWallPlane *floor = &floors[i];
            float along = length;
            if (i) {
                along = 0;
                for (unsigned a = 0; a < 3; ++a) along += floor->normal[a] * support->up[a];
                if (along <= 0) continue;
            }
            RWallPlane *plane = &support->floor[support->count++];
            for (unsigned a = 0; a < 3; ++a) {
                const float n = floor->normal[a] / along;
                plane->normal[a] = n;
                plane->distance += n * ((int64_t)floor->point[a] + camera->position[a]) * 0.5f;
            }
        }
    }
    for (size_t at = data->instances_first; at < data->instances_end;) {
        const SceneInstance *part = (const void *)(scene->remastered.instances + at);
        at += part->head.bytes;
        const uint32_t slot = part->owner - SCENE_OWNER_SHIP, ship = slot / 4;
        if (ship >= SCENE_SHIP_COUNT || slot % 4 == 3 || !(fit & (1u << ship))) continue;
        HullSupport *support = &supports[ship];
        if (!support->count) continue;
        const bool racing = data->director_ships & (1u << ship);
        ModelPose pose;
        pose_model(&pose, scene, camera, part, live[ship], NULL, racing ? 1 : blend, true);
        const SceneModelFace *faces = (const void *)(part + 1);
        const size_t count = (part->head.bytes - sizeof *part) / sizeof *faces;
        const SceneBounds *bounds = &scene->models[part->mesh].bounds;
        const float ease = racing ? HOVER_EASE : 0;
        for (unsigned i = 0; i < support->count; ++i) {
            const RWallPlane *plane = &support->floor[i];
            float base = plane->distance + ease, normal[3] = {0};
            for (unsigned a = 0; a < 3; a++) {
                base -= plane->normal[a] * pose.row[a][3];
                for (unsigned k = 0; k < 3; k++) normal[k] += plane->normal[a] * pose.row[a][k];
            }
            /* Most parts clear the road with their entire bounding box. */
            float worst = base;
            for (unsigned k = 0; k < 3; ++k)
                worst -= normal[k] * (normal[k] < 0 ? bounds->hi[k] : bounds->lo[k]);
            if (worst <= support->lift) continue;
            for (size_t f = 0; f < count; f++)
                for (unsigned k = 0; k < faces[f].corners; k++) {
                    const int16_t *p = scene->points[pose.first + faces[f].indices[k]];
                    const float gap = base - (normal[0] * p[0] + normal[1] * p[1] + normal[2] * p[2]);
                    support->lift = SDL_max(support->lift, gap);
                }
        }
    }
}

/* Ease in over the last 32 world units. Bound the whole vector: a change
 * of floor normal can pop even at constant lift height. Airborne targets
 * are zero, so takeoff uses the same rate limit as landing. */
static void advance_director_lift(DirectorLift *director, const HullSupport supports[SCENE_SHIP_COUNT],
                                  unsigned ships, float elapsed)
{
    const float limit = LIFT_PER_TICK * elapsed;
    for (unsigned mask = ships; mask; mask &= mask - 1) {
        const unsigned ship = __builtin_ctz(mask);
        const HullSupport *support = &supports[ship];
        const float gap = support->lift;
        const float amount = gap < HOVER_EASE ? gap * gap / (2 * HOVER_EASE) :
                             SDL_min(gap - HOVER_EASE / 2, MAX_HOVER_LIFT);
        float *from = director->from[ship], *to = director->to[ship];
        const bool continuing = director->ships & (1u << ship);
        float delta[3], distance_sq = 0;
        for (unsigned a = 0; a < 3; ++a) {
            const float target = support->up[a] * amount;
            from[a] = continuing ? to[a] : target;
            delta[a] = target - from[a];
            distance_sq += delta[a] * delta[a];
        }
        const float scale = distance_sq > limit * limit ? limit / SDL_sqrtf(distance_sq) : 1;
        for (unsigned a = 0; a < 3; ++a) to[a] = from[a] + delta[a] * scale;
    }
    director->ships = ships;
}

static void support_hulls(float lift[SCENE_SHIP_COUNT][3], DirectorLift *director, const DecodedScene *scene,
                          const DecodedView *view, const SceneView *camera,
                          const SceneRacePose *const live[SCENE_SHIP_COUNT], float phase, double blend)
{
    const RemasteredViewData *data = &view->remastered;
    const unsigned ships = data->director_ships;
    /* A render may span several substeps or whole PAL ticks. Subtract
     * serials before converting to float to preserve substep precision. */
    const float elapsed = (float)(scene->held - director->serial) + (phase - director->phase);
    const bool advance = ships && (director->ships != ships || elapsed > 0);
    const unsigned fit = data->supported_wrecks | (advance ? ships : 0);
    if (fit) {
        HullSupport supports[SCENE_SHIP_COUNT];
        fit_hulls(supports, fit, scene, data, camera, live, blend);
        for (unsigned mask = data->supported_wrecks; mask; mask &= mask - 1) {
            const unsigned ship = __builtin_ctz(mask);
            const HullSupport *support = &supports[ship];
            for (unsigned a = 0; a < 3; ++a) lift[ship][a] = support->up[a] * support->lift;
        }
        if (advance) {
            advance_director_lift(director, supports, ships, SDL_max(0.0f, elapsed));
            director->serial = scene->held;
            director->phase = phase;
        }
    }
    for (unsigned mask = ships; mask; mask &= mask - 1) {
        const unsigned ship = __builtin_ctz(mask);
        const float t = live[ship] || scene->motion.steps > 1 ? 1 : (float)blend;
        for (unsigned a = 0; a < 3; ++a) {
            const float start = director->from[ship][a];
            lift[ship][a] = start + (director->to[ship][a] - start) * t;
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
                         RModelCamera *camera, const RContactRanges *contacts, float lift[SCENE_SHIP_COUNT][3],
                         SemiDraw *semis, size_t *semi_count)
{
    const ModelView *gpu = &r->view[projection->view];
    if (!gpu->draws.all.count) return gpu->draws;
    for (unsigned a = 0; a < 3; a++) {
        const float scale = a == 1 ? projection->aspect * (1.0f / (256 * 4096)) : 1.0f / 4096;
        for (unsigned k = 0; k < 3; k++) camera->row[a][k] = rotation[a * 3 + k] * scale;
    }
    camera->row[2][3] = projection->distance >> 1;
    RModelDraws draws = gpu->draws;
    RFrustum frustum;
    if (scene->full_world) frustum = r_frustum(camera->projection, camera->row);
    camera->pal_phase = scene->motion.steps > 1 ? (float)scene->motion.phase / scene->motion.steps : 0;
    const SceneRacePose *live_poses[SCENE_SHIP_COUNT];
    for (unsigned ship = 0; ship < SCENE_SHIP_COUNT; ++ship) live_poses[ship] = scene_live_pose(&scene->motion, ship);
    const unsigned supported = view->remastered.director_ships | view->remastered.supported_wrecks;
    if (supported)
        support_hulls(lift, &r->director[projection->view], scene, view, projection, live_poses, camera->pal_phase, blend);
    ModelPose *poses = r->device ? (void *)(r->mapped + r->pose_offset) : r->poses.cpu;
    uint32_t dynamic_pose = gpu->pose, i = gpu->semi_first;
    for (size_t at = view->remastered.instances_first; at < view->remastered.instances_end;) {
        const SceneInstance *instance = (const void *)(scene->remastered.instances + at);
        at += instance->head.bytes;
        const SceneryModel *model = scenery_model(&r->scenery, instance, projection->view);
        const uint32_t pose = model ? model->pose : dynamic_pose++;
        ModelPose transform;
        /* Fourth slot is cockpit geometry, not an exterior hull part. */
        const uint32_t part = instance->owner - SCENE_OWNER_SHIP;
        const uint32_t shell = instance->owner - SCENE_OWNER_SHIP_EFFECT;
        const bool status = shell < SCENE_SHIP_COUNT * 2;
        const uint32_t ship = status ? shell / 2 : part / 4;
        const SceneRacePose *live = ship < SCENE_SHIP_COUNT ? live_poses[ship] : NULL;
        pose_model(&transform, scene, projection, instance, live, live_view, blend, ship < SCENE_SHIP_COUNT);
        if (model && scene->full_world) {
            const SceneBounds *bounds = &scene->models[instance->mesh].bounds;
            float lo[3], hi[3];
            for (unsigned a = 0; a < 3; ++a) {
                lo[a] = transform.row[a][3] + bounds->lo[a] * 0.5f;
                hi[a] = transform.row[a][3] + bounds->hi[a] * 0.5f;
            }
            if (r_outside(&frustum, lo, hi)) {
                r_skip(&draws.gaps, model->indices.first, model->indices.count);
                i += model->semis.count;
                continue;
            }
        }
        const bool hull = status || (part < SCENE_SHIP_COUNT * 4 && part % 4 != 3);
        if (hull && (supported & (1u << ship)))
            for (unsigned a = 0; a < 3; a++) transform.row[a][3] += lift[ship][a];
        const uint32_t range = hull ? contacts->ship[ship] : r_contact_range(contacts, instance->owner);
        transform.flags |= (range & 255u) << 8 | (range & 0xffff0000u);
        if (hull) transform.flags |= 1u << 24; /* opaque depth belongs to a ship */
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
    return draws;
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
    for (size_t i = 0; i < r->edit_count; ++i) {
        const RModelRange edit = r->edits[i];
        const uint32_t offset = edit.first * sizeof(uint32_t);
        upload(r, copy, r->indices, offset, offset, edit.count * sizeof(uint32_t), false);
    }
    const uint32_t face_prefix = r->face_first * sizeof(ModelFace);
    if (r->old_faces) {
        if (face_prefix)
            SDL_CopyGPUBufferToBuffer(copy, &(SDL_GPUBufferLocation){ .buffer = r->old_faces },
                &(SDL_GPUBufferLocation){ .buffer = r->faces.buffer }, face_prefix, false);
        SDL_ReleaseGPUBuffer(r->device, r->old_faces);
        r->old_faces = NULL;
    }
    if (r->face_bytes) upload(r, copy, r->faces, r->face_offset, face_prefix, r->face_bytes, !face_prefix);
    upload(r, copy, r->poses, r->pose_offset, 0, r->pose_count * sizeof(ModelPose), true);
}

void r_models_bind(const RModels *r, SDL_GPURenderPass *pass)
{
    SDL_BindGPUIndexBuffer(pass, &(SDL_GPUBufferBinding){ .buffer = r->indices.buffer }, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_BindGPUVertexStorageBuffers(pass, 0, (SDL_GPUBuffer *const[]){ r->points.buffer, r->faces.buffer, r->poses.buffer }, 3);
}

#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
/* The local coordinates are immutable within a scene resource epoch. Scenery
 * also has immutable faces. Ship owners can change skins, damage and LOD:
 * only reuse a buffer when its mesh and the complete face records match. */
typedef struct {
    GLuint buffers[2];
    uint32_t mesh, face_bytes;
    unsigned count;
    RGLModelRun runs[];
} GLModel;

typedef struct {
    GLModel *group;
    unsigned first_index, first_run, runs;
} GLScenery;

struct RGLModels {
    uint64_t epoch;
    uint32_t generation;
    GLModel *ships[SCENE_SHIP_COUNT * 4];
    GLScenery *scenery;
    size_t capacity;
};

static void release_model(RGL *gl, GLModel *model)
{
    if (!model) return;
    gl->DeleteBuffers(2, model->buffers);
    free(model);
}

void r_gl_models_release(RGL *gl)
{
    RGLModels *cache = gl->models;
    if (!cache) return;
    for (unsigned i = 0; i < SDL_arraysize(cache->ships); ++i) release_model(gl, cache->ships[i]);
    for (size_t i = 0; i < cache->capacity; ++i)
        if (!cache->scenery[i].first_index) release_model(gl, cache->scenery[i].group);
    free(cache->scenery);
    free(cache);
    gl->models = NULL;
}

static const SceneInstance *model_source(const RModels *r, const DecodedScene *scene,
                                         unsigned at, unsigned end, const ModelSpan **out)
{
    const uint32_t *indices = r->indices.cpu;
    const ModelFace *faces = r->faces.cpu;
    const ModelSpan *spans = r->spans.cpu;
    const ModelSpan *span = &spans[faces[indices[at] >> 2].pose];
    if (span->first != at || span->count > end - at) return NULL;
    *out = span;
    return (const void *)(scene->remastered.instances + span->instance);
}

static bool world_object(const DecodedScene *scene, const SceneInstance *instance)
{
    const unsigned object = instance->owner - SCENE_OWNER_TRACK;
    if (!scene->resident_world || instance->mode != SCENE_MODEL_WORLD ||
        object >= scene->scenery_cap || object >= INT16_MAX) return false;
    /* Baking in the origin must not round a local signed short. */
    for (unsigned a = 0; a < 3; ++a)
        if (instance->translation[a] < -(1 << 24) - INT16_MIN ||
            instance->translation[a] > (1 << 24) - INT16_MAX) return false;
    return true;
}

/* Adjacent static instances use one camera and buffer pair. Keep individual
 * index ranges so later visibility changes never require a re-upload. */
static GLModel *upload_model(RGL *gl, const RModels *r, const DecodedScene *scene,
                             unsigned first, unsigned end, bool scenery)
{
    /* A camera cut can expose dozens of groups. Spread buffer creation
     * over pictures; uncached objects still draw in the triangle stream. */
    if (gl->model_uploads >= 2) return NULL;
    unsigned n = 0, runs = 0, stop = first;
    while (stop < end) {
        const ModelSpan *span;
        const SceneInstance *instance = model_source(r, scene, stop, end, &span);
        if (!instance) break;
        if (scenery && (!world_object(scene, instance) ||
            gl->models->scenery[instance->owner - SCENE_OWNER_TRACK].group)) break;
        const SceneModelFace *source = (const void *)(instance + 1);
        const unsigned count = (instance->head.bytes - sizeof *instance) / sizeof *source;
        if (n + count > UINT16_MAX / 4) break;
        unsigned f = 0, changes = 1;
        for (; f < count; ++f) {
            const unsigned flags = source[f].flags;
            if ((flags & (SCENE_DRAW_RAMP | SCENE_DRAW_FADE)) || r_screen_material(source + f) ||
                (flags & (SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI)) == SCENE_DRAW_SEMI) break;
            if (f && ((flags ^ source[f - 1].flags) & SCENE_DRAW_CULL)) ++changes;
        }
        if (f != count) break;
        runs += changes;
        n += count;
        stop += span->count;
        if (!scenery) break;
    }
    if (!n) return NULL;
    const unsigned bytes = scenery ? 0 : n * sizeof(SceneModelFace);
    GLModel *model = malloc(sizeof *model + runs * sizeof(RGLModelRun) + bytes);
    if (!model) return NULL;
    RGLPacked *vertices = malloc(n * (4 * sizeof *vertices + 6 * sizeof(uint16_t)));
    if (!vertices) { free(model); return NULL; }
    uint16_t *indices = (void *)(vertices + 4 * n);
    unsigned nv = 0, ni = 0;
    const uint32_t *stream = r->indices.cpu;
    const ModelFace *faces = r->faces.cpu;
    model->face_bytes = bytes;
    model->count = 0;
    for (unsigned at = first; at < stop;) {
        const ModelSpan *span;
        const SceneInstance *instance = model_source(r, scene, at, stop, &span);
        const SceneModelFace *source = (const void *)(instance + 1);
        const uint32_t base = scene->models[instance->mesh].first;
        const unsigned count = (instance->head.bytes - sizeof *instance) / sizeof *source;
        const unsigned start = ni, run = model->count, id = stream[at] >> 2;
        uint16_t last[SCENE_MODEL_VERTICES] = {0};
        for (unsigned f = 0; f < count; ++f) {
            const SceneModelFace *face = source + f;
            const bool cull = face->flags & SCENE_DRAW_CULL;
            if (!f || model->runs[model->count - 1].cull != cull)
                model->runs[model->count++] = (RGLModelRun){ .cull = cull };
            RGLPacked v = {0};
            r_gl_pack_material(NULL, &v, faces[id + f].material);
            uint16_t corner[4];
            for (unsigned k = 0; k < face->corners; ++k) {
                const unsigned point = face->indices[k];
                const int16_t *xyz = scene->points[base + point];
                for (unsigned a = 0; a < 3; ++a)
                    v.xyz[a] = xyz[a] + (scenery ? instance->translation[a] : 0);
                v.uv[0] = face->uv[k] & 255u;
                v.uv[1] = face->uv[k] >> 8;
                memcpy(v.color, face->color[k], 3);
                v.color[3] = 255;
                /* Share a point only across matching UV, colour and material seams. */
                if (!last[point] || memcmp(&vertices[last[point] - 1], &v, sizeof v)) {
                    vertices[nv++] = v;
                    last[point] = nv;
                }
                corner[k] = last[point] - 1;
            }
            static const uint8_t order[] = {0, 1, 2, 1, 3, 2};
            const unsigned size = face->corners == 4 ? 6 : 3;
            for (unsigned k = 0; k < size; ++k) indices[ni++] = corner[order[k]];
            model->runs[model->count - 1].count += size;
        }
        if (scenery) {
            GLScenery *slot = &gl->models->scenery[instance->owner - SCENE_OWNER_TRACK];
            *slot = (GLScenery){model, start, run, model->count - run};
        } else {
            model->mesh = instance->mesh;
            memcpy(model->runs + runs, source, bytes);
        }
        at += span->count;
    }
    gl->GenBuffers(2, model->buffers);
    gl->BindBuffer(GL_ARRAY_BUFFER, model->buffers[0]);
    gl->BufferData(GL_ARRAY_BUFFER, nv * sizeof *vertices, vertices, GL_STATIC_DRAW);
    gl->BindBuffer(GL_ELEMENT_ARRAY_BUFFER, model->buffers[1]);
    gl->BufferData(GL_ELEMENT_ARRAY_BUFFER, ni * sizeof *indices, indices, GL_STATIC_DRAW);
    ++gl->model_uploads;
    free(vertices);
    return model;
}

/* Most hulls are nowhere near their candidate walls. In local space the
 * corner that minimises a plane is known from the signs of its normal.
 * Only run the contact shader if the bounds can reach the correction band. */
static bool needs_contacts(const ModelPose *pose, const RModelCamera *camera,
                           const RContacts *contacts, const SceneBounds *bounds)
{
    const unsigned first = (pose->flags >> 8) & 255u, count = (pose->flags >> 16) & 255u;
    for (unsigned i = 0; i < count; ++i) {
        const RWallPlane *wall = &contacts->plane[first + i];
        float n[3], minimum = 0;
        if (pose->flags & POSE_RESOLVED) memcpy(n, wall->normal, sizeof n);
        else {
            for (unsigned k = 0; k < 3; ++k) {
                n[k] = 0;
                for (unsigned a = 0; a < 3; ++a) n[k] += wall->normal[a] * camera->row[a][k];
                minimum += wall->normal[k] * camera->row[k][3];
            }
        }
        for (unsigned k = 0; k < 3; ++k) {
            float local = 0;
            for (unsigned a = 0; a < 3; ++a) local += n[a] * pose->row[a][k];
            minimum += n[k] * pose->row[k][3] + local * (local < 0 ? bounds->hi[k] : bounds->lo[k]);
        }
        /* Contact planes face the camera (negative distance). Keep a margin
         * for rounding when the plane and pose are composed in reverse order. */
        if (minimum <= 0.99f * wall->distance + 1.0f) return true;
    }
    return false;
}

static unsigned draw_resident(RGL *gl, const RModels *r, const DecodedScene *scene,
                              const RModelCamera *camera, const RContacts *contacts,
                              const ModelPose *pose, unsigned first, unsigned end)
{
    const ModelSpan *span;
    const SceneInstance *instance = model_source(r, scene, first, end, &span);
    if (!instance || pose->previous != UINT32_MAX || (pose->flags & POSE_SHELL) ||
        ((pose->flags >> 16) & 255u) > 12) return 0;
    const unsigned ship = instance->owner - SCENE_OWNER_SHIP;
    const bool scenery = world_object(scene, instance);
    if (!scenery && (ship >= SCENE_SHIP_COUNT * 4 || span->count < 24)) return 0;
    RGLModels *cache = gl->models;
    if (cache && (cache->epoch != scene->resource_epoch || cache->generation != scene->generation)) {
        r_gl_models_release(gl);
        cache = NULL;
    }
    if (!cache) {
        cache = calloc(1, sizeof *cache);
        if (!cache) return 0;
        cache->epoch = scene->resource_epoch;
        cache->generation = scene->generation;
        gl->models = cache;
    }
    if (scenery) {
        if (scene->scenery_cap > cache->capacity) {
            GLScenery *slots = realloc(cache->scenery, scene->scenery_cap * sizeof *slots);
            if (!slots) return 0;
            memset(slots + cache->capacity, 0, (scene->scenery_cap - cache->capacity) * sizeof *slots);
            cache->capacity = scene->scenery_cap;
            cache->scenery = slots;
        }
        const GLScenery *slot = &cache->scenery[instance->owner - SCENE_OWNER_TRACK];
        if (!slot->group && !upload_model(gl, r, scene, first, end, true)) return 0;
        const GLModel *group = slot->group;
        ModelPose world = *pose;
        for (unsigned a = 0; a < 3; ++a) world.row[a][3] -= instance->translation[a] * 0.5f;
        unsigned count = span->count, runs = slot->runs;
        const ModelFace *faces = r->faces.cpu;
        const uint32_t *indices = r->indices.cpu;
        const ModelPose *poses = r->poses.cpu;
        while (!world.flags && first + count < end) {
            const unsigned at = first + count;
            const ModelSpan *next;
            const SceneInstance *item = model_source(r, scene, at, end, &next);
            if (!item || !world_object(scene, item)) break;
            const GLScenery *part = &cache->scenery[item->owner - SCENE_OWNER_TRACK];
            if (part->group != group || part->first_index != slot->first_index + count) break;
            const ModelPose *other = &poses[faces[indices[at] >> 2].pose];
            if (other->flags) break;
            unsigned a = 0;
            while (a < 3 && other->row[a][3] - item->translation[a] * 0.5f == world.row[a][3]) ++a;
            if (a != 3) break;
            count += next->count;
            runs += part->runs;
        }
        r_gl_model_draw(gl, group->buffers[0], group->buffers[1], group->runs + slot->first_run,
                        slot->first_index, runs, &world, camera, contacts);
        return count;
    }
    GLModel **slot = &cache->ships[ship];
    GLModel *model = *slot;
    if (!model || model->mesh != instance->mesh) {
        GLModel *replacement = upload_model(gl, r, scene, first, end, false);
        if (!replacement) return 0;
        release_model(gl, model);
        *slot = model = replacement;
    } else if (model->face_bytes != instance->head.bytes - sizeof *instance ||
               memcmp(model->runs + model->count, instance + 1, model->face_bytes)) return 0;
    ModelPose rigid;
    if ((pose->flags & 0xff0000u) &&
        !needs_contacts(pose, camera, contacts, &scene->models[instance->mesh].bounds)) {
        rigid = *pose;
        rigid.flags &= ~0xff0000u;
        pose = &rigid;
    }
    r_gl_model_draw(gl, model->buffers[0], model->buffers[1], model->runs, 0, model->count,
                    pose, camera, contacts);
    return span->count;
}

/* GLES2 has no core fragment depth output. Apply the reverse-Z contact
 * correction at corners instead, moving along each ray to keep coverage. */
static void model_depth(float p[3], uint32_t flags, const RContacts *contacts)
{
    if ((flags & POSE_SHELL) && p[2] > 1) {
        const float scale = SDL_max(1.0f, p[2] - 2) / p[2];
        for (unsigned a = 0; a < 3; ++a) p[a] *= scale;
    }
    const unsigned first = (flags >> 8) & 255u, count = (flags >> 16) & 255u;
    float nearest = 0;
    for (unsigned i = 0; i < count; ++i) {
        const RWallPlane *plane = &contacts->plane[first + i];
        const float *n = plane->normal;
        const float ratio = (n[0] * p[0] + n[1] * p[1] + n[2] * p[2]) / plane->distance;
        if (ratio > 0.99f && ratio > nearest && ratio < 0.97f * p[2]) nearest = ratio;
    }
    if (nearest) {
        const float scale = 1 / (1.005f * nearest + 0.015f);
        for (unsigned a = 0; a < 3; ++a) p[a] *= scale;
    }
}

/* Faces share point indices, but not their colors or UVs. Cache the
 * camera transform and contact correction for the current pose only. */
typedef struct {
    uint32_t valid[8];
    float xyz[256][3];
} ModelPoints;

static void model_point(float xyz[3], const DecodedScene *scene, const RModelCamera *camera,
                        const RContacts *contacts, const ModelPose *pose, unsigned vertex)
{
    const int16_t *p = scene->points[pose->first + vertex];
    float local[3] = { p[0], p[1], p[2] };
    if (pose->previous != UINT32_MAX) {
        const int16_t *old = scene->points[pose->previous + vertex];
        for (unsigned a = 0; a < 3; ++a) local[a] = old[a] + (p[a] - old[a]) * pose->blend;
    }
    float relative[3];
    float *point = pose->flags & POSE_RESOLVED ? xyz : relative;
    for (unsigned a = 0; a < 3; ++a) {
        const float *r = pose->row[a];
        point[a] = r[3] + (r[0] * local[0] + r[1] * local[1] + r[2] * local[2]);
    }
    if (!(pose->flags & POSE_RESOLVED)) {
        for (unsigned a = 0; a < 3; ++a) {
            const float *r = camera->row[a];
            xyz[a] = r[0] * relative[0] + r[1] * relative[1] + r[2] * relative[2] + r[3];
        }
    }
    model_depth(xyz, pose->flags, contacts);
}

static void model_vertex(RGLVertex *out, const DecodedScene *scene, const RModelCamera *camera,
                         const RContacts *contacts, const ModelPose *pose, const ModelFace *face,
                         unsigned k, ModelPoints *points)
{
    const uint32_t corner = face->corner[k], vertex = corner & 255u, color = face->color[k];
    const uint32_t bit = 1u << (vertex & 31);
    if (!points) {
        model_point(out->xyz, scene, camera, contacts, pose, vertex);
    } else {
        if (!(points->valid[vertex >> 5] & bit)) {
            model_point(points->xyz[vertex], scene, camera, contacts, pose, vertex);
            points->valid[vertex >> 5] |= bit;
        }
        memcpy(out->xyz, points->xyz[vertex], sizeof out->xyz);
    }
    out->material = face->material;
    out->uv[0] = (corner >> 8) & 255u;
    out->uv[1] = (corner >> 16) & 255u;
    for (unsigned a = 0; a < 3; ++a) {
        const unsigned shift = a * 8;
        int channel = (color >> shift) & 255u;
        if (color & (1u << 24)) {
            const int next = face->corner[a] >> 24, start = (face->color[0] >> shift) & 255u;
            channel = (int)SDL_roundf(channel + (next - start) * camera->pal_phase);
            channel = SDL_clamp(channel, 0, 255);
        }
        out->color[a] = (uint8_t)channel;
    }
    out->color[3] = 255;
}

void r_gl_models(RGL *gl, const RModels *models, const DecodedScene *scene, const RModelCamera *camera,
                 const RContacts *contacts, uint32_t first, uint32_t count)
{
    const uint32_t *indices = models->indices.cpu;
    const ModelFace *faces = models->faces.cpu;
    const ModelPose *poses = models->poses.cpu;
    ModelPoints cache;
    ModelPoints *points = count > 6 ? &cache : NULL;
    const ModelPose *last = NULL;
    for (uint32_t i = first; i < first + count; i += 3) {
        const uint32_t id = indices[i] >> 2;
        const ModelFace *face = &faces[id];
        const ModelPose *pose = &poses[face->pose];
        if (points && last != pose) {
            /* Sorted transparent faces stay in the original streaming path. */
            const unsigned drawn = draw_resident(gl, models, scene, camera, contacts, pose, i, first + count);
            if (drawn) {
                i += drawn - 3;
                continue;
            }
            memset(points->valid, 0, sizeof points->valid);
            last = pose;
        }
        RGLFade fade;
        if (face->fade) {
            fade.material = face->fade_material;
            fade.uv = face->fade >> 16;
            fade.weight = ((face->fade & 255u) + camera->pal_phase) / ((face->fade >> 8) & 255u);
        }
        RGLVertex triangle[3];
        for (unsigned k = 0; k < 3; ++k)
            model_vertex(&triangle[k], scene, camera, contacts, pose, face, indices[i + k] & 3u, points);
        r_gl_triangle(gl, triangle, face->fade ? &fade : NULL);
        /* pack_model orders a quad as 012, 132. Reuse its shared edge. */
        if (i + 3 < first + count && (indices[i + 3] >> 2) == id) {
            i += 3;
            triangle[0] = triangle[1];
            model_vertex(&triangle[1], scene, camera, contacts, pose, face, 3, points);
            r_gl_triangle(gl, triangle, face->fade ? &fade : NULL);
        }
    }
}
#endif
