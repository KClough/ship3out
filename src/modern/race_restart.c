/* Native 8012bb58, recovered from ag3-decomp
 * 8cbb764f69a57a520f19d758fb93ccba88a0ca74; src/modern/UPSTREAM_NOTICE. */
#include "race_restart.h"
#include "racer_effects.h"

void ship_race_restart(ShipRaceRestart *restart)
{
    CountdownState *countdown = restart->countdown;
    countdown->countdown_phase = 0;
    countdown->halt = 0;
    countdown->started = 0;
    countdown->no_pad = 0;
    countdown->run_on = 0;
    countdown->halt_changed = 0;
    countdown->countdown = 0;
    countdown->exit_timer = 0;
    int32_t time = ship_controller_clock(restart->timing->poll, restart->timing->frame);
    restart->timing->ticks = -1;
    *restart->random_b = 0;
    *restart->unknown_d75c0 = 0;
    restart->timing->auxiliary_clock = 0;
    restart->timing->clock = time / 10;
    restart->timing->previous_clock = time / 10;
    ShipRacerRuntime *runtime = restart->runtime;
    for (unsigned i = 0; i < 3; ++i)
        for (unsigned first = 0; first < 15; ++first)
            runtime->racers[first].checkpoint_bonus_last_laps[i] = 1;
    *restart->setting = 0;
    ship_challenge_reset(restart->challenge, restart->scores, restart->tallies);
    ship_sound_engine_stop(restart->sound, restart->spatial, restart->engine, restart->stop_mask);
    ship_sound_output_mode(restart->sound, restart->output_mode, restart->external);
    ship_sound_engine_start(restart->sound, restart->spatial, restart->geometry, restart->engine);
    ship_track_weapons_reset(restart->circuit, restart->weapons, restart->entries,
                            restart->four_reserved, restart->targeted);
    ship_race_construct(restart->field);
    ship_racers_reset(runtime);
    for (unsigned i = 0; i < runtime->count; ++i) {
        Racer *racer = &runtime->racers[i];
        racer->missing_pad_timer = 2;
        if (ship_racer_type_zero_mode_one(runtime->racers, i)) {
            racer->wingtip_trail_0->value = 0;
            racer->wingtip_trail_1->value = 0;
            for (unsigned j = 0; j < 7; ++j) {
                racer->wingtip_trail_0->entries[j].flag = 0;
                racer->wingtip_trail_1->entries[j].flag = 0;
            }
        }
    }
    for (unsigned k = 0; k < 15; ++k) {
        runtime->racers[runtime->primary].engine_trail_bank[k].value = 0;
        for (unsigned j = 0; j < 7; ++j)
            runtime->racers[runtime->primary].engine_trail_bank[k].entries[j].flag = 0;
    }
    *restart->active_camera = restart->main_camera;
    restart->main_camera->section = restart->field->ships[runtime->primary].section;
    for (unsigned i = 0; i < 30; ++i) {
        restart->weapons[i].active = 0;
        restart->weapons[i].kind = 0;
    }
    for (unsigned i = 0; i < 92; ++i) restart->entries[i].reserved = 0;
    /* Retail 80112abc is empty. */
    for (unsigned i = 0; i < 15; ++i) {
        Racer *racer = &runtime->racers[i];
        racer->f34c = 0;
        racer->lap_mark_flash_timer = 0;
        racer->final_lap_flash_timer = 0;
        racer->lap_banner_timer = 0;
        restart->ready[i] = -1;
        restart->energy_fraction[i] = 0;
        restart->previous_energy[i] = 0;
        restart->energy[i] = 0;
    }
    *restart->unknown_8f0ac = 0;
    *restart->replay_override = 0;
    *restart->exit_pending = 0;
    *restart->type8 = 0;
    *restart->attract_idle_ticks = 0;
    *restart->menu_page = 0;
    runtime->racers[runtime->primary].f39c = runtime->callbacks.camera;
    *restart->setting = 0;
    *restart->dim_value = 0;
    *restart->fade_step = -16;
    *restart->fade_value = 255;
    ship_bird_restart(restart->birds, restart->link_mode);
    ship_effect_particle_reset(restart->particles);
    *restart->menu_state = 0;
}
