/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_renderer_internal.h"
#include "model_instances.h"
#include "wipe/model_record.h"
#include "ship_abort.h"
#include <stdlib.h>
#include <string.h>
void ship_game_render_models(ShipGameRenderer *game, ShipModelQueue *queue)
{
    if(queue->count>64)abort();
    if (ship_scene_classic) ship_scene_classic_runs(game->renderer->ot, SCENE_CLASSIC_MIDDLE);
    for(s32 i=0;i<queue->count;++i){
        TransformObject *transform=queue->nodes[i]->transform;transform->transform_dirty=1;
        /* The parent's loop head is charged here, before the routed scale. */
        ship_scene_scale_transform(game->renderer->gte,transform,game->aspect,game->distance);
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
        ObjectHeader *node=queue->nodes[i];
        const uint32_t owner = ship_scene_on ? queue->scene_owners[i] : 0;
        const bool mover = (owner >> 16) == (SCENE_OWNER_SHIP >> 16) ||
            (owner >> 16) == (SCENE_OWNER_SHIP_EFFECT >> 16) || (owner >> 16) == (SCENE_OWNER_TRAIL >> 16) ||
            (owner >> 16) == (SCENE_OWNER_WEAPON >> 16);
        ship_game_model(game, &node->list, (const MATRIX *)node->transform->cached_transform, &settings, owner, NULL,
                        ship_scene_classic && mover ? (const MATRIX *)node->transform : NULL);
    }
    if (ship_scene_classic) ship_scene_classic_mark(game->renderer->ot);
    queue->count=0;
}
void ship_model_queue_push(ShipGameRenderer *game, ShipModelQueue *queue, ObjectHeader *node,
                           u8 mode, u32 color, uint32_t scene_owner)
{
    if(queue->count<0||queue->count>64)abort();
    if(queue->count==64){
        /* The flush's own body; each caller charges its inline call path. */
        ship_game_render_models(game,queue);
    }
    queue->nodes[queue->count]=node;queue->modes[queue->count]=mode;
    if (ship_scene_on) {
        queue->scene_owners[queue->count] = scene_owner;
        queue->scene_later[queue->count] = (ShipModelLater){0};
    }
    if(mode==1)queue->colors[queue->count]=color;
    ++queue->count;
}

void ship_model_queue_later(ShipModelQueue *queue, const ShipModelLater *later)
{
    if (queue->count > 0) queue->scene_later[queue->count - 1] = *later;
}

void ship_game_model_detail(const VariableRecordList *list, const SceneInstance *instance, const uint32_t *tint,
                            const ShipModelLater *later)
{
    /* Classic needs the native packed records, not expanded scene faces. */
    if (!ship_scene_on || ship_scene_classic) return;
    if (!ship_scene_model_begin(instance, (const int16_t *)list->table, (unsigned)list->vertex_count + 1)) return;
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
