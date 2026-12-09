/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
#include "gte_native.h"
#include "heap.h"
#include "ship_abort.h"
#include <string.h>
static void *bird_model_alloc(heap_blk *heap, u32 size)
{
    void *block = ship_heap_alloc_rear(heap, size);
    if (!block)
        abort();
    return block;
}
/* llv0 of the corner with the transform's rotation as the light matrix. */
static void bird_model_corner(Gte *gte, const TransformObject *transform, const SVECTOR *corner, int16_t out[4])
{
    ship_gte_matrix(gte, 8, (const MATRIX *)transform);
    ship_gte_vector(gte, 0, corner->vx, corner->vy, corner->vz);
    gte_execute(gte, SHIP_GTE_LLV0);
    for (unsigned axis = 0; axis < 3; ++axis)
        out[axis] = (int16_t)gte_read_data(gte, 9 + axis);
}
ObjectHeader *ship_bird_model_build(Gte *gte, heap_blk *heap, TransformObject *root, const char *name,
                                     const uint8_t colors[2][3], int16_t half, int16_t span,
                                     ShipBirdFrames *frames)
{
    ObjectHeader *model = bird_model_alloc(heap, sizeof *model);
    strcpy(model->list.name, name);
    model->list.vertex_count = 8;
    model->list.count = 3;
    model->list.xz_radius = 0xccc;
    VariableRecordTableEntry *table = bird_model_alloc(heap, 9 * sizeof *table);
    model->list.table = table;
    uint8_t *records = bird_model_alloc(heap, 3 * 12);
    model->list.records = (VariableRecord *)records;
    static const uint8_t wing[3][2] = {{2, 3}, {4, 5}, {6, 7}};
    for (unsigned q = 0; q < 3; ++q) {
        uint8_t *quad = records + 12 * q;
        quad[0] = 3;
        quad[1] = 0;
        quad[4] = 0;
        quad[5] = 1;
        quad[6] = wing[q][0];
        quad[7] = wing[q][1];
        memcpy(quad + 8, colors[q ? 1 : 0], 3);
    }
    TransformObject *transform = bird_model_alloc(heap, sizeof *transform);
    model->transform = transform;
    transform->parent = root;
    transform->unknown_48 = 0;
    transform->unknown_4c = 0;
    model->next = NULL;
    const SVECTOR corner[4] = {{(int16_t)-span, 0, half, 0}, {(int16_t)-span, 0, (int16_t)-half, 0},
                               {span, 0, half, 0}, {span, 0, (int16_t)-half, 0}};
    table[0] = (VariableRecordTableEntry){0, 0, half};
    table[1] = (VariableRecordTableEntry){(int16_t)-half, 0, 0};
    table[2] = (VariableRecordTableEntry){0, half, half};
    table[3] = (VariableRecordTableEntry){(int16_t)-half, 0, half};
    table[4] = (VariableRecordTableEntry){corner[1].vx, corner[1].vy, corner[1].vz};
    table[5] = (VariableRecordTableEntry){corner[0].vz, corner[0].vx, corner[0].vy};
    table[6] = (VariableRecordTableEntry){corner[3].vx, corner[3].vy, corner[3].vz};
    table[7] = (VariableRecordTableEntry){corner[2].vz, corner[2].vx, corner[2].vy};
    if (frames) {
        int32_t angle = 0x300;
        for (unsigned i = 0; i < 32; ++i) {
            ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, 0, 0, (int16_t)-angle);
            bird_model_corner(gte, transform, &corner[0], frames->left[i].first);
            bird_model_corner(gte, transform, &corner[1], frames->left[i].second);
            ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, 0, 0, (int16_t)angle);
            bird_model_corner(gte, transform, &corner[2], frames->right[i].first);
            bird_model_corner(gte, transform, &corner[3], frames->right[i].second);
            angle -= 0x30;
        }
    }
    return model;
}
ObjectHeader *ship_bird_gull_model(ShipBirds *birds, heap_blk *heap, TransformObject *root, int32_t index,
                                    ShipBirdFrames *frames)
{
    uint8_t colors[2][3];
    for (unsigned c = 0; c < 3; ++c)
        colors[0][c] = (uint8_t)(ship_effect_random(birds->random) & 0x3f);
    for (unsigned c = 0; c < 3; ++c)
        colors[1][c] = (uint8_t)((ship_effect_random(birds->random) & 0xf) - 0x40);
    return ship_bird_model_build(birds->gte, heap, root, "SGull", colors, 0x14, 0x78, index == 0 ? frames : NULL);
}
