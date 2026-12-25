/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_renderer_internal.h"
#include "model_instances.h"
#include "wipe/model_record.h"
#include "ship_abort.h"
#include <stdlib.h>
#include <string.h>
#if defined(SHIP_DS_PACKED) && defined(DRV_SCENE_RECORD)
#include "asset.h"
#include "../psx/include/scenery.h"
#endif

/* Model parents include the live camera. Resolve a dirty chain in output
 * storage; neither its matrices nor its dirty flags belong to the queue. */
static const MATRIX *resolve_parent(Gte *gte, const TransformObject *node, MATRIX *out)
{
    if (!node->parent) return (const MATRIX *)node;
    if (!node->transform_dirty) return (const MATRIX *)node->cached_transform;
    MATRIX scratch;
    const MATRIX *parent = resolve_parent(gte, node->parent, &scratch);
    ship_gte_compose_transform(gte, parent, (const MATRIX *)node, out);
    return out;
}

static void render_models(ShipGameRenderer *game, ShipModelQueue *queue)
{
    if(queue->count>64)abort();
    if (ship_scene_classic) ship_scene_classic_runs(game->renderer->ot, SCENE_CLASSIC_MIDDLE);
    for(s32 i=0;i<queue->count;++i){
        const TransformObject *transform = queue->nodes[i]->transform;
        const TransformObject *parent = transform->parent;
        Gte *gte = game->renderer->gte;
        const unsigned slot = queue->parents[0] && queue->parents[0] != parent;
        MATRIX *pose = &queue->parent_pose[slot];
        const MATRIX *view = pose;
        if (queue->parents[slot] != parent) {
            view = resolve_parent(gte, parent, pose);
            if (view == pose) queue->parents[slot] = parent;
        }
        const MATRIX *local = queue->poses[i] ? queue->poses[i] : (const MATRIX *)transform;
        MATRIX *projected = &queue->projected[i];
        ship_gte_compose_transform(gte, view, local, projected);
        ship_scene_scale_matrix(projected, game->aspect, game->distance);
    }
    gte_write_ctrl(game->renderer->gte,26,game->screen);
    for(s32 i=0;i<queue->count;++i){
        u8 mode=queue->modes[i];
        /* This node's loop head precedes the switch, including skipped modes. */
        if(mode>2)continue;
        const ShipModelLater *later = &queue->scene_later[i];
        ShipModelSettings settings={.depth_bias=mode==1?5:mode==2?20:0,
            .color=mode==1?queue->colors[i]:0,.override_color=mode==1,
            .later=ship_scene_on&&(later->records||later->fade)?later:NULL};
        const ObjectHeader *node=queue->nodes[i];
        const uint32_t owner = ship_scene_on ? queue->scene_owners[i] : 0;
        const bool mover = (owner >> 16) == (SCENE_OWNER_SHIP >> 16) ||
            (owner >> 16) == (SCENE_OWNER_SHIP_EFFECT >> 16) || (owner >> 16) == (SCENE_OWNER_TRAIL >> 16) ||
            (owner >> 16) == (SCENE_OWNER_WEAPON >> 16);
        const MATRIX *local = queue->poses[i] ? queue->poses[i] : (const MATRIX *)node->transform;
        ship_game_model(game, &node->list, &queue->projected[i], &settings, owner, NULL,
                        ship_scene_classic && mover ? local : NULL);
    }
    if (ship_scene_classic) ship_scene_classic_mark(game->renderer->ot);
    queue->count=0;
}

void ship_game_render_models(ShipGameRenderer *game, ShipModelQueue *queue)
{
    render_models(game, queue);
    queue->parents[0] = queue->parents[1] = NULL;
}

void ship_model_queue_push(ShipGameRenderer *game, ShipModelQueue *queue, const ObjectHeader *node,
                           u8 mode, u32 color, uint32_t scene_owner)
{
    if(queue->count<0||queue->count>64)abort();
    if(queue->count==64){
        /* The flush's own body; each caller charges its inline call path. */
        render_models(game,queue);
    }
    queue->nodes[queue->count]=node;queue->modes[queue->count]=mode;
    queue->poses[queue->count] = NULL;
    if (ship_scene_on) {
        queue->scene_owners[queue->count] = scene_owner;
        queue->scene_later[queue->count] = (ShipModelLater){0};
    }
    if(mode==1)queue->colors[queue->count]=color;
    ++queue->count;
}

void ship_model_queue_pose(ShipGameRenderer *game, ShipModelQueue *queue, const ShipModelPose *pose,
                           u8 mode, uint32_t scene_owner)
{
    /* A second notify can reposition a shared node before even the capacity
     * flush. Update preceding samples of that transform, not independent
     * pose overrides (ship parts). Material records still resolve at flush. */
    if (queue->count < 0 || queue->count > 64) abort();
    for (int i = 0; i < queue->count; ++i) {
        if (queue->poses[i] == &queue->sampled[i] &&
            queue->nodes[i]->transform == pose->node->transform)
            queue->sampled[i] = pose->local;
    }
    ship_model_queue_push(game, queue, pose->node, mode, 0, scene_owner);
    const int slot = queue->count - 1;
    queue->sampled[slot] = pose->local;
    queue->poses[slot] = &queue->sampled[slot];
}

void ship_model_queue_later(ShipModelQueue *queue, const ShipModelLater *later)
{
    if (queue->count > 0) queue->scene_later[queue->count - 1] = *later;
}

#if defined(SHIP_DS_PACKED) && defined(DRV_SCENE_RECORD)
/* The measurement uses expanded faces. Classic would need retail records,
 * which the packed course bank does not contain. */
_Static_assert(DRV_SCENE_RECORD <= SCENE_DRAW_ORIGINAL, "packed DS scenery requires expanded scene recording");

static void record_packed_scenery(const VariableRecordList *list)
{
    const uint8_t *record = (const uint8_t *)list->records;
    /* Optional colour IDs follow the XYZ pairs, including the padding vertex. */
    const uint8_t *vertex_colors = (const uint8_t *)list->table + ((list->vertex_count + 2u) & ~1u) * 6;
    for (int n = 0; n < list->count; ++n) {
        const unsigned kind = record[0], flags = record[1];
        SceneModelFace face = { .corners = (kind - 1) & 2 ? 4 : 3,
            .flags = (flags & 1 ? SCENE_DRAW_CULL : 0) | (flags & 4 ? SCENE_DRAW_SEMI : 0) };
        if (!(kind & 1)) {
            const PsxMaterial *material = &psx_materials[ship_asset_u16(record + 2)];
            face.flags |= SCENE_DRAW_TEXTURED;
            face.clut = material->clut;
            face.tpage = material->page;
            memcpy(face.uv, material->uv, face.corners * sizeof *face.uv);
        }
        for (unsigned i = 0; i < face.corners; ++i) {
            face.indices[i] = record[4 + i];
            if (kind < 5) {
                memcpy(face.color[i], record + 8, 3);
            } else {
                const uint8_t *id = flags & PSX_VERTEX_COLORS
                    ? vertex_colors + 2 * face.indices[i] : record + 8 + 2 * i;
                memcpy(face.color[i], &psx_colors[ship_asset_u16(id)], 3);
            }
        }
        ship_scene_model_face(&face, NULL);
        record += psx_face_bytes(kind, flags);
    }
}
#endif

void ship_game_model_detail(const VariableRecordList *list, const SceneInstance *instance, const uint32_t *tint,
                            const ShipModelLater *later)
{
    /* Classic needs the native packed records, not expanded scene faces. */
    if (!ship_scene_on || ship_scene_classic) return;
    if (!ship_scene_model_begin(instance, (const int16_t *)list->table, (unsigned)list->vertex_count + 1)) return;
#if defined(SHIP_DS_PACKED) && defined(DRV_SCENE_RECORD)
    if (instance->mode == SCENE_MODEL_WORLD) {
        record_packed_scenery(list);
        ship_scene_model_end();
        return;
    }
#endif
    const ShipModelSettings settings = { .override_color = tint != NULL, .color = tint ? *tint : 0,
                                        .later = later, .observe = ship_scene_model_face };
    ship_renderer_model_faces((const uint8_t *)list->records, (uint16_t)list->count, &settings);
    ship_scene_model_end();
}

void ship_game_classic_detail(const VariableRecordList *list, const SceneInstance *instance, const uint32_t *tint,
                              unsigned bias)
{
    const ShipModel model = {.vertices = (s16 (*)[6])list->table, .primitives = (const u8 *)list->records,
        .vertex_count = (unsigned)list->vertex_count + 1, .primitive_count = (u16)list->count};
    const ShipModelSettings settings = {.depth_bias = bias, .override_color = tint != NULL, .color = tint ? *tint : 0};
    ship_scene_classic_model(instance, &model, &settings, NULL);
}

VariableRecordList ship_model_records_scratch(const VariableRecordList *list, ShipModelScratch *scratch)
{
    const uint8_t *records = (const uint8_t *)list->records;
    size_t bytes = 0;
    for (s32 i = 0; i < list->count; i++) {
        const uint8_t kind = records[bytes];
        if (!kind || kind > 8) { bytes++; break; }
        bytes += ship_model_stride[kind];
    }
    if (bytes > scratch->cap) {
        uint8_t *grown = realloc(scratch->bytes, bytes);
        if (!grown) abort();
        scratch->bytes = grown;
        scratch->cap = bytes;
    }
    memcpy(scratch->bytes, records, bytes);
    VariableRecordList copy = *list;
    copy.records = (VariableRecord *)(void *)scratch->bytes;
    return copy;
}

const uint8_t *ship_model_shade_pulse_later(const VariableRecordList *list)
{
    static struct { const void *records; int16_t phase; ShipModelScratch scratch; } cache[8];
    static unsigned oldest;
    int16_t phase;
    if (!ship_model_shade_pulse_next(list, &phase)) return NULL;
    unsigned at = 0;
    while (at < 8 && cache[at].records != (const void *)list->records) ++at;
    if (at == 8) {
        at = oldest++ % 8;
        cache[at].records = NULL;
    }
    if (!cache[at].records || cache[at].phase != phase) {
        VariableRecordList next = ship_model_records_scratch(list, &cache[at].scratch);
        ship_model_shade_pulse(&next, phase, 0);
        cache[at].records = list->records;
        cache[at].phase = phase;
    }
    return cache[at].scratch.bytes;
}
