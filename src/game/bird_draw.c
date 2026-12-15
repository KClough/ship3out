/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
#include "game_scalars.h"
#include "game_renderer_internal.h"
#include <string.h>
#include "ship_abort.h"

void ship_bird_draw(ShipGameRenderer *game, ShipModelQueue *queue, const BirdEntry *bird,
                    const ShipBirdFrames *frames, unsigned slot, bool record_scene)
{
    const ShipBirdRecord *record = (const ShipBirdRecord *)bird->state;
    ObjectHeader *model = record->model;
    if (record->seed < 0 || record->seed > 31)
        abort(); /* the original reads past the 32 frames */
    VariableRecordTableEntry *table = model->list.table;
    VariableRecordTableEntry posed[10];
    if (!queue) {
        /* Preserve the live asset. Only the four body vertices are fixed;
         * Classic packs the unused ninth vertex with a partner. */
        if (model->list.vertex_count != 8) abort();
        memcpy(posed, table, 4 * sizeof *posed);
        posed[8] = posed[9] = (VariableRecordTableEntry){0};
        table = posed;
    }
    const ShipBirdFrame *left = &frames->left[record->seed];
    const ShipBirdFrame *right = &frames->right[record->seed];
    table[4] = (VariableRecordTableEntry){left->first[0], left->first[1], left->first[2]};
    table[5] = (VariableRecordTableEntry){left->second[2], left->second[0], left->second[1]};
    table[6] = (VariableRecordTableEntry){right->first[0], right->first[1], right->first[2]};
    table[7] = (VariableRecordTableEntry){right->second[2], right->second[0], right->second[1]};
    TransformObject scratch;
    TransformObject *transform = queue ? model->transform : &scratch;
    ship_matrix_set_translation((MATRIX *)transform, bird->x, bird->y, bird->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, bird->angle_x,
                         bird->angle_y, bird->angle_z);
    if (queue) {
        ship_model_queue_push(game, queue, model, 0, 0, record_scene ? SCENE_OWNER_BIRD + slot : 0);
    } else {
        VariableRecordList list = model->list;
        list.table = table;
        const MATRIX *pose = (const MATRIX *)transform;
        SceneInstance instance = { .owner = SCENE_OWNER_BIRD + slot, .mode = SCENE_MODEL_ORIENTED,
            .translation = { bird->x, bird->y, bird->z } };
        for (unsigned k = 0; k < 9; k++) instance.rotation[k] = pose->m[k / 3][k % 3];
        if (ship_scene_classic_full)
            ship_game_classic_detail(&list, &instance, NULL, 0);
        else
            ship_game_model_detail(&list, &instance, NULL, NULL);
    }
}
