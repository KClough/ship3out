/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_renderer_internal.h"
#include "scene_record.h"
#include <string.h>
extern const u8 triangle_subdivision_levels[32], triangle_subdivision_vertex_indices[36];
/* R: the inputs ship_game_camera_matrix and the track draw read, as they read
 * them; the geometry offset is the one SetGeomOffset left in the GTE. */
static void scene_camera(const ShipGameRenderer *game, const ViewCamera *camera)
{
    const TransformObject *root=(const TransformObject *)camera->object->rotation;
    while(root->parent)root=root->parent;
    const MATRIX *rotation=(const MATRIX *)root;
    const Gte *gte=game->renderer->gte;
    ShipSceneCamera scene={
        .geometry={(int16_t)((int32_t)gte_read_ctrl(gte,24)>>16),(int16_t)((int32_t)gte_read_ctrl(gte,25)>>16)},
        .position={camera->object->x,camera->object->y,camera->object->z},
        .aspect=game->aspect,.screen=game->screen,.distance=game->distance,
    };
    for(unsigned i=0;i<9;++i)scene.rotation[i]=rotation->m[i/3][i%3];
    ship_scene_camera(&scene);
}

static void scene_strip(const ShipGameRenderer *game, const Circuit *c, const Section *section,
                        unsigned selector, bool visible, const POLY_FT4 *witness)
{
    const TrackFace *previous = NULL;
    const ShipTrackVertex *work = game->renderer->track_workspace;
    for (unsigned i = 0; i < (unsigned)section->face_count; i++) {
        const TrackFace *face = &c->faces[section->face + i];
        const unsigned index[4] = { previous ? previous->point[0] : face->point[3], face->point[0],
                                    previous ? previous->point[1] : face->point[2], face->point[1] };
        previous = face;
        int32_t xyz[4][3];
        for (unsigned k = 0; k < 4; k++) {
            const TrackPoint *point = &c->points[index[k]];
            xyz[k][0] = point->vx; xyz[k][1] = point->vy; xyz[k][2] = point->vz;
        }
        if (witness) {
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
            if (visible && selector <= 1 && !common && !near) {
                memcpy(&xy[0], &witness->x0, 4); memcpy(&xy[1], &witness->x1, 4);
                memcpy(&xy[2], &witness->x2, 4); memcpy(&xy[3], &witness->x3, 4);
                witness++;
            }
            for (unsigned k = 0; k < 4; k++) ship_scene_world_projection(xyz[k], xy[k], "track strip");
            continue;
        }
        const unsigned mirror = (face->flags & 4) != 0;
        const unsigned bank = 2 * face->texture_index + mirror;
        const uint8_t *tiles = game->banks[face->texture_index][mirror].bytes;
        ship_scene_track_bank(bank, tiles);
        SceneDraw draw = { .corners = 4, .flags = SCENE_DRAW_TEXTURED, .bank = bank, .strip_selector = selector };
        if (face->flags & 1) draw.flags |= SCENE_DRAW_FLOOR;
        for (unsigned k = 0; k < 4; k++) memcpy(draw.color[k], face->tint_bytes, 3);
        /* A face can be the start of one strip and continue another. Its
         * trailing vertices differ between the two cases. */
        ship_scene_draw(SCENE_MESH_STRIP + (section->face + i) * 2 + (i == 0), xyz, draw);
    }
}

static void record_object(const TrackObject *object, unsigned index)
{
    const SceneInstance instance = { .mode = SCENE_MODEL_WORLD, .owner = SCENE_OWNER_TRACK + index,
        .translation = {object->x, object->y, object->z} };
    if (ship_scene_classic) ship_game_classic_detail(&object->list, &instance, NULL, 20);
    else ship_game_model_detail(&object->list, &instance, NULL, NULL);
}

static void record_radius(const ShipGameRenderer *game, bool sampled)
{
    const Circuit *c = &game->circuit->circuit;
    for (int32_t i = 0; i < c->section_count; ++i) {
        const Section *section = &c->sections[i];
        if (!ship_scene_in_range(section->pos[0], section->pos[1], section->pos[2])) continue;
        scene_strip(game, c, section, 0, false, NULL);
        ship_circuit_record_batch(game->circuit, i, game->frame, 0, NULL);
    }
    for (size_t i = 0; i < game->circuit->object_count; ++i) {
        const TrackObject *object = game->circuit->objects[i];
        if (!sampled && ship_track_object_stamp(object) == game->frame) continue;
        if (ship_scene_in_range(object->x, object->y, object->z)) record_object(object, i);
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
            scene_strip(game, c, &c->sections[j], word >> 13, false, NULL);
            ship_circuit_record_batch(game->circuit, j, game->frame, word >> 13, visible);
        }
    }
    if (!ship_scene_classic_full) return;
    /* Keep the exact selector and order for every authored strip. Only
     * append the missing sections, at native coarse detail. */
    for (int j = 0; j < c->section_count; ++j) {
        if ((unsigned)j / 32 < sizeof recorded / sizeof *recorded && (recorded[j / 32] & (1u << (j % 32))))
            continue;
        scene_strip(game, c, &c->sections[j], 0, false, NULL);
        ship_circuit_record_batch(game->circuit, j, game->frame, 0, NULL);
    }
    for (size_t i = 0; i < game->circuit->object_count; ++i) {
        const TrackObject *object = game->circuit->objects[i];
        if (visible ? (visible[i / 32] & (1u << (i % 32))) != 0 : ship_track_object_stamp(object) == game->frame)
            continue;
        record_object(object, i);
    }
}

/* Do not rerun ship_game_visibility or ship_game_render_world. Their stamps,
 * transforms, ordering tables and GTE state belong to the next game update. */
static void record_sample(const void *context, const ShipWorldSample *sample)
{
    const ShipGameRenderer *game = context;
    if (!ship_scene_original_distance() && !ship_scene_classic) {
        record_radius(game, true);
        return;
    }
    const Circuit *c = &game->circuit->circuit;
    const u16 *words = sample->section->visibility_lists[sample->direction];
    const int count = sample->section->visibility_counts[sample->direction];
    /* Section object indices are signed halfwords, often shared by neighbours. */
    uint32_t visible[(INT16_MAX + 1) / 32];
    memset(visible, 0, (game->circuit->object_count + 31) / 32 * sizeof *visible);
    for (int i = 0; i < count; ++i) {
        const unsigned word = words[i], start = word & 1023, n = ((word >> 10) & 7) + 1;
        if (start + n > (unsigned)c->section_count) abort();
        if (!(word >> 13)) continue;
        for (unsigned j = start; j < start + n; ++j) {
            const Section *section = &c->sections[j];
            for (int k = section->object_count - 1; k >= 0; --k) {
                const unsigned index = section->objects[k];
                if (index >= game->circuit->object_count) abort();
                const uint32_t bit = UINT32_C(1) << (index % 32);
                if (visible[index / 32] & bit) continue;
                visible[index / 32] |= bit;
                record_object(game->circuit->objects[index], index);
            }
        }
    }
    record_sections(game, words, count, visible);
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
        sample.direction = override ? 2 : ship_game_camera_direction(game->circuit, camera);
        if (last->section == sample.section && last->direction == sample.direction) return;
    } else if (!radius_changed(game->circuit, last->eye, eye)) return;
    ship_scene_world_replace(view, &sample, record_sample, game);
}

void ship_game_render_world(ShipGameRenderer *game, ViewCamera *camera)
{
    s32 slot=-1;
    if(camera==game->cameras[0])slot=0;
    if(camera==game->cameras[1])slot=1;
    if(slot<0)return;
    game->frame|=slot;
    ship_game_camera_matrix(game,(TransformObject *)camera->object->rotation);
    if(ship_scene_on)scene_camera(game,camera);
    Section *view=camera->section;unsigned direction=game->directions[slot];
    if(direction>=3)abort();
    const u16 *words=view->visibility_lists[direction];s16 count=view->visibility_counts[direction];
    Circuit *c=&game->circuit->circuit;ShipRenderer *renderer=game->renderer;
    const bool use_selectors = ship_scene_classic || ship_scene_original_distance();
    if (ship_scene_classic) {
        ship_scene_classic_frustum(renderer);
        ship_scene_classic_runs(renderer->ot, SCENE_CLASSIC_EARLY);
    }
    if (ship_scene_on) ship_scene_world_begin(view, direction);
    for(s16 i=0;i<count;++i){
        u16 word=words[i];unsigned start=word&0x3ff,n=((word>>10)&7)+1,selector=word>>13;
        if(start+n>(u32)c->section_count)abort();
        renderer->translation[0]=camera->object->x;renderer->translation[1]=camera->object->y;renderer->translation[2]=camera->object->z;
        for(unsigned j=0;j<n;++j){const Section *section=&c->sections[start+j];
            const POLY_FT4 *packet=renderer->quads;
            const bool visible=ship_renderer_track(renderer,(const ShipTrackPoint *)c->points,(const ShipTrackFace *)c->faces,
                section->face,section->face_count,selector,(const u8 *)game->banks);
            if (ship_scene_check_projection()) {
                const uint64_t timer = ship_scene_time();
                scene_strip(game,c,section,selector,visible,packet);
                ship_scene_timed(timer);
            }
        }
    }
    for(s16 i=0;i<count;++i){
        u16 word=words[i];if(!(word>>13))continue;
        unsigned start=word&0x3ff,n=((word>>10)&7)+1;
        for(unsigned j=0;j<n;++j){const Section *section=&c->sections[start+j];
            for(s32 k=section->object_count-1;k>=0;--k){
                s16 index=section->objects[k];if(index<0 || (size_t)index>=game->circuit->object_count)abort();
                TrackObject *object=game->circuit->objects[index];if(ship_track_object_stamp(object)==game->frame)continue;
                object->view->x=object->x;object->view->y=object->y;object->view->z=object->z;
                ShipModelSettings settings={.depth_bias=20,.track_space=true,.translation={
                    (u32)camera->object->x+(u32)object->x,(u32)camera->object->y+(u32)object->y,
                    (u32)camera->object->z+(u32)object->z}};
                const int32_t origin[3] = {object->x, object->y, object->z};
                const bool record = ship_scene_on && ship_scene_in_range(object->x, object->y, object->z);
                ship_game_model(game, &object->list, NULL, &settings,
                                record ? SCENE_OWNER_TRACK + (unsigned)index : 0, origin, NULL);
                ship_track_object_set_stamp(object, game->frame);
            }
        }
    }
    memcpy(renderer->triangle_workspace->subdivision, triangle_subdivision_levels, 32);
    memcpy(renderer->triangle_workspace->indices, triangle_subdivision_vertex_indices, 36);
    renderer->clip->mode=2;renderer->clip->depth_bias=20;renderer->clip->count=3;
    for(s16 i=0;i<count;++i){
        u16 word=words[i];unsigned start=word&0x3ff,n=((word>>10)&7)+1;
        renderer->translation[0]=camera->object->x;renderer->translation[1]=camera->object->y;renderer->translation[2]=camera->object->z;
        for (unsigned j = start; j < start + n; ++j) {
            ship_circuit_draw_batch(&game->circuit->batches[j], renderer, game->frame, word >> 13);
        }
    }
    if (ship_scene_on) {
        const uint64_t timer = ship_scene_time();
        if (use_selectors) record_sections(game, words, count, NULL);
        else record_radius(game, false);
        ship_scene_world_end();
        ship_scene_timed(timer);
    }
    if (ship_scene_classic) ship_scene_classic_mark(renderer->ot);
    game->frame&=~3u;
}
