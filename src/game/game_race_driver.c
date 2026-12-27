/* The race driver owns device timing. Standalone replay and the interactive
 * hosts enter the same ordered stages; only the sources and sinks differ.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_main.h"
#include "gte_state.h"
#include "race_snapshot.h"
#include "game_state.h"
#include "camera_player.h"
#include "loading_screen.h"
#include "heap.h"
#include "pad_native.h"
#include "racer_effects.h"
#include "resource_runtime.h"
#include "scene_record.h"
#include "ship_abort.h"
#include "cpu_profile.h"
#include "pal.h"
#include <stdio.h>
#include <string.h>
#ifdef SHIP_PSX
#include "psx.h"
#endif

#ifndef SHIP_NO_DISPLAY
void ship_game_race_restart(ShipGame *game, int32_t mode, int32_t poll_clock)
{
    ship_game_race_reset(game, mode, poll_clock);
#ifdef SHIP_PSX
    memset(game->race.visual->watch, 0, SCENE_RACE_PLAYERS * sizeof(ShipWatchCamera));
#endif
    game->race.event_page = game->host->presentation.page;
    ship_heap_report(ship_main_heap, "About to Start Race");
    ship_heap_report(ship_temp_heap, "About to Start Race");
}

/* 8012bffc: finish queued drawing before releasing the live race owners. */
void ship_game_race_exit(ShipGame *game, bool reset_session)
{
    /* The music fade can run the loading callback before race_main returns.
     * Its display barriers belong to VBlank, not the live race deadline. */
    game->fixed_race = false;
    game->race_clock = (ShipRaceClock){0};
    ship_frame_reset(&game->host->frame);
    ship_frame_mask(&game->host->frame, 0);
    ship_frame_resize(&game->host->frame, ship_temp_heap, 2);
    ship_resources_begin(ship_game_resources(game), &game->host->display, ship_loading_screen);
    ship_game_race_leave(game, reset_session);
    ship_game_music_fade(game);
}

int32_t ship_game_race_clock(ShipGame *game)
{
#ifdef SHIP_PSX
    /* Race pages may flip on DMA completion (0) or each VBlank (1).
     * The ordinary two-field queue still owns setup and menus. */
    if (game->host->frame.period < 2) return (int32_t)psx_tick_ms;
#endif
    if (game->race_clock.active) return (int32_t)game->race_clock.milliseconds;
    return ship_controller_clock(&game->poll, &game->host->frame);
}

static void publish_pickups(ShipSceneSignals *scene)
{
    if (!SHIP_SCENE_AVAILABLE || !scene) return;
    for (unsigned i = 0; i < scene->pulse_count; ++i) {
        const ShipPickupPulse *pulse = &scene->pad_pulses[i];
        ship_scene_track_pulse(pulse->face, pulse->value);
    }
    scene->pulse_count = 0;
}

static void sample_pads(ShipGame *game, ShipRaceInput *input,
                        uint8_t samples[2][8], bool substep);

#ifdef SHIP_LAB
static void audit_input(ShipInputAudit *audit, const ShipRaceInput *input, unsigned latch)
{
    audit->latch = latch;
    audit->polls = input->polls;
    audit->brakes = input->brakes[0] | ((uint32_t)input->brakes[1] << 16);
    for (unsigned i = 0; i < 2; ++i) {
        const uint8_t *pad = input->pad[i];
        if (pad && !pad[0]) memcpy(&audit->pad[i], pad, pad[1] == 0x41 ? 4 : 8);
    }
}
#endif

bool ship_game_race_substep(ShipGame *game, unsigned phase)
{
    /* Original holds the controls latched at the start of this update.
     * Reduced can see a new report at each integration deadline. */
    uint8_t samples[2][8];
    ShipRaceInput input = {0};
    if (game->immediate_race_input) {
        sample_pads(game, &input, samples, true);
#ifdef SHIP_LAB
        if (game->host->input_audit) audit_input(game->host->input_audit, &input, 2);
#endif
    }
    const bool advanced = ship_game_race_integrate(game, phase, game->immediate_race_input ? &input : NULL);
    publish_pickups(game->race.signals->scene);
    return advanced;
}

bool ship_game_race_frame_input(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ship_game_race_begin_tick(game);
#ifndef SHIP_MUSIC_PANEL /* (the bottom screen shows the song) */
    if ((game->port_settings.values.flags & LINK_SETTINGS_ENABLED) && !race->visual->music_banner &&
        race_racers[race_primary_racer_index].f39c ==
        (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown) {
        race->visual->music_banner = 1;
        race->visual->music_banner_ns = race->visual->music_banner_at = 0;
    }
#endif
    ship_game_music_update(game);
    ship_controller_clear_deferred(&game->race.visual->hud_packets.point_count);
    if (!race_split_screen)
        ship_effect_banks(&race->visual->effect_banks, 0, game->entry.track_id, (int16_t)game->host->frame.index,
                          &race->weather.state, &race->backdrop.state);
#ifdef SHIP_PSX
    psx_publish_pad(game);
#else
    ship_controller_publish(&game->poll, &game->host->frame);
#endif
    ShipRaceInput input = {0};
    while (ship_controller_take(&game->poll, &game->host->frame)) ++input.polls;
    ShipRaceClock *clock = &game->race_clock;
    if (clock->shadow && ((uint32_t)game->poll.clock != clock->milliseconds ||
                          (int32_t)clock->polls != input.polls)) {
        fprintf(stderr, "race clock mismatch at update %d: expected %u ms/%u polls, got %d ms/%d polls\n",
                race->frame_clock, clock->milliseconds, clock->polls, game->poll.clock, input.polls);
        abort();
    }
    if (clock->active) input.polls = (int32_t)clock->polls;
    clock->polls = 0;
    uint8_t samples[2][8];
#ifndef SHIP_PSX
    if (clock->active) sample_pads(game, &input, samples, false);
    else
#endif
    for (unsigned port = 0; port < (race_split_screen ? 2u : 1u); ++port) {
        if (game->immediate_race_input) {
            memcpy(samples[port], (uint8_t[]){0, 0, 0xff, 0xff, 0x80, 0x80, 0x80, 0x80}, 8);
            ship_psyz_pad_snapshot(port, samples[port]);
            input.pad[port] = samples[port];
            if (link_settings_brakes(&game->port_settings.values, port) & LINK_BRAKE_ANALOG)
                input.brakes[port] = ship_psyz_pad_airbrakes(port);
        } else {
            input.pad[port] = ship_controller_pad(&game->poll, (int32_t)port * 4);
            input.brakes[port] = game->poll.current_airbrakes[port];
        }
    }
#ifdef SHIP_LAB
    if (game->host->input_audit) audit_input(game->host->input_audit, &input, 1);
#endif
#ifdef DRV_RECORD_RACE
    /* DS measurement: the renderer-free replay feeds these back. */
    extern void drv_record_controls(const ShipRaceInput *input);
    drv_record_controls(&input);
#endif
    if (!ship_game_race_controls(game, &input)) {
        race->fade_step = -16;
        ship_game_race_exit(game, true);
        ship_sound_effect_play(&game->sound, &game->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        return false;
    }
#if SHIP_SCENE_RECORDER
    ShipRaceSignals *signals = race->signals;
    signals->scene = ship_scene_on ? &game->host->scene_signals : NULL;
    if (ship_scene_classic_full || (SHIP_SCENE_AVAILABLE && ship_scene_full_world())) {
        if (!signals->full_effects) {
            signals->full_effects = &game->host->full_storage;
            ship_full_effects_init(signals->full_effects, &race->debris, 0x6d2b79f5u ^ game->entry.track_id);
        }
        signals->full_effects->seen_emitters = 0;
        ship_effect_particle_rebuild(&signals->full_effects->particles);
    } else {
        /* A late switch to Full starts cold, never resurrects old history. */
        signals->full_effects = NULL;
    }
#endif
    return true;
}

static void sample_pads(ShipGame *game, ShipRaceInput *input, uint8_t samples[2][8], bool substep)
{
#ifdef SHIP_PSX
    (void)substep;
#else
    const ShipRaceReport *report = game->race_clock.active ?
        ship_race_report_at(&game->reports, game->race_clock.now, game->immediate_race_input) : NULL;
#endif
    for (unsigned port = 0; port < (race_split_screen ? 2u : 1u); ++port) {
#ifndef SHIP_PSX
        if (report) {
            input->pad[port] = ship_race_report_pad(report, port, &game->port_settings.values,
                game->immediate_race_input ? NULL : &game->poll, samples[port], &input->brakes[port], substep);
            continue;
        }
#endif
        /* Only legacy substeps reach here. */
        if (!ship_psyz_pad_snapshot(port, samples[port])) continue;
        input->pad[port] = samples[port];
        if (link_settings_brakes(&game->port_settings.values, port) & LINK_BRAKE_ANALOG)
            input->brakes[port] = ship_psyz_pad_airbrakes(port);
    }
}

void ship_game_race_publish_world(ShipGame *game)
{
#if SHIP_SCENE_RECORDER
    game->race.visual->step_view_count = 0;
#endif
    ShipGameRace *race = &game->race;
    publish_pickups(race->signals->scene);
    race->visual->text_index = game->host->frame.index * 300;
    if (!race->replay.checkpoint_running) return;
    /* Pickup shading supplies far colour, RGBC and the colour FIFO to the
     * first view. Preserve CODE provenance; never feed view registers back. */
#ifndef SHIP_PSX
    memcpy(game->gte.fc, game->sim_gte.fc, sizeof game->gte.fc);
    memcpy(game->gte.rgbc, game->sim_gte.rgbc, sizeof game->gte.rgbc);
    memcpy(game->gte.rgb, game->sim_gte.rgb, sizeof game->gte.rgb);
    memcpy(game->gte.code_origin, game->sim_gte.code_origin, sizeof game->gte.code_origin);
    /* RTPS does not replace the last magnitude calculation's LZCS/LZCR. */
    game->gte.lzcs = game->sim_gte.lzcs;
    game->gte.lzcr = game->sim_gte.lzcr;
#endif
    /* PAL 2X-8X: R ramps each pit face from this update's colour toward the
     * level the next update writes (to be validated). */
    if (ship_scene_on)
        for (int32_t i = 0; i < race->glow_count; ++i)
            ship_scene_track_pulse((unsigned)(race->glow_faces[i] - race->circuit.circuit.faces),
                                   SCENE_PULSE_GLOW | (uint16_t)race->glow_level);
}

bool ship_game_race_frame(ShipGame *game, ShipRaceTick *tick)
{
    if (!ship_game_race_frame_input(game)) return false;
    *tick = ship_game_race_tick(game, ship_game_race_clock);
    SHIP_EMIT(game, "world effects", ship_game_race_publish_world(game));
    if (tick->exit == SHIP_RACE_STAY) return true;
    ship_game_race_exit(game, tick->exit == SHIP_RACE_RESET);
    return false;
}

/* 80123ecc..80123ee4, once per active view, after its rumble step. */
void ship_game_race_view_begin(const ShipGame *game)
{
    const ShipGameRace *race = &game->race;
    ShipWatchVisibility *watch = ship_race_watch(race->visual);
    game->host->game_renderer.frame = watch ? watch->view.frame : race->visibility.frame;
    game->host->game_renderer.watch = watch;
    ship_frame_claim(&game->host->frame);
    game->race.visual->hud_packets.buffer = (int16_t)game->host->frame.index;
    game->race.visual->text_index = (uint32_t)game->host->frame.primitive_base;
    ship_controller_clear_deferred(&game->race.visual->hud_packets.point_count);
    if (!race_split_screen)
        ship_effect_banks(&game->race.visual->effect_banks, 0, game->entry.track_id,
                          (int16_t)game->host->frame.index, &game->race.weather.state, &game->race.backdrop.state);
}
#endif

void ship_game_race_clear_delay(ShipGame *game)
{
    if (ship_game_capturing(game)) ship_controller_delay(&game->poll, &game->host->frame, 0);
    else game->poll.delay = game->poll.counter = 0;
}

/* The two samples can straddle a controller poll. In particular the
 * finish and save occur before the event timer samples the second one. */
ShipRaceTick ship_game_race_tick(ShipGame *game, int32_t (*clock)(ShipGame *))
{
    Gte *previous = ship_psyz_gte_bind(&game->sim_gte);
    ShipRaceTick tick = {
        .substep_actions = ship_game_race_substep_actions(game),
        .running = !race_countdown_state.halt || race_countdown_state.run_on,
    };
    ship_game_race_frame_ships(game);
    ship_game_race_frame_progress(game, clock(game));
    const bool save = ship_game_race_frame_finish(game);
    if (save && ship_game_capturing(game)) ship_game_trial_save(game);
    ship_game_race_event_time(game, clock(game));
    if (!game->frontend_result && game->race.playback_mode == 1 && race_countdown_state.started == 2) {
        tick.finished = true;
        for (unsigned i = 0; i < game->racers.count; ++i) {
            if (!ship_racer_type_zero(race_racers, i)) continue;
            const uint8_t status = race_racers[i].destroyed;
            if (status == 0) {
                tick.finished = false;
                break;
            }
            tick.classified |= status == 1 || status == 2 || status == 5;
        }
    }
    ship_game_race_frame_post(game);
    ship_game_race_frame_effects(game);
    ship_game_race_frame_world(game);
    tick.exit = ship_game_race_frame_feedback(game, game->host ? game->host->controller.actuators : NULL);
    ship_psyz_gte_bind(previous);
    return tick;
}

void ship_game_race_view_submit(ShipGame *game, int32_t index)
{
    if (ship_game_capturing(game)) SHIP_EMIT(game, "submit", ship_frame_draw(&game->host->presentation, index));
    game->race.first_view = 0;
}

bool ship_game_race_frame_end(ShipGame *game)
{
    ship_game_race_listeners(game);
    ship_frame_audio(&game->sound, &race_countdown_state);
    game->race.event_page ^= 1;
    if (ship_game_capturing(game)) {
        /* Native PAL still queues its picture for scanout, but the simulation
         * sets the next update time. Pause menus keep their own pacing. */
        ShipFrame *frame = &game->host->frame;
        frame->scheduled_race = game->race_clock.active && !frame->pause_menu;
        ship_frame_flip(&game->host->presentation, &game->host->resources.loading, game->fixed_race);
        frame->scheduled_race = false;
    }
    if (game->race.exit_pending && race_countdown_state.run_on == 0) return true;
    if (race_countdown_state.run_on) --race_countdown_state.run_on;
    return false;
}

#if !defined(SHIP_PSX) && !defined(SHIP_NO_DISPLAY)
static void flip_picture(ShipGame *game)
{
    ShipFrame *frame = &game->host->frame;
    frame->scheduled_race = game->race_clock.active && !frame->pause_menu;
    ship_frame_flip(&game->host->presentation, &game->host->resources.loading, game->fixed_race);
    frame->scheduled_race = false;
}
#endif

/* The authored object walk owns stamp transitions. Recording its ordered
 * result must never call a renderer while the walk is in progress. */
void ship_game_race_update_view(ShipGame *game, int32_t i, ShipRaceSnapshot *snapshot, const ShipWorldSink *selection)
{
    /* SDK calls without a Gte argument also need an owner. In particular
     * engine sound uses SquareRoot0, which writes LZCS and LZCR. */
    Gte *previous = ship_psyz_gte_bind(&game->view_gte);
    ShipGameRace *race = &game->race;
    ShipHudVisit hud;
    ShipTrailVisit trails;
    ShipTrailVisit *rings = snapshot ? &snapshot->trails : &trails;
    ShipEffectVisit *effects = snapshot ? &snapshot->effects : NULL;
    if (snapshot) snapshot->index = i;
    ship_game_race_select_view(game, i);
    ship_game_visit_world(&race->circuit, &race->visibility, race_racers[i].camera, selection,
                          snapshot && selection ? &snapshot->world : NULL);
    ship_game_race_update_hud(game, i, snapshot ? &snapshot->hud : &hud);
    const ShipEnginePair engines = ship_game_race_update_ships(game, i, snapshot ? &snapshot->fleet : NULL);
    ship_game_race_engine_sound(game, i, engines);
    ship_game_race_update_rings(game, i, rings);
    const int controller = ship_game_race_update_controller(game, i);
    if (snapshot) snapshot->controller = controller;
    ship_game_race_update_birds(game, effects);
    ship_game_race_update_droid(game);
    ship_game_race_update_notifies(game, snapshot ? &snapshot->notify : NULL);
    ship_game_race_update_effects(game, effects);
    ship_game_race_update_trails(game, rings);
    ship_game_race_update_tail(game, i, effects);
    ship_game_race_update_flush(game, effects);
    ship_psyz_gte_bind(previous);
}

#ifndef SHIP_NO_DISPLAY

void ship_game_race_draw_view(ShipGame *game, const ShipRaceSnapshot *snapshot, bool first, bool skip_scene)
{
    const int32_t i = snapshot->index;
    ShipGameRace *race = &game->race;
    /* Lock reticles belong to presentation. Acquisition can occur at any
     * physics substep, even if the previous picture was skipped. */
    if (first) {
        for (unsigned ship = 0; ship < 15; ++ship)
            for (unsigned slot = 0; slot < 2; ++slot) {
                uint8_t *weight = &race->signals->acquired[ship][slot];
                if (*weight) {
                    race->visual->locks[ship].weight[slot] = *weight;
                    *weight = 0;
                }
            }
    }
    ship_game_race_project_view(game, i);
#ifdef DRV_NO_DRAW
    /* DS profiling: keep the HUD and normal frame submission, but measure
     * the race without constructing any of the 3D draw calls. */
    (void)skip_scene;
    ship_game_race_draw_hud(game, i, &snapshot->hud);
    ship_game_race_draw_controller(game, i, snapshot->controller);
    return;
#endif
#if !SHIP_SCENE_RECORDER
    (void)skip_scene;
#else
    ShipFrame *frame = &game->host->frame;
    /* The native page is also the source for a live switch back to
     * Classic. Retain the upper page before a cut regardless of which
     * renderer currently displays the scene. R shades its own depth probe. */
    const bool glow_view = race->playback_mode == 2 || race->visual->director ||
                           (race_active_racer->destroyed && !race_split_screen);
    const bool feedback_page = !race_split_screen && game->host->presentation.page == 1;
    frame->skip_scene_draw = skip_scene && !glow_view;
    frame->retain_feedback = feedback_page && frame->skip_scene_draw;
    if (ship_scene_on && glow_view && !feedback_page && !race_split_screen) {
        const uint32_t source = ship_scene_feedback_source();
        int origin[2];
        if (source && !ship_frame_redraw(source, origin)) abort();
    }
    game->host->renderer.scratch_only = ship_scene_on && frame->skip_scene_draw &&
                                       !frame->retain_feedback && !frame->legacy_checkpoints;
    ship_scene_classic_live = ship_scene_classic && !frame->classic_pal &&
                              race->effects_update.step.count > 1;
#endif
    ShipWorldView world;
    ShipWatchVisibility *watch = ship_race_watch(race->visual);
    if (watch) {
        const unsigned slot = race->visual->current_view;
        ship_game_visit_watch_world(&race->circuit, watch, watch->view.cameras[slot],
                                    &ship_game_world_storage, &world);
    } else {
        world = snapshot->world;
    }
#ifdef SHIP_PSX
    if (psx_sampling) {
        psx_sample_world(game, i, world.eye ? &world : NULL, snapshot->fleet.phase_step);
    } else
#endif
    {
        if (world.eye) world.eye = race->visual->eye->object;
        SHIP_EMIT(game, "world", ship_game_draw_world(&game->host->game_renderer, &world));
    }
    ship_game_race_draw_hud(game, i, &snapshot->hud);
    ship_game_race_draw_ships(game, i, &snapshot->fleet);
    SHIP_EMIT(game, "shadows", ship_game_race_view_shadows(game, &snapshot->fleet));
    ship_game_race_draw_rings(game, i, first, &snapshot->trails);
    ship_game_race_draw_controller(game, i, snapshot->controller);
    ship_game_race_draw_birds(game, &snapshot->effects);
#ifdef SHIP_PSX
    psx_service_display();
#endif
    ship_output_sample(&race->visual->outputs, &race->outputs, race_active_racer,
                       game->host->game_renderer.frame, game->host->game_renderer.watch);
#ifdef SHIP_PSX
    if (!psx_sampling)
#endif
    SHIP_EMIT(game, "outputs",
        ship_output_render(&race->visual->outputs, &race->visual->effects, race->visual->eye));
    ship_game_race_draw_droid(game);
    ship_game_race_draw_notifies(game, &snapshot->notify);
    ship_game_race_draw_effects(game, &snapshot->effects);
    ship_game_race_draw_trails(game, &snapshot->trails);
    ship_game_race_draw_tail(game, i, &snapshot->effects);
    ship_game_race_draw_flush(game, &snapshot->effects);
#if SHIP_SCENE_RECORDER
    ship_scene_classic_live = false;
#endif
}
#endif

#if !defined(SHIP_PSX) && !defined(SHIP_NO_DISPLAY)
ShipRaceCommit ship_game_race_plan(const ShipGame *game, unsigned update, unsigned early, ShipRaceBoundary boundary)
{
    const ShipRaceClock *clock = &game->race_clock;
    ShipRaceCommit timing = ship_race_plan(clock, update, game->fixed_race, early, boundary);
    /* Latch the pause transition before menu input can clear it.
     * The fast frontend owns its field, not the pending audio event. */
    timing.pause_menu = race_countdown_state.halt == 1 && !race_countdown_state.run_on &&
                        !race_countdown_state.countdown_phase;
    timing.fast_menu = timing.pause_menu && (game->port_settings.values.flags & LINK_SETTINGS_FAST_MENU);
    if (timing.fast_menu) {
        timing.boundary = NULL;
        timing.audio_at = clock->now;
    }
    return timing;
}

static void begin_view(ShipGame *game)
{
    SHIP_EMIT(game, "begin view", ship_game_race_view_begin(game));
}

static void consume_view(ShipGame *game, const ShipRaceSnapshot *snapshot, bool first, const ShipRaceOutput *output)
{
    SHIP_EMIT(game, "completed view",
        ship_game_race_draw_view(game, snapshot, first, output->skip_scene));
}

static void submit_view(ShipGame *game, int32_t index)
{
    SHIP_EMIT(game, "submit", ship_frame_draw(&game->host->presentation, index));
    game->host->renderer.scratch_only = false;
}
#endif

#ifndef SHIP_NO_DISPLAY
#ifdef SHIP_PSX
bool ship_game_race_complete(ShipGame *game, bool skip_scene, void (*before_submit)(unsigned), unsigned update)
#else
bool ship_game_race_present(ShipGame *game, bool skip_scene, ShipRaceCommit timing)
#endif
{
    ShipGameRace *race = &game->race;
    const bool capture = ship_game_capturing(game);
    if (capture) {
        /* Mark the picture, not the current halt value observed a field
         * later. A pause action can change halt while building its menu. */
#ifdef SHIP_PSX
        game->host->frame.pause_menu = race_countdown_state.halt == 1 && race_countdown_state.run_on == 0 &&
                                race_countdown_state.countdown_phase == 0;
        game->host->frame.fast_menu = game->host->frame.pause_menu &&
                               (game->port_settings.values.flags & LINK_SETTINGS_FAST_MENU);
#else
        game->host->frame.pause_menu = timing.pause_menu;
        game->host->frame.fast_menu = timing.fast_menu;
#endif
        race->visual->director = game->race_menu.director;
        if (race->visual->director)
            SHIP_EMIT(game, "spectator",
                ship_game_watch_prepare(game));
    }
#ifdef SHIP_PSX
    /* The console builds its ordering tables in place. No native sink,
     * indirect calls or additional snapshot storage on its stack. */
    bool first = true;
    for (int32_t i = 0; i < race_racer_count; ++i) {
        if (race_racers[i].local_view_slot == 0) continue;
        if (capture) SHIP_EMIT(game, "begin view", ship_game_race_view_begin(game));
        ship_game_race_view_menu(game);
        ShipRaceSnapshot snapshot;
        const ShipWorldSink *storage = capture && !ship_race_watch(race->visual) ? &ship_game_world_storage : NULL;
        SHIP_EMIT(game, "simulation visit",
            ship_game_race_update_view(game, i, capture ? &snapshot : NULL, storage));
        if (capture) {
            SHIP_EMIT(game, "completed view",
                ship_game_race_draw_view(game, &snapshot, first, skip_scene));
            if (first && before_submit) before_submit(update);
        }
        ship_game_race_view_submit(game, i);
        if (capture) game->host->renderer.scratch_only = false;
        first = false;
    }
    const bool restart = ship_game_race_frame_end(game);
#else
    const ShipRaceOutput output = {
        .selection = capture && !game->host->frame.seek_only && !ship_race_watch(race->visual)
            ? &ship_game_world_storage : NULL,
        .begin = begin_view, .consume = game->host->frame.seek_only ? NULL : consume_view,
        .submit = submit_view, .flip = flip_picture,
        .skip_scene = skip_scene,
    };
    const bool restart = ship_game_race_complete(game, capture ? &output : NULL, timing);
#endif
    if (capture) {
        game->host->frame.pause_menu = false;
        game->host->frame.fast_menu = false;
    }
    return restart;
}
#endif

#ifndef SHIP_PSX
bool ship_game_race_complete(ShipGame *game, const ShipRaceOutput *output, ShipRaceCommit timing)
{
    bool first = true;
    /* Grid order is gameplay. Split-screen borrows shared event pools, so
     * finish each visit before the next one changes those pools. */
    for (int32_t i = 0; i < race_racer_count; ++i) {
        if (race_racers[i].local_view_slot == 0) continue;
        if (output) output->begin(game);
        ship_game_race_view_menu(game);
        ShipRaceSnapshot snapshot;
        const ShipWorldSink *storage = output ? output->selection : NULL;
        const bool capture = output && output->consume;
#ifndef SHIP_NO_DISPLAY
        const ShipCpuPhase previous = ship_cpu_enter(SHIP_CPU_VISIT);
#endif
        SHIP_EMIT(game, "simulation visit",
            ship_game_race_update_view(game, i, capture ? &snapshot : NULL, storage));
#ifndef SHIP_NO_DISPLAY
        ship_cpu_enter(previous);
#endif
        if (capture) output->consume(game, &snapshot, first, output);
        /* The first field can fall between the two authored visits,
         * even without a display. Both listeners contribute to one mix. */
        if (first) {
            if (game->race_clock.active) ship_race_clock_advance(&game->race_clock, timing.audio_at);
            if (timing.boundary) timing.boundary(game, timing.audio_at, timing.early);
        }
        if (output) output->submit(game, i);
        game->race.first_view = 0;
        first = false;
    }
    ship_game_race_listeners(game);
    ship_sound_dispatch(&game->sound, (ShipSoundEvent){
        .at = timing.audio_at,
        .countdown = ship_countdown(race_countdown_state.halt, race_countdown_state.countdown_phase),
    });
    game->race.event_page ^= 1;
    if (output) output->flip(game);
    if (game->race.exit_pending && race_countdown_state.run_on == 0) return true;
    if (race_countdown_state.run_on) --race_countdown_state.run_on;
    return false;
}
#endif
