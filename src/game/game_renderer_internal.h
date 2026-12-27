#ifndef SHIP_GAME_RENDERER_INTERNAL_H
#define SHIP_GAME_RENDERER_INTERNAL_H
#include <libgte.h>
#include "game_renderer.h"
#include "scene_record.h"
#include "ship_abort.h"
/* Run the native queue entry but omit its presentation copy. Owner zero
 * cannot express this: Classic also records anonymous transient models. */
#define SHIP_MODEL_QUEUE_ONLY UINT32_MAX
void ship_game_model_detail(const VariableRecordList *list, const SceneInstance *instance, const uint32_t *tint,
                            const ShipModelLater *later);
/* Both object families begin with the loader's native VariableRecordList.
 * Model matrices are unpacked native scalars, never little-endian wire words. */
static inline void ship_game_model(ShipGameRenderer *game, const VariableRecordList *list,
                                   const MATRIX *matrix, ShipModelSettings *settings,
                                   uint32_t scene_owner, const int32_t *origin, const MATRIX *world)
{
    ShipModelMatrix packed;
    if (matrix) {
        for (unsigned i=0;i<5;++i) packed.rotation[i]=ship_matrix_rotation_word(matrix,i);
        for (unsigned i=0;i<3;++i) packed.translation[i]=matrix->t[i];
    }
    const ShipModel model={.vertices=(const s16 (*)[6])list->table,.primitives=(const u8 *)list->records,
        .matrix=matrix?&packed:NULL,.vertex_count=(unsigned)list->vertex_count+1,
        .primitive_count=(u16)list->count};
    if (ship_scene_on && scene_owner != SHIP_MODEL_QUEUE_ONLY && (scene_owner || ship_scene_classic)) {
        SceneInstance instance = { .owner = scene_owner,
            .mode = matrix ? SCENE_MODEL_RESOLVED : SCENE_MODEL_WORLD };
        if (matrix) {
            for (unsigned i = 0; i < 9; i++) instance.rotation[i] = matrix->m[i / 3][i % 3];
            for (unsigned i = 0; i < 3; i++) instance.translation[i] = matrix->t[i];
        } else {
            for (unsigned i = 0; i < 3; i++) instance.translation[i] = origin[i];
        }
#if defined(SHIP_DS_PACKED) && defined(DRV_SCENE_RECORD)
        /* The DS geometry engine never visits retail faces, even when
         * projection diagnostics request capture during live submission. */
        if (settings->track_space)
            ship_game_model_detail(list, &instance, NULL, NULL);
        else
#endif
        if (ship_scene_classic)
            ship_scene_classic_model(&instance, &model, settings, world);
        else if (ship_scene_model_begin(&instance, (const int16_t *)list->table, model.vertex_count)) {
            settings->observe = ship_scene_model_face;
            settings->verify_projection = ship_scene_check_projection();
            ship_renderer_model_faces(model.primitives, model.primitive_count, settings);
        }
    }
    /* 80171be8: models of up to 128 vertices project into the shared words. */
    ShipModelVertex *workspace = model.vertex_count <= 128 ? (ShipModelVertex *)game->renderer->shared : game->models;
#ifdef SHIP_PSX
    if (settings->track_space) {
        psx_render_scenery(game->renderer, &model, settings, workspace);
        return;
    }
#endif
    ship_renderer_model(game->renderer,&model,workspace,settings);
    if (ship_scene_on && settings->observe) ship_scene_model_end();
}

void ship_game_classic_detail(const VariableRecordList *list, const SceneInstance *instance, const uint32_t *tint,
                              unsigned bias);
/* A copy of `list` with private records, for an in-place colour writer to
 * advance one PAL update (scene ramps). Valid until `scratch` is reused. */
typedef struct { uint8_t *bytes; size_t cap; } ShipModelScratch;
VariableRecordList ship_model_records_scratch(const VariableRecordList *list, ShipModelScratch *scratch);
/* The records `list` takes at its next shade pulse (ship_model_shade_pulse_next),
 * computed once per noted phase; NULL without a note. */
const uint8_t *ship_model_shade_pulse_later(const VariableRecordList *list);
#endif
