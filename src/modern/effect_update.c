/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
#include "weather_simulation.h"
#include "backdrop_simulation.h"

void ship_effect_update(ShipEffects *effects, ShipEffectUpdate *state)
{
    ship_effect_event_widen(state->events, state->step.count > 1);
    if (state->step.count > 1) {
        ship_effect_update_step(effects, state);
        return;
    }
    uint32_t *random_state = state->debris->random_state;
    if (!state->suppressed) {
        Gte *gte = effects->renderer->gte;
        gte_write_ctrl(gte, 21, 0);
        gte_write_ctrl(gte, 22, 0);
        gte_write_ctrl(gte, 23, 0);
        if (state->mode == 4)
            ship_weather_update(state->weather, random_state, effects->camera->object);
        else if (state->mode == 6)
            ship_backdrop_update(state->backdrop, random_state, effects->camera->object,
                                 state->backdrop_lifetimes);
        if (state->debris_enabled) {
            const ViewObject *view = effects->camera->object;
            ship_effect_debris_camera(&state->debris->debris, state->previous,
                                      view, state->camera_changed);
            ship_effect_section_debris(&state->debris->debris, random_state,
                                       effects->camera->section, state->primary->flags,
                                       view->y, &state->progress);
            if (state->mode == 7) {
                bool forced = (uint32_t)(uint16_t)state->viewed->section->route - 216u < 2 &&
                              state->race_state == 2;
                if (!state->lightning_remaining &&
                    (forced || (ship_effect_random(random_state) & 4095) == 4)) {
                    state->lightning = 1;
                    state->lightning_remaining = 30;
                } else if (state->lightning_remaining > 0) {
                    state->lightning = (ship_effect_random(random_state) & 7) < 2;
                } else {
                    state->lightning = 0;
                }
                if (state->lightning_remaining > 0)
                    --state->lightning_remaining;
            }
        }
    }
    ship_effect_debris_update(effects, state->debris);
    ship_effect_event_update(state->events, random_state);
    ship_effect_particle_update(state->particles);
}
