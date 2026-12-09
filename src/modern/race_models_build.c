/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_models.h"
#include "ship_abort.h"

void ship_race_models_build(ShipRaceModels *state, TransformObject *parent)
{
    SVECTOR origins[4], bounds[4][2];
    ObjectHeader *models[12];
    state->saved_texture_count = (uint16_t)state->textures->count;
    for (unsigned i = 0; i < 15; ++i) state->phases[i] = 0;
    state->textures->palette_bank = 0;
    state->textures->alternate_count = 0;
    for (unsigned i = 0; i < 4; ++i) {
        ObjectHeader *object = state->class_chains[i];
        ship_model_origin(&object->list, 2, &origins[i]);
        ship_model_pair_bounds(object, bounds[i]);
        models[i * 3] = object;
        models[i * 3 + 1] = object->next;
        models[i * 3 + 2] = object->next->next;
    }
    if (state->count > 16) abort();
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < state->count; ++j) {
            unsigned n = state->ship_by_slot[j];
            if (n >= 15) abort();
            Ship *ship = &state->ships[n];
            if (ship->cls == state->classes[i]) {
                if (n >= 14) abort();
                state->models[n * 3] = ship_model_instance_clone(models[i * 3]);
                state->models[n * 3 + 1] = ship_model_instance_clone(models[i * 3 + 1]);
                state->models[n * 3 + 2] = ship_model_instance_clone(models[i * 3 + 2]);
                ship_model_chain_attach((int16_t)(n * 3), parent, state->slots,
                                        state->models, state->gte);
                ship->origin.vx = origins[i].vx;
                ship->origin.vy = origins[i].vy;
                ship->origin.vz = origins[i].vz;
                ship->bounds[0].vx = bounds[i][0].vx;
                ship->bounds[0].vy = bounds[i][0].vy;
                ship->bounds[0].vz = bounds[i][0].vz;
                ship->bounds[1].vx = bounds[i][1].vx;
                ship->bounds[1].vy = bounds[i][1].vy;
                ship->bounds[1].vz = bounds[i][1].vz;
            }
            ship->hud_warning_draw_count = 0;
        }
    }
    if (state->preview[0] < 0 || state->preview[0] >= 14) abort();
    ship_model_chain_attach((int16_t)(state->preview[0] * 3), parent, state->slots,
                            state->models, state->gte);
    ship_model_origin(&state->models[state->preview[0] * 3]->list, 2, &state->preview_nozzle);
    if (state->split) {
        if (state->preview[1] < 0 || state->preview[1] >= 14) abort();
        ship_model_chain_attach((int16_t)(state->preview[1] * 3), parent, state->slots,
                                state->models, state->gte);
    }
    for (unsigned j = 0; j < state->count; ++j) {
        unsigned n = state->ship_by_slot[j];
        state->markers[n] = ship_model_instance_clone(state->marker_source);
        state->markers[n]->transform->parent = parent;
        state->ships[n].grid_slot = (int16_t)n;
    }
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < state->count; ++j) {
            unsigned n = state->ship_by_slot[j];
            Ship *ship = &state->ships[n];
            if (ship->cls == state->classes[i]) {
                if (ship->cls >= 8) abort();
                state->pulses[n] = ship_model_instance_clone(state->class_pulses[ship->cls]);
            }
            ship->hud_warning_draw_count = 0;
        }
    }
    state->cockpit = ship_race_cockpit_attach(state->cockpit_source, parent, state->split);
}
