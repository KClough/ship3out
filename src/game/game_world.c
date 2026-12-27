/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_renderer_internal.h"
#include "game_visibility.h"
#include "scene_record.h"
#include <string.h>
#include <stdlib.h>
#ifdef SHIP_PSX
#include "scenery.h"
#endif
extern const u8 triangle_subdivision_levels[32], triangle_subdivision_vertex_indices[36];
/* Record the same root and geometry offset used for the projected strips. */
static void scene_camera(const ShipGameRenderer *game, const ViewObject *eye, const MATRIX *rotation)
{
    const Gte *gte=game->renderer->gte;
    ShipSceneCamera scene={
        .geometry={(int16_t)((int32_t)gte_read_ctrl(gte,24)>>16),(int16_t)((int32_t)gte_read_ctrl(gte,25)>>16)},
        .position={eye->x,eye->y,eye->z},
        .aspect=game->aspect,.screen=game->screen,.distance=game->distance,
    };
    for(unsigned i=0;i<9;++i)scene.rotation[i]=rotation->m[i/3][i%3];
    ship_scene_camera(&scene);
}

static void strip_points(const TrackFace *face, const TrackFace *previous, int32_t index[4])
{
    index[0] = previous ? previous->point[0] : face->point[3];
    index[1] = face->point[0];
    index[2] = previous ? previous->point[1] : face->point[2];
    index[3] = face->point[1];
}

static void verify_strip(const ShipGameRenderer *game, const Circuit *c, const Section *section,
                        unsigned selector, bool visible, const POLY_FT4 *witness)
{
    const TrackFace *previous = NULL;
    const ShipTrackVertex *work = game->renderer->track_workspace;
    for (unsigned i = 0; i < (unsigned)section->face_count; i++) {
        const TrackFace *face = &c->faces[section->face + i];
        int32_t index[4];
        strip_points(face, previous, index);
        previous = face;
        int32_t xyz[4][3];
        for (unsigned k = 0; k < 4; k++) {
            const TrackPoint *point = &c->points[index[k]];
            xyz[k][0] = point->vx; xyz[k][1] = point->vy; xyz[k][2] = point->vz;
        }
        const ShipTrackVertex *v[4] = { work + i * 2, work + i * 2 + 2, work + i * 2 + 1, work + i * 2 + 3 };
        uint32_t xy[4];
        int common = 15;
        bool near = false;
        for (unsigned k = 0; k < 4; k++) {
            xy[k] = (uint16_t)v[k]->sx | (uint32_t)(uint16_t)v[k]->sy << 16;
            common &= v[k]->outside;
            near |= v[k]->depth < 125;
        }
        /* Unsubdivided, unclipped strips have a direct packet witness. */
        if (witness && visible && selector <= 1 && !common && !near) {
            memcpy(&xy[0], &witness->x0, 4); memcpy(&xy[1], &witness->x1, 4);
            memcpy(&xy[2], &witness->x2, 4); memcpy(&xy[3], &witness->x3, 4);
            witness++;
        }
        for (unsigned k = 0; k < 4; k++) ship_scene_world_projection(xyz[k], xy[k], "track strip");
    }
}

static void record_object(const VariableRecordList *list, unsigned index, s32 x, s32 y, s32 z)
{
    const SceneInstance instance = { .mode = SCENE_MODEL_WORLD, .owner = SCENE_OWNER_TRACK + index,
        .translation = {x, y, z} };
    if (ship_scene_classic) ship_game_classic_detail(list, &instance, NULL, 20);
    else ship_game_model_detail(list, &instance, NULL, NULL);
}

/* The loader owns the section graph, retail lists and object table.
 * Flatten both track topologies once in Full submission order. Bind by
 * index, never by a pointer into the race heap. */
typedef struct {
    uint32_t id, revision, triangle, owner;
    int32_t point[4];
} WorldBinding;

static struct {
    WorldBinding *bindings;
    size_t *section_start;
    int32_t (*xyz)[4][3];
    SceneDraw *triangles;
    size_t count, triangle_count;
    uint32_t revision;
} inventory;

static void prepare_track(const ShipCircuitResources *resources)
{
    const uint32_t revision = ship_scene_geometry_revision();
    if (inventory.revision == revision) return;
    if (!inventory.revision) {
        inventory.xyz = calloc(inventory.count, sizeof *inventory.xyz);
        inventory.triangles = calloc(inventory.triangle_count, sizeof *inventory.triangles);
        if ((!inventory.xyz && inventory.count) || (!inventory.triangles && inventory.triangle_count)) abort();
    }
    for (size_t i = 0; i < inventory.count; ++i) {
        WorldBinding *binding = &inventory.bindings[i];
        const bool strip = binding->id < SCENE_MESH_BATCH;
#ifndef SHIP_PSX
        if (!strip && !inventory.revision) {
            const unsigned slot = binding->id - SCENE_MESH_BATCH;
            ShipCircuitTriangle scratch;
            const ShipRenderTriangle *t = &ship_circuit_triangle(&resources->batches[slot / 32],
                                                                 slot % 32, &scratch)->triangle;
            SceneDraw *draw = &inventory.triangles[binding->triangle];
            *draw = ship_circuit_triangle_material(t);
            draw->batch_flags = t->flags;
        }
#endif
        for (unsigned k = 0; k < (strip ? 4u : 3u); ++k) {
            if (inventory.revision && SHIP_SCENE_POINT_REVISION(binding->point[k]) <= inventory.revision) continue;
            binding->revision = revision;
            const TrackPoint *p = &resources->circuit.points[binding->point[k]];
            inventory.xyz[i][k][0] = p->vx;
            inventory.xyz[i][k][1] = p->vy;
            inventory.xyz[i][k][2] = p->vz;
        }
    }
    inventory.revision = revision;
}

#ifndef SHIP_PSX
static void prepare_objects(const void *context)
{
    const ShipCircuitResources *resources = context;
    for (size_t i = 0; i < resources->object_count; ++i) {
        const TrackObject *object = resources->objects[i];
        record_object(&object->list, i, object->x, object->y, object->z);
    }
}

void ship_game_world_load(const ShipCircuitResources *resources)
{
    /* The mesh inventory is only consumed by scene recording. */
    if (!ship_game_world_storage.repeats) return;
    free(inventory.bindings);
    free(inventory.section_start);
    free(inventory.xyz);
    free(inventory.triangles);
    memset(&inventory, 0, sizeof inventory);
    const Circuit *c = &resources->circuit;
    size_t count = 0;
    for (int j = 0; j < c->section_count; ++j)
        count += c->sections[j].face_count + (resources->batches ? resources->batches[j].count : 0);
    if (count) {
        inventory.bindings = calloc(count, sizeof *inventory.bindings);
        if (!inventory.bindings) abort();
    }
    inventory.section_start = calloc((size_t)c->section_count + 1, sizeof *inventory.section_start);
    if (!inventory.section_start) abort();
    for (int j = 0; j < c->section_count; ++j) {
        inventory.section_start[j] = inventory.count;
        const Section *section = &c->sections[j];
        for (int i = 0; i < section->face_count; ++i) {
            const TrackFace *face = &c->faces[section->face + i];
            WorldBinding *binding = &inventory.bindings[inventory.count++];
            binding->id = SCENE_MESH_STRIP + (section->face + i) * 2 + (i == 0);
            strip_points(face, i ? face - 1 : NULL, binding->point);
            for (unsigned k = 0; k < 4; ++k)
                if ((unsigned)binding->point[k] >= (unsigned)c->point_count) abort();
        }
        if (!resources->batches) continue;
        const ShipCircuitBatch *batch = &resources->batches[j];
        for (unsigned i = 0; i < batch->count; ++i) {
            ShipCircuitTriangle scratch;
            const ShipCircuitTriangle *entry = ship_circuit_triangle(batch, i, &scratch);
            const ShipRenderTriangle *t = &entry->triangle;
            if (!t->visible) continue;
            WorldBinding *binding = &inventory.bindings[inventory.count++];
            binding->id = SCENE_MESH_BATCH + j * 32 + i;
            binding->triangle = inventory.triangle_count++;
            if (entry->owner_frame) binding->owner = entry->owner_index + 1;
            for (unsigned k = 0; k < 3; ++k)
                binding->point[k] = (const TrackPoint *)(const void *)t->point[k] - c->points;
        }
    }
    inventory.section_start[c->section_count] = inventory.count;
    if (ship_scene_eager_world()) {
        prepare_track(resources);
        ship_scene_prepare_scenery(prepare_objects, resources);
    }
}
#endif

static void record_section(const ShipGameRenderer *game, unsigned section, unsigned selector,
                           const uint32_t *visible)
{
    for (size_t i = inventory.section_start[section]; i < inventory.section_start[section + 1]; ++i) {
        const WorldBinding *binding = &inventory.bindings[i];
        const TrackFace *face = NULL;
        const SceneDraw *triangle = NULL;
        if (binding->id < SCENE_MESH_BATCH) {
            face = &game->circuit->circuit.faces[binding->id / 2];
            const unsigned flip = !!(face->flags & 4);
            ship_scene_track_bank(2 * face->texture_index + flip, game->banks[face->texture_index][flip].bytes);
        } else {
            if (ship_scene_classic && !ship_scene_classic_full && binding->owner) {
                const unsigned id = binding->owner - 1;
                if (id >= game->circuit->object_count || !(visible[id / 32] & (1u << (id % 32)))) continue;
            }
            triangle = &inventory.triangles[binding->triangle];
        }
        ship_scene_track(inventory.count, i, binding->id, binding->revision, inventory.xyz[i],
                         selector, face, triangle);
    }
}

static void record_radius(const ShipGameRenderer *game, const uint32_t *visible)
{
    const Circuit *c = &game->circuit->circuit;
    for (int32_t i = 0; i < c->section_count; ++i) {
        const Section *section = &c->sections[i];
        if (!ship_scene_in_range(section->pos[0], section->pos[1], section->pos[2])) continue;
        record_section(game, i, 0, NULL);
    }
    for (size_t i = 0; i < game->circuit->object_count; ++i) {
        const TrackObject *object = game->circuit->objects[i];
        if (visible && (visible[i / 32] & (1u << (i % 32)))) continue;
        if (ship_scene_in_range(object->x, object->y, object->z))
            record_object(&object->list, i, object->x, object->y, object->z);
    }
}

static void record_sections(const ShipGameRenderer *game, const u16 *words, int count, const uint32_t *visible)
{
    const Circuit *c = &game->circuit->circuit;
    uint32_t recorded[(1024 + 7 + 31) / 32] = {0};
    for (int i = 0; i < count; ++i) {
        const unsigned word = words[i], start = word & 1023, n = ((word >> 10) & 7) + 1;
        for (unsigned j = start; j < start + n; ++j) {
            if (!ship_scene_classic || ship_scene_classic_full) {
                const uint32_t bit = UINT32_C(1) << (j % 32);
                if (!ship_scene_classic && (recorded[j / 32] & bit)) continue;
                recorded[j / 32] |= bit;
            }
            record_section(game, j, word >> 13, visible);
        }
    }
    if (!ship_scene_classic_full) return;
    /* Keep the exact selector and order for every authored strip. Only
     * append the missing sections, at native coarse detail. */
    for (int j = 0; j < c->section_count; ++j) {
        if ((unsigned)j / 32 < sizeof recorded / sizeof *recorded && (recorded[j / 32] & (1u << (j % 32))))
            continue;
        record_section(game, j, 0, visible);
    }
    for (size_t i = 0; i < game->circuit->object_count; ++i) {
        const TrackObject *object = game->circuit->objects[i];
        if (visible[i / 32] & (1u << (i % 32))) continue;
        record_object(&object->list, i, object->x, object->y, object->z);
    }
}

/* A name-word stamp is not a scene selection: even a repeated camera
 * publishes its own world, with one record per authored object index. */
static struct {
    uint32_t visible[(INT16_MAX + 1) / 32];
    bool observe;
} recording;

static void begin_selection(const ShipGameRenderer *game, bool observe)
{
    prepare_track(game->circuit);
    recording.observe = observe;
    memset(recording.visible, 0, (game->circuit->object_count + 31) / 32 * sizeof *recording.visible);
}

static void select_object(const VariableRecordList *list, unsigned index, s32 x, s32 y, s32 z)
{
    const uint32_t bit = UINT32_C(1) << (index % 32);
    uint32_t *word = &recording.visible[index / 32];
    if (*word & bit) return;
    *word |= bit;
    if (!recording.observe && ship_scene_in_range(x, y, z)) {
        const uint64_t timer = ship_scene_time();
        record_object(list, index, x, y, z);
        ship_scene_timed(timer);
    }
}

static void sample_object(const void *context, unsigned index)
{
    const ShipCircuitResources *resources = context;
    const TrackObject *object = resources->objects[index];
    select_object(&object->list, index, object->x, object->y, object->z);
}

static void record_sample(const void *context, const ShipWorldSample *sample)
{
    const ShipGameRenderer *game = context;
    if (ship_scene_classic || ship_scene_original_distance()) {
        /* A new presentation sample has no live visit. Read the lists
         * without installing poses, stamping objects or touching the GTE. */
        begin_selection(game, false);
        const Section *view = sample->section;
        const unsigned direction = sample->direction;
        ship_game_visible_objects(game->circuit, view, direction, sample_object, game->circuit);
        record_sections(game, view->visibility_lists[direction], view->visibility_counts[direction],
                        recording.visible);
    } else {
        prepare_track(game->circuit);
        record_radius(game, NULL);
    }
}

void ship_game_frozen_world(const ShipGameRenderer *game, const ShipWorldSample *sample)
{
    if (ship_scene_classic) ship_scene_classic_frustum(game->renderer);
    ship_scene_world_begin(sample->section, sample->direction);
    record_sample(game, sample);
    ship_scene_world_end();
}

static bool radius_changed(const ShipCircuitResources *resources, const int32_t from[3], const int32_t to[3])
{
    if (!memcmp(from, to, 3 * sizeof *from)) return false;
    for (int i = 0; i < resources->circuit.section_count; ++i) {
        const Section *s = &resources->circuit.sections[i];
        if (ship_scene_in_range_at(from, s->pos[0], s->pos[1], s->pos[2]) !=
            ship_scene_in_range_at(to, s->pos[0], s->pos[1], s->pos[2])) return true;
    }
    for (size_t i = 0; i < resources->object_count; ++i) {
        const TrackObject *o = resources->objects[i];
        if (ship_scene_in_range_at(from, o->x, o->y, o->z) != ship_scene_in_range_at(to, o->x, o->y, o->z))
            return true;
    }
    return false;
}

void ship_game_sample_world(const ShipGameRenderer *game, uint32_t serial, unsigned view,
                            const ViewCamera *camera, bool override, const int32_t eye[3])
{
    const ShipWorldSample *last = ship_scene_world_sample(serial, view);
    if (!last) return;
    ShipWorldSample sample = {.section = camera->section, .eye = {eye[0], eye[1], eye[2]}};
    if (ship_scene_original_distance() || ship_scene_classic) {
        sample.direction = override ? 2 : ship_game_camera_direction(&game->circuit->circuit, camera);
        if (last->section == sample.section && last->direction == sample.direction) return;
    } else if (!radius_changed(game->circuit, last->eye, eye)) return;
    ship_scene_world_replace(view, &sample, record_sample, game);
}

static void world_objects(ShipGameRenderer *game, const ShipWorldView *world, const MATRIX *rotation)
{
    const ViewObject *eye = world->eye;
#ifdef SHIP_PSX
    /* Protect the final writer of all particle-readable scratch words,
     * and the entire suffix after it, even when they emit no packets. */
    const PsxSceneryView view = psx_scenery_view(game->renderer, rotation);
    size_t protect = view.screen ? world->object_count : 0;
    while (protect) {
        const ShipWorldObject *object = &world->objects[--protect];
        const VariableRecordList *list = &game->circuit->objects[object->index]->list;
        unsigned count = (list->vertex_count + 2u) & ~1u;
        if (object->fresh && count <= 128 &&
            count * sizeof(ShipModelVertex) >= (3 + SCENE_PARTICLE_COUNT) * sizeof(u32)) break;
    }
#else
    (void)rotation;
#endif
    for (size_t i = 0; i < world->object_count; ++i) {
        const ShipWorldObject *object = &world->objects[i];
        const unsigned index = object->index;
        const TrackObject *model = game->circuit->objects[index];
        const VariableRecordList *list = &model->list;
#ifdef SHIP_PSX
        /* Both samples finish before the next update. The authored
         * coordinates are stable; only the view and stamp are mutable. */
        const s32 p[] = {model->x, model->y, model->z};
#else
        const s32 *p = object->origin;
#endif
        if (ship_scene_on) select_object(list, index, p[0], p[1], p[2]);
        if (!object->fresh) continue;
        ShipModelSettings settings = {.depth_bias = 20, .track_space = true, .translation = {
            (u32)eye->x + (u32)p[0], (u32)eye->y + (u32)p[1], (u32)eye->z + (u32)p[2]}};
#ifdef SHIP_PSX
        if (i < protect && list->vertex_count >= 15 &&
            psx_scenery_outside(game->renderer->gte, &view, &settings, list->unknown_11)) continue;
#endif
        const bool record = ship_scene_on && recording.observe && ship_scene_in_range(p[0], p[1], p[2]);
        ship_game_model(game, list, NULL, &settings,
                        record ? SCENE_OWNER_TRACK + index : SHIP_MODEL_QUEUE_ONLY, p, NULL);
    }
}

void ship_game_draw_world(ShipGameRenderer *game, const ShipWorldView *world)
{
    if (!world || !world->eye) {
        game->renderer->scratch_only = false;
        return;
    }
    const ViewObject *eye = world->eye;
    const MATRIX *rotation = ship_game_camera_matrix(game, (const TransformObject *)eye->rotation);
    if (ship_scene_on) scene_camera(game, eye, rotation);
    game->renderer->scratch_only = ship_scene_on && game->renderer->scratch_only && ship_scene_replaces_world();
    const Section *view = world->section;
    const unsigned direction = world->direction;
    const u16 *words=view->visibility_lists[direction];s16 count=view->visibility_counts[direction];
    const Circuit *c = &game->circuit->circuit;
    ShipRenderer *renderer = game->renderer;
    /* Only the diagnostic needs to observe retail model submission. */
    const bool observe = ship_scene_on && ship_scene_check_projection();
    if (ship_scene_classic) {
        ship_scene_classic_frustum(renderer);
        ship_scene_classic_runs(renderer->ot, SCENE_CLASSIC_EARLY);
    }
    if (ship_scene_on) {
        ship_scene_world_begin(view, direction);
        const uint64_t timer = ship_scene_time();
        begin_selection(game, observe);
        ship_scene_timed(timer);
    }
    /* Strips start at shared word four. Three faces write eight vertices
     * even on rejection, replacing every strip word a particle can read.
     * No strip writes the pad halfwords. Keep the suffix after that writer,
     * including short strips whose subdivided edge may leave a live word. */
    s16 first = 0;
    if (renderer->scratch_only) {
        first = count;
        if (renderer->track_workspace == (ShipTrackVertex *)(renderer->shared + 4)) {
            while (first > 0) {
                const u16 word = words[--first];
                const unsigned start = word & 0x3ff, n = ((word >> 10) & 7) + 1;
                if (start + n > (u32)c->section_count) abort();
                if (c->sections[start + n - 1].face_count >= 3) break;
            }
        }
    }
#ifdef SHIP_PSX
    const Section *previous = NULL;
#endif
    for(s16 i=first;i<count;++i){
        u16 word=words[i];unsigned start=word&0x3ff,n=((word>>10)&7)+1,selector=word>>13;
        if(start+n>(u32)c->section_count)abort();
        renderer->translation[0]=eye->x;renderer->translation[1]=eye->y;renderer->translation[2]=eye->z;
        for(unsigned j=0;j<n;++j){const Section *section=&c->sections[start+j];
            const POLY_FT4 *packet=renderer->quads;
            const bool visible=ship_renderer_track(renderer,(const ShipTrackPoint *)c->points,(const ShipTrackFace *)c->faces,
                section->face,section->face_count,selector,
#ifdef SHIP_PSX
                previous && previous->face_count >= section->face_count ?
                    (const ShipTrackFace *)c->faces + previous->face : NULL,
#endif
                (const u8 *)game->banks);
#ifdef SHIP_PSX
            previous = section;
#endif
            if (observe) {
                const uint64_t timer = ship_scene_time();
                verify_strip(game,c,section,selector,visible,packet);
                ship_scene_timed(timer);
            }
        }
    }
    world_objects(game, world, rotation);
    memcpy(renderer->triangle_workspace->subdivision, triangle_subdivision_levels, 32);
    memcpy(renderer->triangle_workspace->indices, triangle_subdivision_vertex_indices, 36);
    renderer->clip->mode=2;renderer->clip->depth_bias=20;renderer->clip->count=3;
    for(s16 i=0;i<count;++i){
        u16 word=words[i];unsigned start=word&0x3ff,n=((word>>10)&7)+1;
        renderer->translation[0]=eye->x;renderer->translation[1]=eye->y;renderer->translation[2]=eye->z;
#ifdef SHIP_PSX
        ship_circuit_draw_batches(game->circuit, start, n, renderer, world->stamp, word >> 13, world->seen);
#else
        for (unsigned j = start; j < start + n; ++j) {
            ship_circuit_draw_batch(&game->circuit->batches[j], renderer, world->stamp, word >> 13, world->seen);
        }
#endif
    }
    if (ship_scene_on) {
        const uint64_t timer = ship_scene_time();
        if (ship_scene_classic || ship_scene_original_distance())
            record_sections(game, words, count, recording.visible);
        else
            record_radius(game, recording.visible);
        ship_scene_world_end();
        ship_scene_timed(timer);
    }
    if (ship_scene_classic) ship_scene_classic_mark(renderer->ot);
}

/* The hardware renderers submit only fresh models. Only the scene recorder
 * needs the much larger list containing repeated indices. */
#if defined(SHIP_DS) && !defined(DRV_SCENE_RECORD)
enum { KEEP_REPEATS = 0 };
#else
enum { KEEP_REPEATS = SHIP_SCENE_AVAILABLE };
#endif
static ShipWorldObject selection[KEEP_REPEATS ? INT16_MAX + 1 : 1024];
const ShipWorldSink ship_game_world_storage = {
    .storage = selection,
    .capacity = sizeof selection / sizeof *selection,
    .repeats = KEEP_REPEATS,
};
