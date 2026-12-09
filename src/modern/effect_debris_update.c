/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include <stdio.h>
#include "ship_abort.h"

static void transform_direction(Gte *g, const VariableRecordList *model, const MATRIX *matrix,
                                const DebrisRecord *record, int32_t out[3])
{
    const VariableRecordTableEntry *direction = &model->table[record->fade_span_or_direction];
    const bool odd = record->fade_span_or_direction & 1;
    const int32_t x = (uint16_t)(odd ? direction->component_1_or_tpage : direction->component_0_or_depth);
    const int32_t y = (uint16_t)(odd ? direction->component_2_or_clut : direction->component_1_or_tpage);
    const int32_t z = (uint16_t)(odd ? direction->component_0_or_depth : direction->component_2_or_clut);
    ship_gte_vector(g, 0, x, y, z);
    for (unsigned i = 0; i < 5; ++i)
        gte_write_ctrl(g, 8 + i, ship_matrix_rotation_word(matrix, i));
    gte_execute(g, 0x4a4a6012);
    for (unsigned i = 0; i < 3; ++i)
        out[i] = (int16_t)gte_read_data(g, 9 + i);
}

void ship_effect_debris_update(ShipEffects *ctx, ShipDebrisEffects *state)
{
    Gte *g = ctx->renderer->gte;
    for (int32_t i = 0; i < state->debris.mask; ++i) {
        DebrisRecord *record = &state->debris.records[i];
        if (!record->lifecycle[0])
            continue;
        unsigned kind = record->lifecycle[2];
        if (kind != 0 && kind != 2)
            continue;
        for (unsigned a = 0; a < 3; ++a)
            record->position[a] = (uint32_t)record->position[a] + (uint32_t)record->velocity[a];
        if (--record->lifecycle[1] == 0)
            record->lifecycle[0] = 0;
        else if (kind == 2) {
            int32_t fade = ((uint32_t)record->fade_span_or_direction - record->lifecycle[1]) << 9;
            /* Approved M contract: do not inherit the PS1 stack's CODE byte. */
            uint32_t color = ship_effect_fade(g, 0x00808080u, fade);
            record->tail_rgb[0] = color;
            record->tail_rgb[1] = color >> 8;
            record->tail_rgb[2] = color >> 16;
            record->tail_color_high = color >> 24;
        }
    }
    if (!state->trails_enabled) {
        return;
    }
    bool started = false;
    int32_t offset[3] = {0};
    for (int32_t i = 0; i < state->trails.mask; ++i) {
        DebrisRecord *record = &state->trails.records[i * 2];
        if (!record->lifecycle[0] || record->lifecycle[2] != 3)
            continue;
        unsigned ship_index = record->head_rgb[0];
        if (ship_index >= 15 || !state->models[ship_index]) {
            fprintf(stderr, "8013bdec: unbacked trail model %u\n", ship_index);
            abort();
        }
        ObjectHeader *model = state->models[ship_index];
        MATRIX *light = (MATRIX *)(void *)model->transform;
        const Ship *ship = &state->ships[ship_index];
        if (!started) {
            started = true;
            ship_effect_rotation(light, (ViewObject *)(void *)model->transform, ship->angle[0], ship->angle[1],
                                 ship->angle[2]);
            offset[0] = ship->pos.vx;
            offset[1] = ship->pos.vy;
            offset[2] = ship->pos.vz;
        }
        transform_direction(g, &model->list, light, record, record->position);
        if (--record->lifecycle[1] == 0)
            record->lifecycle[0] = 0;
        transform_direction(g, &model->list, light, record + 1, record[1].velocity);
        for (unsigned sample = 0; sample < 2; ++sample) {
            for (unsigned a = 0; a < 3; ++a) {
                gte_write_data(g, 9 + a, record->position[a]);
                gte_write_ctrl(g, 21 + a, record[1].velocity[a]);
            }
            gte_write_data(g, 8, sample ? 2731 : 1365);
            gte_execute(g, 0x4a980011);
            int32_t *out = sample ? record[1].position : record->velocity;
            for (unsigned a = 0; a < 3; ++a)
                out[a] = gte_read_data(g, 9 + a);
        }
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t random = ship_effect_random(state->random_state);
            record->velocity[a] += (random & 31) - 16;
        }
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t random = ship_effect_random(state->random_state);
            record[1].position[a] += (random & 31) - 16;
        }
        if (--record[1].lifecycle[1] == 0)
            record[1].lifecycle[0] = 0;
        for (unsigned a = 0; a < 3; ++a)
            gte_write_data(g, 9 + a,
                           (uint32_t)record->position[a] - (uint32_t)record[1].velocity[a]);
        gte_execute(g, 0x4aa80428);
        int32_t distance = gte_read_data(g, 25) + gte_read_data(g, 26) + gte_read_data(g, 27);
        if (distance >= 3)
            record->lifecycle[0] = record[1].lifecycle[0] = 0;
        for (unsigned pair = 0; pair < 2; ++pair)
            for (unsigned a = 0; a < 3; ++a) {
                record[pair].position[a] = (uint32_t)record[pair].position[a] + (uint32_t)offset[a];
                record[pair].velocity[a] = (uint32_t)record[pair].velocity[a] + (uint32_t)offset[a];
            }
    }
}
