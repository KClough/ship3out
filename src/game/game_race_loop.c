/* Native 8012268c race loop, recovered from ag3-decomp src/fun_8012268c.c.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_main.h"
#include "game_state.h"
#include "camera_player.h"
#include "camera_update.h"
#include "camera_projection.h"
#include "effect_projection.h"
#include "control_frame.h"
#include "collision_vectors.h"
#include "gte_native.h"
#include "scene_overlay.h"
#include "pad_native.h"
#include "event_lifecycle.h"
#include "heap.h"
#include "player_control.h"
#include "ai_control.h"
#include "race_restart.h"
#include "race_rules.h"
#include "racer_feedback.h"
#include "racer_effects.h"
#include "racer_state.h"
#include "recording_restart.h"
#include "rescue_droid.h"
#include "hud_widgets.h"
#include "pause_menu.h"
#include "resident_basics.h"
#include "start_control.h"
#include "screen_overlay.h"
#include "frontend_state.h"
#include "racer_runtime.h"
#include "resource_runtime.h"
#include "sound_reverb.h"
#include "scene_record.h"
#include <libgte.h>
#include <stdio.h>
#include "ship_abort.h"
#include <string.h>

static bool race_countdown_running(void)
{
    return race_countdown_state.halt == 0 || race_countdown_state.run_on != 0;
}

void ship_game_race_reset(ShipGame *game, int32_t mode, int32_t poll_clock)
{
    ShipGameRace *race = &game->race;
    ShipRaceReplay *replay = &race->replay;
    replay->cursor = 0;
    if (race->playback_mode != 2) {
        replay->count = 0;
        replay->sample_count = 0;
        const uint32_t flags = game->port_settings.values.flags;
        replay->detached = false;
        replay->capture = !game->frontend_result && ((flags &
            (LINK_SETTINGS_FAST_MENU | LINK_SETTINGS_PRESENTATION | LINK_SETTINGS_GAME_MENU)) ||
            (race_phase == 1 && getenv("SHIP3OUT_TRIALS")));
        memset(race->airbrakes, 0, sizeof race->airbrakes);
    }
    memset(race->next_hyperthrust, 0, sizeof race->next_hyperthrust);
    memset(race->step_sections, 0, sizeof race->step_sections);
    memset(&race->contacts, 0, sizeof race->contacts);
    memset(race->wall_impacts, 0, sizeof race->wall_impacts);
    memset(race->track_motion, 0, sizeof race->track_motion);
    memset(race->ai_motion, 0, sizeof race->ai_motion);
    race->crossings_pending = 0;
    if (ship_game_capturing(game)) race->visual->music_banner = 0;
    game->sound_engine.reverb_gate = 0; /* 80176270 */
    ShipRaceRestart restart = {
        .field = &race->grid, .runtime = &game->racers, .timing = &race->timing,
        .countdown = &race_countdown_state, .setting = &game->entry.race_menu_state,
        .challenge = &game->challenge, .scores = game->challenge_scores, .tallies = game->challenge_tallies,
        .sound = &game->sound, .spatial = &game->spatial, .geometry = &game->sound_geometry,
        .engine = &game->sound_engine, .stop_mask = 0, .output_mode = game->sound_mode, .external = {0},
        .circuit = &race->circuit.circuit, .weapons = game->assets.weapons, .entries = game->assets.entries,
        .four_reserved = &race->four_reserved, .targeted = race->targeted, .type8 = &race->type8,
        .main_camera = &race->camera, .active_camera = &race->active_camera,
        .random_b = &race->frame_clock, .unknown_d75c0 = &race->unknown_d75c0,
        .ready = race->wrecks, .energy_fraction = race->energy_fraction,
        .previous_energy = race->previous_energy, .energy = race->energy,
        .unknown_8f0ac = &race->unknown_8f0ac, .menu_page = &race->menu_page,
        .dim_value = &race->dim_value, .fade_step = &race->fade_step,
        .fade_value = &race->fade_value, .menu_state = &race->menu_state,
        .replay_override = &race->replay_override, .exit_pending = &race->exit_pending,
        .attract_idle_ticks = &race->attract_idle_ticks, .birds = &race->birds, .link_mode = race_split_screen,
        .particles = &race->particles,
    };
    ship_race_restart(&restart, poll_clock);
    if (ship_game_capturing(game)) {
        ship_racers_visual_reset(&game->racers, &game->host->display, &game->host->game_renderer, &race->visual->hud_packets);
        race->visual->full_effects = NULL;
        race->visual->pulse_count = 0;
    }
    ship_animations_restore(&race->animations, &game->spatial, &game->sound_geometry, race->events.sources,
                            race->events.source_count, game->entry.track_id);
    ship_droid_animation_reset(&game->droid);
    /* 80112ac4 is empty. */
    if (race->playback_mode == 1) {
        race->recording.seed_a = game->random_master;
        race->recording.seed_b = (uint32_t)game->random_pickup;
        race->recording.viewed = race_primary_racer_index;
        race->recording.phase = race_phase;
        ship_recording_begin_local(&race->recording, mode);
    }
    if (race->playback_mode == 2 || race_phase == 1) {
        ShipRecordingRestart recording = {
            .grid = &race->grid, .racers = race_racers, .classes = race->classes,
            .entrants = racer_ship_by_slot, .seed = game->random_master,
            .random = (uint32_t)game->random_pickup, .query_seed = (uint32_t)game->random_query,
            .selected = race_replay_target_index, .reset = race->recording_pending, .racer_count = race_racer_count,
            .start_handler = (void (*)())(void (*)(void))ship_start_control,
            .camera_handler = (void (*)())(void (*)(void))ship_camera_update,
        };
        ship_recording_restart(&recording);
        game->random_master = recording.seed;
        game->random_pickup = (int32_t)recording.random;
        game->random_query = (int32_t)recording.query_seed;
        race->recording_pending = recording.reset;
    }
    for (int32_t i = 0; i < race->section_marker_count; ++i) {
        race->section_markers[i].timer = 0;
        race->section_markers[i].value = 0;
    }
    ship_challenge_start(&(ShipChallengeStart){
        .racers = race_racers, .circuit = &race->circuit.circuit, .start = race->start,
        .bonuses = (const FaceSlot (*)[6])race->bonuses, .origin_route = race->circuit.origin_route,
        .phase = race_phase, .challenge_class = game->entry.speed_class,
        .entrants = game->entry.entrant_count, .track = game->entry.track_id,
    });
    /* Retail first clears the mode when 8018ae34 byte 11 is set; both paths end at 2. */
    race->collision_mode = 2;
    if (race_link_enabled != 0 && race_phase != 6) {
        fprintf(stderr, "[G] unported challenge race setup: 80117bb8\n");
        abort();
    }
}

void ship_game_race_restart(ShipGame *game, int32_t mode, int32_t poll_clock)
{
    ship_game_race_reset(game, mode, poll_clock);
    game->race.event_page = game->host->presentation.page;
    ship_heap_report(ship_main_heap, "About to Start Race");
    ship_heap_report(ship_temp_heap, "About to Start Race");
}

static int32_t race_feedback_enabled(const ShipGame *game, int32_t index, uint8_t setting)
{
    return game->race.playback_mode == 2 || !(race_ships[index].flags & 0x40) ? 0 : setting;
}

void ship_game_race_leave(ShipGame *game, bool reset_session)
{
    if (race_phase != 6) race_phase = 99;
    if (race_link_enabled && reset_session) ship_game_session_reset();
    game->racers.race_mode = race_phase;
    game->racers.participant_mode = race_link_mode;
    ship_racers_reset(&game->racers);
    if (ship_game_capturing(game))
        ship_racers_visual_reset(&game->racers, &game->host->display, &game->host->game_renderer, &game->race.visual->hud_packets);
    race_primary_racer = game->racers.selected;
    race_secondary_racer = game->racers.extra;
    race_active_racer = game->racers.active;
    ship_sound_scene_mute(&game->sound, &game->spatial, (ShipSoundPhase){0, 0});
}

/* 8012bffc: finish queued drawing before releasing the live race owners. */
void ship_game_race_exit(ShipGame *game, bool reset_session)
{
    ship_frame_reset(&game->host->frame);
    ship_frame_mask(&game->host->frame, 0);
    ship_frame_resize(&game->host->frame, ship_temp_heap, 2);
    ship_resources_begin(ship_game_resources(game), &game->host->display, ship_loading_screen);
    ship_game_race_leave(game, reset_session);
    ship_game_music_fade(game);
}

void ship_game_race_begin_tick(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    RosterEntry *entry = &game->entry;
    ship_racer_feedback_configure(&race_racers[race_primary_racer_index].feedback,
                                  race_feedback_enabled(game, race_primary_racer_index, entry->p1_rumble_enabled));
    if (race_secondary_racer_index != -1)
        ship_racer_feedback_configure(&race_racers[race_secondary_racer_index].feedback,
                                      race_feedback_enabled(game, race_secondary_racer_index, entry->p2_rumble_enabled));
    if (race_countdown_running()) race->frame_clock++;
    ShipRaceReplay *replay = &race->replay;
    if (race->playback_mode == 2 && replay->detached) {
        while (replay->cursor < replay->count && replay->frames[replay->cursor].clock < race->frame_clock)
            ++replay->cursor;
    }
    if (ship_game_capturing(game) && (game->port_settings.values.flags & LINK_SETTINGS_ENABLED) && !race->visual->music_banner &&
        race_racers[race_primary_racer_index].f39c ==
        (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown) {
        race->visual->music_banner = 1;
        race->visual->music_banner_ns = race->visual->music_banner_at = 0;
    }
    race_active_racer = &race_racers[race_primary_racer_index];
    race->speed_class = (int8_t)entry->speed_class;
}

bool ship_game_race_controls(ShipGame *game, const ShipRaceInput *input)
{
    ShipGameRace *race = &game->race;
    ship_output_rebuild(&race->outputs, &race->particles);
    race->speed_scale = input->polls;
    if (race->speed_scale < 2) race->speed_scale = 2;
    if (game->fixed_race) race->speed_scale = 2;
    if (race->speed_scale > 6) race->speed_scale = 6;
    if (race->timing.ticks == -1) {
        race->speed_scale = 2;
        race->timing.ticks = 0;
    }
    const int32_t racers[] = {race_primary_racer_index, race_secondary_racer_index};
    const bool live_brakes = race->playback_mode == 1 && !game->frontend_result;
    const bool retail_trial = live_brakes && race_phase == 1 && !game->fixed_race &&
        (game->port_settings.values.input_devices & LINK_INPUT_RETAIL_TRIAL);
    uint16_t trial_brakes = 0;
    for (unsigned port = 0; port < (race_split_screen ? 2u : 1u); ++port) {
        Racer *racer = &race_racers[racers[port]];
        ship_controller_record(racer->pad_sample, input->pad[port]);
        const bool proportional = live_brakes && (link_settings_brakes(&game->port_settings.values, port) & LINK_BRAKE_ANALOG);
        race->airbrakes[racers[port]] = ship_control_airbrakes(&game->controls, port, racer->pad_sample,
                                                              proportional ? input->brakes[port] : 0);
        if (retail_trial && !port) {
            trial_brakes = race->airbrakes[racers[port]];
            race->airbrakes[racers[port]] = 0;
        }
    }

    const ShipRecordingPlayback playback = {
        .countdown = &race_countdown_state, .speed_scale = &race->speed_scale,
        .player_handler = (void (*)())(void (*)(void))ship_player_control,
        .ai_handler = (void (*)())(void (*)(void))ship_ai_control,
        .retail_remote = game->session.trial.retail_controls,
    };
    const ShipControlFrame control = {
        .racers = race_racers, .ships = race_ships, .count = race_racer_count, .map = &game->controls,
        .countdown = &race_countdown_state, .playback = &playback, .mode = race->playback_mode,
        .phase = race_phase, .viewed = race_primary_racer_index, .remote_target = race_replay_target_index,
        .gate_limit = (uint8_t)race->limits[race->speed_class], .clock = race->frame_clock,
        .link_status = race_link_mode, .link_timeout = &race->link_timeout,
        .edge_pending = &game->session.input_pending, .edge_latched = &game->session.input_latched,
        .wrecks = race->wrecks,
        .reverse = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_reverse,
        .chase = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_player,
        .alternate = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_alternate,
        .attached = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_attached,
        .excluded = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown,
        .retail_trial = retail_trial, .trial_brakes = trial_brakes,
        .native_sticks = (game->port_settings.values.flags & LINK_SETTINGS_ENABLED) != 0,
    };
    ship_control_frame(&control, game->frontend_result);
    if (!ship_game_race_substep_actions(game))
        memset(race->next_hyperthrust, 0, sizeof race->next_hyperthrust);
    if (game->frontend_result != 1) return true;
    Racer *primary = &race_racers[race_primary_racer_index];
    const Racer *secondary = race_split_screen ? &race_racers[race_secondary_racer_index] : NULL;
    if (primary->pressed_pad_buttons != 0 ||
        ship_racer_idle_elapsed(primary, secondary, (uint16_t)race->speed_scale,
                                (uint16_t *)&race->attract_idle_ticks, 1500)) {
        if (primary->pressed_pad_buttons != 0) game->session.attract_shown = 0;
        primary->pressed_pad_buttons = 0;
        if (race_secondary_racer_index != -1) race_racers[race_secondary_racer_index].pressed_pad_buttons = 0;
        race->fade_step = 8;
        if (race->fade_value == -1) race->fade_value = 0;
    }
    return !ship_claim_once(&race->quit_claim);
}

int32_t ship_game_race_clock(ShipGame *game)
{
    return ship_controller_clock(&game->poll, &game->host->frame);
}

static void publish_pickups(ShipRaceVisual *visual)
{
    if (!SHIP_SCENE_AVAILABLE) return;
    for (unsigned i = 0; i < visual->pulse_count; ++i) {
        const ShipPickupPulse *pulse = &visual->pad_pulses[i];
        ship_scene_track_pulse(pulse->face, pulse->value);
    }
    visual->pulse_count = 0;
}

bool ship_game_race_substep(ShipGame *game, unsigned phase)
{
    uint8_t samples[2][8];
    ShipRaceInput input = {0};
    if (game->immediate_race_input) {
        for (unsigned port = 0; port < (race_split_screen ? 2u : 1u); ++port) {
            if (!ship_psyz_pad_snapshot(port, samples[port])) continue;
            input.pad[port] = samples[port];
            if (link_settings_brakes(&game->port_settings.values, port) & LINK_BRAKE_ANALOG)
                input.brakes[port] = ship_psyz_pad_airbrakes(port);
        }
    }
    const bool advanced = ship_game_race_integrate(game, phase, game->immediate_race_input ? &input : NULL);
    publish_pickups(game->race.visual);
    return advanced;
}

bool ship_game_race_frame_input(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ship_game_race_begin_tick(game);
    ship_game_music_update(game);
    ship_controller_clear_deferred(&game->race.visual->hud_packets.point_count);
    if (!race_split_screen)
        ship_effect_banks(&race->visual->effect_banks, 0, game->entry.track_id, (int16_t)game->host->frame.index,
                          &race->weather.state, &race->backdrop.state);
    ship_controller_publish(&game->poll, &game->host->frame);
    ShipRaceInput input = {0};
    while (ship_controller_take(&game->poll, &game->host->frame)) ++input.polls;
    uint8_t samples[2][8];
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
    if (!ship_game_race_controls(game, &input)) {
        race->fade_step = -16;
        ship_game_race_exit(game, true);
        ship_sound_effect_play(&game->sound, &game->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        return false;
    }
    race->visual->record_scene = ship_scene_on;
    if (ship_scene_classic_full || (SHIP_SCENE_AVAILABLE && ship_scene_full_world())) {
        if (!race->visual->full_effects) {
            race->visual->full_effects = &race->visual->full_storage;
            ship_full_effects_init(race->visual->full_effects, &race->debris, 0x6d2b79f5u ^ game->entry.track_id);
        }
        race->visual->full_effects->seen_emitters = 0;
        ship_effect_particle_rebuild(&race->visual->full_effects->particles);
    } else {
        /* A late switch to Full starts cold, never resurrects old history. */
        race->visual->full_effects = NULL;
    }
    return true;
}

void ship_game_race_publish_world(ShipGame *game)
{
    game->race.visual->step_view_count = 0;
    ShipGameRace *race = &game->race;
    publish_pickups(race->visual);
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
    game->host->game_renderer.frame = race->visual->director ? race->visual->watch_visibility.view.frame : race->visibility.frame;
    game->host->game_renderer.watch = race->visual->director ? &race->visual->watch_visibility : NULL;
    ship_frame_claim(&game->host->frame);
    game->race.visual->hud_packets.buffer = (int16_t)game->host->frame.index;
    game->race.visual->text_index = (uint32_t)game->host->frame.primitive_base;
    ship_controller_clear_deferred(&game->race.visual->hud_packets.point_count);
    if (!race_split_screen)
        ship_effect_banks(&game->race.visual->effect_banks, 0, game->entry.track_id,
                          (int16_t)game->host->frame.index, &game->race.weather.state, &game->race.backdrop.state);
}

/* 8012ba1c: per-view menu, countdown text or pause, then dim and fade. */
static void race_view_menu(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    const bool capture = ship_game_capturing(game);
    if (race_countdown_running()) {
        if (capture) ship_controller_delay(&game->poll, &game->host->frame, 0);
        else game->poll.delay = game->poll.counter = 0;
    }
    race->dim_step = -8;
    if (capture && ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_MENU);
    if (race_countdown_state.countdown_phase == 3) {
        if (ship_menu_countdown_step(&race_countdown_state, &race->dim_step) && capture)
            SHIP_EMIT(game, "countdown", ship_game_race_countdown_text(game));
    } else if (race_countdown_state.halt == 1 && race_countdown_state.run_on == 0 &&
        race_countdown_state.countdown_phase == 0) {
        /* Buttons held under the pause menu stay masked after it closes. */
        for (unsigned i = 0; i < race_racer_count; ++i) race_racers[i].recording_suppressed_actions = 0xA000;
        ship_sound_reverb_depth(&game->sound, 0);
        ship_sound_scene_mute(&game->sound, &game->spatial, (ShipSoundPhase){0, 0});
        /* 80137df4 is empty in retail. */
        ship_game_race_pause(game);
    } else if (ship_racers_disabled(race_racers, race->wrecks, race_racer_count))
        ship_game_race_results(game);
    else {
        race->pause_initial = 1;
        race->pause_fields = 0;
    }
    if (capture && ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_SCREEN);
    ShipScreenOverlay dim = {race->dim_value, race->dim_step, 0};
    if (capture)
        SHIP_EMIT(game, "dim",
            ship_screen_dim(&game->host->renderer, dim.value, game->host->display.dither_bits));
    ship_screen_dim_advance(&dim);
    race->dim_value = dim.value;
    race->dim_step = dim.step;
    ShipScreenOverlay fade = {race->fade_value, race->fade_step, (int32_t)race->quit_claim};
    const ShipScreenOverlay previous = fade;
    ship_screen_fade_advance(&fade);
    if (capture)
        SHIP_EMIT(game, "fade",
            ship_screen_fade(&game->host->renderer, &previous, fade.value, game->host->display.dither_bits));
    race->fade_value = fade.value;
    race->fade_step = fade.step;
    race->quit_claim = (uint32_t)fade.peaked;
    if (!capture) return;
    /* Linked after the fade so it draws under it, rising out of black with
     * the fly-by. */
    if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_CENTER);
    SHIP_EMIT(game, "music banner", ship_game_race_music_banner(game, race_countdown_running()));
    if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_SCREEN);
}

static void race_select_camera(ShipGameRace *race, Racer *racer)
{
    race->active_camera = racer->camera;
    /* All these views were allocated as full native TransformObject owners. */
    *(TransformObject *)(void *)race->camera.object = *(TransformObject *)(void *)racer->camera->object;
    race_active_racer = racer;
}

static void race_driving_lens(ShipGame *game, const Racer *racer)
{
    const unsigned cls = racer_class_index;
    const ShipViewProjection lens = ship_game_view_projection(racer->camera_left, racer->camera_right,
        racer_class_projection_width[cls], racer_class_projection_height[cls],
        racer_class_projection_scale_x[cls], racer_class_projection_scale_y[cls]);
    const TransformObject *root = (const TransformObject *)racer->camera->object->rotation;
    while (root->parent) root = root->parent;
    ship_world_projection(&game->view_gte, ((const MATRIX *)root)->m, lens.aspect, lens.screen, lens.distance);
    gte_write_ctrl(&game->view_gte, 24, (uint32_t)racer->geom_offset_x << 16);
    gte_write_ctrl(&game->view_gte, 25, (uint32_t)racer->geom_offset_y << 16);
}

/* 80123ee4..80124050: view menu/fade, overlay draw environment, camera
 * transform publication and the view's real projection extents. */
void ship_game_race_view_prepare(ShipGame *game, int32_t index)
{
    ShipGameRace *race = &game->race;
    const bool capture = ship_game_capturing(game);
    if (--race->frames_left == 0) {
        if (capture && ship_scene_on) ship_scene_overlay_field(true);
        race_view_menu(game);
        if (capture) {
            if (ship_scene_on) ship_scene_overlay_field(false);
            const unsigned page = game->host->presentation.page == 0 ? 0 : 1;
            ship_renderer_link(game->host->renderer.ot, &game->host->display.overlay[page].dr_env);
        }
        race->frames_left = race->frames;
    }
    Racer *racer = &race_racers[index];
    race_select_camera(race, racer);
    /* A flock can leave the active set on a failed depth test. Spawn records
     * advance only on accepted RTPS. Neither belongs to the output camera. */
    const SpawnRecord *records = race->spawn.records;
    if (race->birds.count || records[0].life > 0 || records[1].life > 0 || records[2].life > 0 || records[3].life > 0) {
        race_driving_lens(game, racer);
    }
    if (!capture) return;
    SHIP_EMIT(game, "projection",
        ShipRaceVisual *visual = race->visual;
        ShipWatchCamera *watch = visual->director ? &visual->watch[index != race_primary_racer_index] : NULL;
        visual->eye = watch ? &watch->camera : racer->camera;
        race->visual->effects.camera = visual->eye;
        race->visual->effects.dither = game->host->display.dither_enabled;
        SetGeomOffset(racer->geom_offset_x, racer->geom_offset_y);
        const unsigned cls = racer_class_index;
        ship_game_projection(&game->host->game_renderer, watch ? watch->left : racer->camera_left,
                              watch ? watch->right : racer->camera_right,
                              racer_class_projection_width[cls], racer_class_projection_height[cls], racer_class_projection_scale_x[cls], racer_class_projection_scale_y[cls]);
    );
}

/* A hidden HUD still advances warning, lap and icon state. No glyph, OT,
 * or packet cursor is needed until the view consumes this plan. */
bool ship_game_race_hud_update(ShipGame *game, int32_t index, ShipHudWidgets *widgets,
                               ShipHudFrame *frame, ShipHudPlan *plan)
{
    ShipGameRace *race = &game->race;
    Racer *racer = &race_racers[index];
    if (race_countdown_state.exit_timer || !(race_ships[racer->ship_index].flags & 0x40) ||
        race->wrecks[index] != -1)
        return false;
    *widgets = (ShipHudWidgets){
        .resources = &game->hud, .mode = race->hud_mode, .shade = game->text_shade,
        .tick = race->frame_clock, .phase = race->timing.ticks,
        .screen_mode = race_split_screen, .disabled = race_countdown_state.halt,
        .speed_scale = race->speed_scale,
    };
    *frame = (ShipHudFrame){
        .route = {.circuit = &race->circuit.circuit, .speed = &race_speed_class,
                  .challenge = race_roster_ready, .mirror = event_script_flags},
        .rival = {.circuit = &race->circuit.circuit, .order = race->active,
                  .order_count = race->grid.active_count, .lap_length = race->circuit.lap_length,
                  .slots = race->laps},
        .laps = {.phase = race_phase, .laps = (uint8_t)race->limits[(int8_t)game->entry.speed_class],
                 .replay = race_countdown_state.started},
        .standing = {.phase = race_phase, .clock = race->frame_clock, .target = race_replay_target_index,
                     .game_type = game->challenge.kind, .selection_mode = race_link_mode,
                     .checkpoints = game->entry.checkpoints_enabled, .scores = game->challenge_scores,
                     .tallies = game->challenge_tallies,
                     .messages = (const uint8_t *const *)game->language.strings},
        .reverse_camera = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_reverse,
        .wrecks = race->wrecks, .energies = race->energy, .fractions = race->energy_fraction,
        .timers5 = race->timers5, .timers11 = race->timers11, .setup = &game->entry,
        .link_target = race_primary_racer_index, .pause = race->fade_value, .view = race->playback_mode,
    };
    *plan = ship_hud_advance(widgets, frame, race_ships, race_racers, racer, game->frontend_result);
    race->hud_mode = widgets->mode;
    game->text_shade = widgets->shade;
    return true;
}

void ship_game_race_view_hud(ShipGame *game, int32_t index)
{
    ShipHudWidgets widgets;
    ShipHudFrame frame;
    ShipHudPlan plan;
    if (!ship_game_race_hud_update(game, index, &widgets, &frame, &plan) ||
        !ship_game_capturing(game) || game->race_menu.hide_hud) return;
    ShipGameRace *race = &game->race;
    Racer *racer = &race_racers[index];
    const uint32_t settings = game->port_settings.values.flags;
    const bool precise_clock = ship_scene_on && (settings & LINK_SETTINGS_SIM_MASK) == (1u << LINK_SETTINGS_SIM_SHIFT) &&
        race->playback_mode == 1 && !game->frontend_result;
    if (precise_clock) {
        uint8_t flags = SCENE_HUD_PRECISE;
        if (game->fixed_race && !race_countdown_state.halt && !racer->destroyed && race->timing.delta > 0) {
            const Ship *ship = &race_ships[racer->ship_index];
            if (race_countdown_state.started && ship->lap_number < race->timing.laps + 1)
                flags |= SCENE_HUD_RACE_RUNNING;
            if (ship->handler == ship_player_control || ship->handler == ship_track_return ||
                (ship->handler == ship_ai_control && ship->autopilot_time_left > 0))
                flags |= SCENE_HUD_CHECK_RUNNING;
        }
        ship_scene_hud_timing(flags);
    }
    /* General glyphs share the packet cursor; extended glyphs retain their
     * independent indexed pool, just as in the existing frontend renderer. */
    ShipTextRenderer text = game->host->fonts.renderer.base;
    text.next = (POLY_FT4 *)game->host->renderer.packets;
    text.head = game->host->renderer.ot;
    ShipExtendedTextRenderer *extended = &game->host->fonts.renderer;
    extended->base.next = game->host->text_packets + race->visual->text_index;
    extended->base.head = game->host->renderer.ot;
    widgets.renderer = &game->host->renderer;
    widgets.text = &text;
    widgets.textures = (const QuadTextureResource *const *)game->texture_table;
    widgets.layout = &ship_hud_retail_layout;
    widgets.dither = game->host->display.dither_bits;
    widgets.buffer = game->host->frame.index;
    widgets.font_override = game->session.quit;
    widgets.precise_clock = precise_clock;
    frame.extended = extended;
    SHIP_EMIT(game, "hud", ship_hud_emit(&widgets, &frame, race_ships, race_racers, racer, &plan));
    race->visual->text_index = (uint32_t)(extended->base.next - game->host->text_packets);
}

void ship_game_race_view_controller(ShipGame *game, int32_t index)
{
    if (race_countdown_state.halt) return;
    ShipGameRace *race = &game->race;
    const bool missing = ship_menu_pad_missing(race_racers, race->wrecks, &race_countdown_state,
                                               race->playback_mode, index, race->speed_scale);
    if (!ship_game_capturing(game)) return;
    ShipTextRenderer text = game->host->fonts.renderer.base;
    text.next = (POLY_FT4 *)game->host->renderer.packets;
    text.head = game->host->renderer.ot;
    ShipExtendedTextRenderer *extended = &game->host->fonts.renderer;
    extended->base.next = game->host->text_packets + race->visual->text_index;
    extended->base.head = game->host->renderer.ot;
    ShipMenuText menu = {
        .text = &text, .messages = (const uint8_t *const *)game->language.strings,
        .columns = race->menu_columns, .rows = race->menu_rows,
        .link_mode = race_split_screen, .font_override = game->session.quit,
    };
    ShipRaceMenu session = {
        .text = &menu, .racers = race_racers, .setup = &game->entry,
        .countdown = &race_countdown_state, .primary = race_primary_racer_index,
        .count = race_racer_count, .recording_mode = &race->playback_mode,
    };
    ShipPauseMenu controller = {
        .race = &session, .extended = extended, .ships = race_ships,
        .wrecks = race->wrecks, .speed = race->speed_scale,
        .split = race_split_screen, .secondary = race_secondary_racer_index, .remote_primary = race_remote_primary_index,
        .link_status = race_link_mode, .help = game->language.strings[0x10a], /* 8017c344 */
        .shade = game->text_shade,
    };
    SHIP_EMIT(game, "controller", ship_menu_controller(&controller, index, missing));
    game->host->renderer.packets = (uint8_t *)text.next;
    race->visual->text_index = (uint32_t)(extended->base.next - game->host->text_packets);
}

static ShipEventContext race_event_context(ShipGame *game, uint16_t texture_base)
{
    const ShipGameRace *race = &game->race;
    return (ShipEventContext){
        .gte = &game->gte, .textures = &game->textures,
        .sound = &game->sound, .spatial = &game->spatial,
        /* Event IDs 43..46 are mono assets: mode 2 never reads phase. */
        .sound_phase = {0, 0}, .texture_base = texture_base,
        .phase_id = race->active_camera->section->route,
        .display_page = (int16_t)race->event_page, .mirrored = event_script_flags,
        .track_index = (uint8_t)((uint32_t)game->entry.startup_tag >> 16),
        .track_kind = game->entry.track_id,
    };
}

void ship_game_race_view_birds(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    if (!race->birds.count || race_split_screen) return;
    ShipBirdSamples samples;
    ship_bird_observe(&race->birds, race_split_screen, race->active_camera->object, &game->view_gte, &samples);
    if (ship_game_capturing(game))
        SHIP_EMIT(game, "birds",
            ship_bird_emit(&race->birds, &samples, &game->race.visual->hud_packets, &game->host->game_renderer, &race->visual->model_queue));
}

void ship_game_race_view_droid(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    const ShipEventContext context = race_event_context(game, game->assets.droid_base);
    if (ship_event_dispatch(&context, &game->droid) != SHIP_EVENT_OK) {
        fprintf(stderr, "[G] event divisor BREAK 7 in rescue-droid dispatch: 800e7428\n");
        abort();
    }
    for (unsigned i = 0; i < 15; ++i) {
        ObjectHeader *model = ship_droid_pose(&race_racers[i]);
        if (model && ship_game_capturing(game))
            SHIP_EMIT(game, "droid",
                ship_droid_model(&game->host->game_renderer, &race->visual->model_queue, model, i));
    }
}

#ifndef SHIP_NO_DISPLAY
/* A view's effect pass through `effects`, into the given record state and
 * retained packets. */
typedef struct {
    ShipSpawnEffects *spawn;
    const ShipDebrisEffects *debris;
    TILE *weather_tiles, *backdrop_tiles;
    TILE_1 *weather_dots;
    POLY_G4 *backdrop_quads;
    const ShipRaceStepView *saved;
    const ShipSpawnView *projected;
    uint8_t weather_offset;
    bool pool;
    const SceneRacePlayer *eye;
} RaceEffectState;

static void race_effects_draw(ShipGame *game, ShipEffects *effects, const RaceEffectState *state)
{
    ShipGameRace *race = &game->race;
    /* The native pass already owns tile triples, bank styles, depth cue,
     * spawn rotation and draw modes. Capture it as one replaceable batch.
     * Other effects still use their PAL-relative scene anchors. */
    const bool scratch = state->pool && state->saved && ship_scene_classic;
    const bool batch = scratch || (state->pool && ship_scene_classic_live);
    ShipOrderingTag *ot = effects->renderer->ot;
    const unsigned buffer = scratch ? state->saved->buffer : (unsigned)game->host->frame.index;
    if (scratch) {
        memset(ot, 0, SCENE_CLASSIC_BUCKETS * sizeof *ot);
        const SceneRacePlayer *eye = state->eye;
        if (eye) {
            ViewObject *object = effects->camera->object;
            object->x = eye->camera[0];
            object->y = eye->camera[1];
            object->z = eye->camera[2];
            const ShipSceneCamera *base = &state->saved->scene;
            int16_t rotation[3][3];
            for (unsigned a = 0; a < 3; ++a)
                for (unsigned k = 0; k < 3; ++k) {
                    const float x = eye->camera_rotation[3*a+k];
                    rotation[a][k] = (int16_t)(x + (x < 0 ? -0.5f : 0.5f));
                }
            ship_world_projection(effects->renderer->gte, rotation,
                eye->camera_screen ? eye->camera_aspect : base->aspect,
                eye->camera_screen ? eye->camera_screen : base->screen,
                eye->camera_screen ? eye->camera_distance : base->distance);
        }
    } else if (batch) {
        ship_scene_classic_runs(ot, SCENE_CLASSIC_MIDDLE);
        ship_scene_classic_mark(ot);
    }
    ShipSpawnView substep;
    const ShipSpawnView *projected = state->projected;
    if (state->saved) {
        ship_effect_spawns_update(effects->renderer->gte, effects->camera->object, state->spawn->records,
                                  race_ships, NULL, &substep);
        projected = &substep;
    }
    const ShipSpawnFrame spawn = {
        .frames = (const QuadTextureResource *const *)game->assets.effects.frames,
        .fades = (const QuadTextureResource *const *)game->assets.effects.fades,
        .spark = game->assets.effects.sparks[4], .aspect = race->effect_aspect, .buffer = buffer,
    };
    ship_effect_spawns(effects, state->spawn, &spawn, projected);
    if (!race_split_screen) {
        if (game->entry.track_id == 4) {
            const ShipWeatherEffects weather = {
                .lanes = &race->weather.state, .tiles = state->weather_tiles,
                .dots = state->weather_dots, .buffer = buffer,
                .tile_offset = state->weather_offset,
            };
            ship_effect_weather(effects, &weather);
        } else if (game->entry.track_id == 6) {
            const ShipBackdropEffects backdrop = {
                .state = &race->backdrop.state,
                .tiles = state->backdrop_tiles,
                .tile_offset = race->visual->effect_banks.tile,
                .quads = state->backdrop_quads + race->visual->effect_banks.quad,
                .lifetimes = &race->backdrop.lifetimes,
            };
            ship_effect_backdrop(effects, &backdrop);
        }
    }
    if (batch) {
        ship_scene_classic_runs(ot, SCENE_CLASSIC_POOL);
        if (!scratch) ship_scene_classic_mark(ot);
        else if (state->eye) {
            *effects->camera->object = state->saved->object;
            Gte *g = effects->renderer->gte;
            for (unsigned i = 0; i < 8; ++i) gte_write_ctrl(g, i, gte_read_ctrl(&state->saved->gte, i));
            gte_write_ctrl(g, 26, gte_read_ctrl(&state->saved->gte, 26));
        }
    }
    ship_effect_debris(effects, state->debris, game->host->frame.index);
    const uint8_t *first = effects->renderer->packets;
    ship_effect_events(effects, race->effects_update.step.count > 1 ? &race->effects_update.births : NULL);
    ship_effect_particles(effects);
    if (race->visual->full_effects && ship_scene_on) {
        /* Record only. Never allocate packets or touch the live GTE/shared
         * scratch, including when replaying the pool for another view. */
        ShipFullEffects *full = race->visual->full_effects;
        Gte gte = *effects->renderer->gte;
        ShipRenderer renderer = *effects->renderer;
        ShipEffects extra = {
            .renderer = &renderer, .camera = effects->camera, .dither = effects->dither,
            .particle_texture = effects->particle_texture, .event_texture = effects->event_texture,
            .event_texture_two = effects->event_texture_two, .circuit = effects->circuit,
            .particle_templates = {effects->particle_templates[0], effects->particle_templates[1]},
            .particles = full->puffs, .particle_lifetimes = full->particles.lifetimes,
            .particle_walls = full->particles.walls, .events = full->events.records,
            .event_lifetimes = full->events.lifetimes, .event_mask = &full->events.mask,
        };
        renderer.gte = &gte;
        renderer.shared = extra.scratch;
        ship_full_lines(&extra, &full->debris);
        ship_full_sprites(&extra);
    }
    if (!state->saved && (ship_scene_classic_live || ship_scene_classic_full)) {
        /* Sprites use the packet arena; debris uses triple-buffered banks. */
        ship_scene_classic_replace(first, effects->renderer->packets);
        const ShipDebrisEffects *d = state->debris;
        ship_scene_classic_replace(d->lines, d->lines + SCENE_DEBRIS_COUNT * 3);
        if (d->trails_enabled)
            ship_scene_classic_replace(d->trail_lines, d->trail_lines + SCENE_DEBRIS_TRAILS * 3);
    }
}

static bool race_effect_pool(const ShipGame *game)
{
    if (!race_split_screen && (game->entry.track_id == 4 || game->entry.track_id == 6)) return true;
    if (ship_scene_classic)
        for (unsigned i = 0; i < 4; ++i)
            if (game->race.spawn.records[i].life > 0) return true;
    return false;
}
#endif

void ship_game_race_view_effects(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    const bool stepped = race->effects_update.step.count > 1;
#ifndef SHIP_NO_DISPLAY
    const bool capture = ship_game_capturing(game);
    const bool pool = capture && race_effect_pool(game);
    ShipRaceStepView *view = NULL;
    if (capture && stepped && ship_scene_on && race->visual->step_view_count < 2) {
        view = &race->visual->step_views[race->visual->step_view_count++];
        view->gte = *game->host->renderer.gte;
        view->buffer = game->host->frame.index;
        view->camera = *race->visual->eye;
        view->object = *race->visual->eye->object;
        view->scene = ship_scene_open_camera();
        view->scene_view = ship_scene_open_view();
        view->viewed = (unsigned)race_active_racer->ship_index;
    }
#endif
    ShipSpawnView projected;
    ship_effect_spawns_update(&game->view_gte, race->active_camera->object, race->spawn.records, race_ships,
                              stepped ? NULL : &cosmetic_random, &projected);
    const uint8_t weather_offset = !race_split_screen && game->entry.track_id == 4
        ? ship_effect_random(&cosmetic_random) & 3 : 0;
#ifndef SHIP_NO_DISPLAY
    if (capture) {
        SHIP_EMIT(game, "effects",
            if (race->visual->director)
                ship_effect_spawns_reproject(&game->gte, race->active_camera->object, race->visual->eye->object,
                                              race->spawn.records, &projected);
            if (view) view->weather_offset = weather_offset;
            ShipEffects *effects = &race->visual->effects;
            effects->camera = race->visual->eye;
            effects->dither = game->host->display.dither_enabled;
            if (ship_scene_on) ship_scene_effects_stepped(stepped);
            race_effects_draw(game, effects, &(RaceEffectState){
                .projected = &projected, .weather_offset = weather_offset, .pool = pool,
                .spawn = &race->spawn, .debris = &race->debris,
                .weather_tiles = race->weather.tiles, .backdrop_tiles = race->backdrop.tiles,
                .weather_dots = race->weather.dots, .backdrop_quads = race->backdrop.quads,
            });
            if (ship_scene_on) ship_scene_effects_stepped(false);
        );
    }
#else
    (void)weather_offset;
#endif
    bool projected_spark = false;
    for (unsigned i = 0; i < race->event_records->mask; ++i) {
        EventRec48 *record = &race->event_records->records[i];
        if (!record->active || !record->pad_2c) continue;
        if (!projected_spark) {
            race_driving_lens(game, race_active_racer);
            projected_spark = true;
        }
        ship_effect_consume_spark(&game->view_gte, race->active_camera->object, record);
    }
}

void ship_game_race_view_trails(ShipGame *game)
{
    const int32_t fade = ship_game_race_trail_fade(game);
    const uint32_t seed = ship_game_race_road_sparks(game);
    if (ship_game_capturing(game)) SHIP_EMIT(game, "trails", ship_game_race_view_trails_draw(game, fade, seed));
}

#ifndef SHIP_NO_DISPLAY
void ship_game_race_step_effects(ShipGame *game, const SceneRaceMotion *motion)
{
    ShipGameRace *race = &game->race;
    const unsigned phase = motion->phase;
    if (!ship_scene_on || race->effects_update.step.count < 2 || !race->visual->step_view_count) return;
    /* Copies of everything the pass writes. Packet counts are those of
     * weather_init, backdrop_init and ship_effect_debris_init. */
    static ShipOrderingTag ot[1074];
    static uint8_t packets[256 * 1024];
    static TILE weather_tiles[416], backdrop_tiles[514];
    static TILE_1 weather_dots[402];
    static POLY_G4 backdrop_quads[74];
    static LINE_G2 lines[SCENE_DEBRIS_COUNT * 3];
    static LINE_G4 trail_lines[SCENE_DEBRIS_TRAILS * 3];
    static ShipEffects effects;
    static ShipSpawnEffects spawn;
    static ShipDebrisEffects debris;
    if (game->entry.track_id == 4) {
        memcpy(weather_tiles, race->weather.tiles, sizeof weather_tiles);
        memcpy(weather_dots, race->weather.dots, sizeof weather_dots);
    } else if (game->entry.track_id == 6) {
        memcpy(backdrop_tiles, race->backdrop.tiles, sizeof backdrop_tiles);
        memcpy(backdrop_quads, race->backdrop.quads, sizeof backdrop_quads);
    }
    Gte *gte = game->host->renderer.gte;
    const Gte saved = *gte;
    ship_scene_step_begin(phase);
    for (unsigned v = 0; v < race->visual->step_view_count; ++v) {
        const ShipRaceStepView *view = &race->visual->step_views[v];
        *gte = view->gte;
        ViewObject object = view->object;
        ViewCamera camera = view->camera;
        camera.object = &object;
        ShipRenderer renderer = game->host->renderer;
        renderer.ot = ot;
        renderer.packets = packets;
        effects = race->visual->effects;
        effects.renderer = &renderer;
        effects.camera = &camera;
        spawn = race->spawn;
        debris = race->debris;
        debris.lines = lines;
        debris.trail_lines = trail_lines;
        ship_scene_step_view(view->scene_view, &view->scene);
        const SceneRacePlayer *eye_motion = NULL;
        for (unsigned p = 0; p < SCENE_RACE_PLAYERS; ++p)
            if (motion->player[p].view == view->scene_view + 1) eye_motion = &motion->player[p];
        /* Match Classic's cut rule: the retained world still covers only
         * the captured hemisphere, even if a live eye has turned around. */
        const int16_t *forward = view->scene.rotation + 6;
        const float *dir = eye_motion ? eye_motion->camera_rotation + 6 : NULL;
        const bool cut = dir && dir[0]*forward[0] + dir[1]*forward[1] + dir[2]*forward[2] <= 0;
        race_effects_draw(game, &effects, &(RaceEffectState){
            .weather_offset = view->weather_offset, .pool = race_effect_pool(game),
            .spawn = &spawn, .debris = &debris,
            .weather_tiles = weather_tiles, .backdrop_tiles = backdrop_tiles,
            .weather_dots = weather_dots, .backdrop_quads = backdrop_quads,
            .saved = view, .eye = cut ? NULL : eye_motion,
        });
        ship_game_race_step_view_trails(game, &camera, view->viewed, phase);
        /* Project onto the road below the same eye that produced the shot. */
        const ViewCamera *live = race->visual->director ? &race->visual->watch[view->scene_view].camera :
                                                 race_racers[view->viewed].camera;
        const int32_t offset[] = {live->object->x, live->object->y, live->object->z};
        const int32_t *eye = eye_motion ? eye_motion->camera : offset;
        ship_game_race_scene_reflections(game, &effects, view, eye, live->section, phase);
    }
    ship_scene_step_end();
    *gte = saved;
}
#endif

/* 800f7eb8: orange indicators over eligible other ships. */
static void race_ship_indicators(const ShipGame *game)
{
    const ShipGameRace *race = &game->race;
    if (race->playback_mode == 2) return;
    const ViewObject *camera = race->visual->eye->object;
    const unsigned player = race_active_racer->ship_index;
    static const int8_t corners[7][2] = {
        {-16, -16}, {16, -16}, {-16, -9}, {16, -9},
        {-16, -9}, {16, -9}, {0, 8},
    };
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        const int32_t index = race->grid_order[i];
        const Ship *ship = &race_ships[index];
        if (!(ship->flags & 0x40) || race->wrecks[i] != -1 ||
            !ship_racer_type_zero(race_racers, index) || index == (int32_t)player ||
            (ship->flags_ec & 0x10000) ||
            !ship_racer_effect_bit(race_racers, (int32_t)player,
                race->visual->director ? race->visual->watch_mask[index] : ship->view_mask))
            continue;
        const int16_t x = (uint16_t)ship->pos.vx + (uint16_t)camera->x;
        const int16_t y = (uint16_t)ship->pos.vy + (uint16_t)camera->y - 256u;
        const int16_t z = (uint16_t)ship->pos.vz + (uint16_t)camera->z;
        ship_gte_vector(game->host->renderer.gte, 0, x, y, z);
        gte_execute(game->host->renderer.gte, 0x4a180001);
        const uint32_t depth = gte_read_data(game->host->renderer.gte, 19);
        if (depth < 701) continue;
        const int32_t scale = 0x400000u / depth;
        const uint32_t sxy = gte_read_data(game->host->renderer.gte, 14);
        int16_t xy[4][2];
        for (unsigned j = 0; j < 4; ++j) {
            xy[j][0] = (uint16_t)sxy + ((corners[j][0] * scale) >> 11);
            xy[j][1] = (uint16_t)(sxy >> 16) + ((corners[j][1] * scale) >> 11);
        }
        const CVECTOR color = {255, 165, 0, 0};
        POLY_F4 *quad = ship_effect_flat_quad(&game->host->renderer, xy, color, 0);
        for (unsigned j = 0; j < 3; ++j) {
            xy[j][0] = (uint16_t)sxy + ((corners[j + 4][0] * scale) >> 11);
            xy[j][1] = (uint16_t)(sxy >> 16) + ((corners[j + 4][1] * scale) >> 11);
        }
        POLY_F3 *triangle = ship_effect_flat_triangle(&game->host->renderer, xy, color, 0);
        ship_renderer_link(game->host->renderer.ot, quad);
        ship_renderer_link(game->host->renderer.ot, triangle);
        if (ship_scene_on) {
            const int16_t anchor[3] = {x, y, z};
            const SceneEffectCamera view = ship_scene_effect_camera(game->host->renderer.gte);
            ship_scene_overlay_check(&view, anchor, sxy, "ship indicator");
            for (unsigned part = 0; part < 2; part++) {
                SceneOverlay draw = {.corners = 4 - part, .anchor = {x, y, z}};
                /* Classic applies the depth scale after live projection. */
                const int32_t size = ship_scene_classic_live ? 2048 : scale;
                if (ship_scene_classic_live) draw.target_ship = index+1;
                for (unsigned k = 0; k < draw.corners; k++)
                    for (unsigned a = 0; a < 2; a++) draw.xy[k][a] = (corners[part * 4 + k][a] * size) >> 11;
                ship_overlay_color(&draw, color);
                ship_scene_overlay(&draw, &view);
                if (ship_scene_classic_live)
                    ship_scene_classic_patch(part ? (void *)triangle : (void *)quad,
                                             SCENE_PATCH_INDICATOR, ship_scene_overlay_count()-1);
            }
        }
    }
}

static ShipEventFrame race_event_frame(ShipGame *game, int32_t index, const ShipEventContext *dispatch)
{
    ShipGameRace *race = &game->race;
    return (ShipEventFrame){
        .full = race->replay.checkpoint_running ? ship_game_full_effects(game) : NULL,
        .last_view = !race_split_screen ||
                     (index >= race_primary_racer_index && index >= race_secondary_racer_index),
        .dispatch = dispatch, .sound_geometry = &game->sound_geometry,
        .particles = &race->particles, .events = race->event_records,
        .random_state = &cosmetic_random,
        .mode = race_racers[index].local_view_slot, .walk_mode = game->frontend_result,
        .timer_step = race->speed_scale * 20,
    };
}

static void race_targets_draw(ShipGame *game, const Racer *racer, const Ship *viewed, int32_t index)
{
    ShipGameRace *race = &game->race;
    race->billboards.block_insertion = race_countdown_state.halt == 1;
    const ShipRouteMarkerDraw markers = {
        .billboards = &race->billboards,
        .parent = (TransformObject *)(void *)race->visual->eye->object,
        .control = race->timing.ticks, .disabled = race_countdown_state.halt,
        .route_option = game->entry.checkpoints_enabled, .game_mode = race_phase,
    };
    ship_route_markers_draw(&game->host->game_renderer, &race->visual->model_queue, racer->local_view_slot,
        race->route_marker_count, race->route_markers, race->route_models, &markers);
    ship_lock_on_targets(race->visual->locks, race_ships, race_active_racer->ship_index,
        race->visual->eye, race->effect_aspect, &game->gte,
        ship_scene_on ? race->visual->lock_overlays : NULL);
    if (!game->race_menu.hide_hud && racer->f39c != (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_reverse) {
        ship_effect_lock_on(&game->host->renderer, &race_ships[index], &race->visual->locks[index],
            game->models.second, race->playback_mode,
            race_active_racer->f39c == (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_reverse,
            ship_scene_on ? race->visual->lock_overlays[index] : NULL);
        if (viewed->pickup == 3 && viewed->target[0] != -1) {
            const ShipMarkerEffects target = {
                .textures = (const QuadTextureResource *const *)game->texture_table,
                .phase = race->models.phases, .energy = race->energy,
                .texture_base = game->models.pickup_base,
                .green = *ship_executable_at(&game->executable, 0x8016eae7, 1),
                .blue = *ship_executable_at(&game->executable, 0x8016eae7, 1),
            };
            ship_effect_marker(&race->visual->effects, &target, race_ships, viewed->target[0], 0);
        }
    }
}

/* 8012268c's remaining producers before billboard projection. */
void ship_game_race_view_tail(ShipGame *game, int32_t index)
{
    ShipGameRace *race = &game->race;
    const bool capture = ship_game_capturing(game);
    const Racer *racer = &race_racers[index];
    const Ship *viewed = &race_ships[racer->ship_index];
    /* In retail the first queued route marker resolves the driving
     * camera's transform. Preserve that cache transition even with no
     * queue, or a spectator looking at a different section. */
    if (ship_route_markers_enabled(game->entry.checkpoints_enabled, race_phase)) {
        for (unsigned slot = 0; slot < race->route_marker_count; ++slot) {
            const Section *section = race->route_markers[slot].section;
            if (!ship_route_marker_visible(racer->local_view_slot, race->visibility.frame, section->visibility_stamp))
                continue;
            ship_scene_resolve_transform(&game->view_gte, (TransformObject *)(void *)racer->camera->object);
            break;
        }
    }
    if (capture) SHIP_EMIT(game, "markers", race_targets_draw(game, racer, viewed, index));
    const ShipEventContext dispatch = race_event_context(game, (uint16_t)race->animations.texture_base);
    ShipEventFrame frame = race_event_frame(game, index, &dispatch);
    frame.frame = race->visibility.frame;
    ShipEventPose pose = {0};
    while (ship_event_scene_next(&race->events, &race->animations, &frame, &pose)) {
        if (capture)
            SHIP_EMIT(game, "event model",
                ship_event_model(&game->host->game_renderer, &race->visual->model_queue, &frame, &pose));
    }
    if (pose.result != SHIP_EVENT_OK) {
        fprintf(stderr, "[G] event divisor BREAK 7 in scene dispatch: 800e7428\n");
        abort();
    }
    if (capture && !game->race_menu.hide_hud && (viewed->flags & 0x40) && race->wrecks[index] == -1)
        SHIP_EMIT(game, "indicators", race_ship_indicators(game));
    if (race->effects_update.lightning) {
        CVECTOR corners[4];
        ship_effect_lightning(&cosmetic_random, (CVECTOR){128, 128, 128, 0}, corners);
        if (capture)
            SHIP_EMIT(game, "lightning",
                ship_effect_screen_shade(&game->host->renderer, race_active_racer->drawenv_page_0->draw, corners));
    }
}

static void race_background(const ShipGame *game, const ViewCamera *camera)
{
    const ShipGameRace *race = &game->race;
    ship_game_render_models(&game->host->game_renderer, &race->visual->model_queue);
    if (race->effects_update.lightning) return;
    if (game->entry.track_id >= 9 && game->entry.track_id <= 12) {
        ship_frame_color(&game->host->frame, scene_clear_red, scene_clear_green, scene_clear_blue);
        return;
    }
    uint32_t covered = camera->section->flags & 0xc0;
    if (covered != 0 && covered != 0xc0) {
        const Circuit *circuit = &race->circuit.circuit;
        const TrackFace *face = &circuit->faces[camera->section->face];
        while (!(face->flags & 1)) ++face;
        const TrackPoint *a = &circuit->points[face->point[0]];
        const TrackPoint *b = &circuit->points[face->point[1]];
        const int16_t dx = (uint16_t)a->vx - (uint16_t)b->vx;
        const int16_t dz = (uint16_t)a->vz - (uint16_t)b->vz;
        const int32_t angle = ship_angle_fold(camera->rot[0] - ratan2(dx, dz));
        covered = camera->section->flags & ((uint32_t)(angle + 1024) < 2048 ? 0x40 : 0x80);
    }
    if (covered) {
        ship_frame_color(&game->host->frame, 0, 0, 0);
    } else {
        ShipOrderingTag *ordering = game->host->renderer.ot;
        /* Retail inserts at byte offset 0x10c4 of the 32-bit OT. */
        game->host->renderer.ot = ordering + 0x431;
        if (ship_scene_on && game->host->frame.skip_scene_draw && !ship_scene_check_projection())
            game->host->renderer.defer_sky = &game->host->frame.buffers[game->host->frame.index].sky;
        ship_scene_submit(&game->host->renderer, &scene_grid_primitives[game->host->frame.index],
            (const TransformObject *)(const void *)camera->object->rotation, camera->rot,
            game->host->game_renderer.aspect, game->host->game_renderer.distance);
        if (ship_scene_classic) ship_scene_classic_mark_sky(game->host->renderer.ot);
        game->host->renderer.defer_sky = NULL;
        game->host->renderer.ot = ordering;
        /* Bind the shared scene routine's actual clear-color result
         * to the executable's typed frame owner. */
        ship_frame_color(&game->host->frame, frame_clear_red, frame_clear_green, frame_clear_blue);
    }
}

/* 801415f4..800eea44: finish the actual billboard/model batches, then
 * choose the directional roof/sky background before submitting this view. */
void ship_game_race_view_flush(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ShipBillboards *billboards = &race->billboards;
    ViewCamera *camera = race->visual ? race->visual->eye : NULL;
    const bool capture = ship_game_capturing(game);
    if (capture) {
        billboards->stamp = game->host->game_renderer.frame;
        billboards->watch = game->host->game_renderer.watch;
        billboards->aspect = game->host->game_renderer.aspect;
        billboards->screen = game->host->game_renderer.screen;
        billboards->distance = game->host->game_renderer.distance;
        SHIP_EMIT(game, "billboards", ship_billboards_submit(&game->host->renderer, billboards, camera));
    }
    if (race_countdown_running()) ship_billboards_advance(&game->gte, billboards);
    if (capture) SHIP_EMIT(game, "background", race_background(game, camera));
}

void ship_game_race_view_submit(ShipGame *game, int32_t index)
{
    if (ship_game_capturing(game)) SHIP_EMIT(game, "submit", ship_frame_draw(&game->host->presentation, index));
    game->race.first_view = 0;
}

/* The driving cameras are the listeners, even in spectator mode. */
void ship_game_race_listeners(ShipGame *game)
{
    const unsigned count = race_split_screen ? 2 : 1;
    for (unsigned i = 0; i < count; ++i) {
        const Racer *racer = &race_racers[i ? race_secondary_racer_index : race_primary_racer_index];
        const ViewObject *camera = racer->camera->object;
        ShipSoundTracking *tracking = &game->sound_geometry.tracking[i];
        tracking->changed = 0;
        tracking->previous_handler = racer->f39c;
        tracking->previous_position[0] = camera->x;
        tracking->previous_position[1] = camera->y;
        tracking->previous_position[2] = camera->z;
    }
}

bool ship_game_race_frame_end(ShipGame *game)
{
    ship_game_race_listeners(game);
    ship_frame_audio(&game->sound, &race_countdown_state);
    game->race.event_page ^= 1;
    if (ship_game_capturing(game))
        ship_frame_flip(&game->host->presentation, &game->host->resources.loading, game->fixed_race);
    if (game->race.exit_pending && race_countdown_state.run_on == 0) return true;
    if (race_countdown_state.run_on) --race_countdown_state.run_on;
    return false;
}

/* One authored visit per local racer, in grid order. A capture consumes
 * transient values here before the next view advances them. */
bool ship_game_race_complete(ShipGame *game, bool skip_scene, void (*before_submit)(unsigned), unsigned update)
{
    ShipGameRace *race = &game->race;
    const bool capture = ship_game_capturing(game);
    bool first = true;
    if (capture) {
        /* Mark the picture, not the current halt value observed a field
         * later. A pause action can change halt while building its menu. */
        game->host->frame.pause_menu = race_countdown_state.halt == 1 && race_countdown_state.run_on == 0 &&
                                race_countdown_state.countdown_phase == 0;
        game->host->frame.fast_menu = game->host->frame.pause_menu &&
                               (game->port_settings.values.flags & LINK_SETTINGS_FAST_MENU);
        race->visual->director = SHIP_SCENE_AVAILABLE && game->race_menu.director;
        if (SHIP_SCENE_AVAILABLE && race->visual->director)
            SHIP_EMIT(game, "spectator",
                ship_game_watch_prepare(game));
    }
    for (int32_t i = 0; i < race_racer_count; ++i) {
        if (race_racers[i].local_view_slot == 0) continue;
        if (capture) SHIP_EMIT(game, "begin view", ship_game_race_view_begin(game));
        ship_game_race_view_prepare(game, i);
#ifndef SHIP_PSX
        if (capture) {
            /* Exhaust brightness reads the preceding raster page. Observation
             * must not change which pages are produced. */
            const bool glow_view = game->race.playback_mode == 2 || game->race_menu.director ||
                                   (race_active_racer->destroyed && !race_split_screen);
            game->host->frame.skip_scene_draw = skip_scene && !glow_view;
            game->host->renderer.scratch_only = ship_scene_on && game->host->frame.skip_scene_draw &&
                                         !game->host->frame.legacy_checkpoints;
            ship_scene_classic_live = ship_scene_classic && !game->host->frame.classic_pal &&
                                      game->race.effects_update.step.count > 1;
        }
#endif
        const bool driving_view = capture && !race->visual->director;
        SHIP_EMIT(game, "world",
            ship_game_visit_world(&race->circuit, &race->visibility, race_racers[i].camera,
                                  driving_view ? &ship_game_render_world : NULL, driving_view ? &game->host->game_renderer : NULL);
            if (capture && race->visual->director)
                ship_game_visit_watch_world(&race->circuit, &race->visual->watch_visibility, race->visual->eye,
                                            &ship_game_render_world, &game->host->game_renderer);
        );
        ship_game_race_view_hud(game, i);
        const ShipEnginePair engines = ship_game_race_view_ships(game, i);
        ship_game_race_engine_sound(game, i, engines);
        if (capture) SHIP_EMIT(game, "shadows", ship_game_race_view_shadows(game));
        ship_game_race_view_trails_update(game, i, first);
        ship_game_race_view_controller(game, i);
        ship_game_race_view_birds(game);
        if (capture) {
            SHIP_EMIT(game, "outputs",
                ship_output_render(&game->race.outputs, &game->race.visual->effects, race->visual->eye,
                               race_active_racer, game->host->game_renderer.frame, game->host->game_renderer.watch));
        }
        ship_game_race_view_droid(game);
        ship_game_race_view_notifies(game);
        ship_game_race_view_effects(game);
        ship_game_race_view_trails(game);
        ship_game_race_view_tail(game, i);
        ship_game_race_view_flush(game);
        if (capture) {
#ifndef SHIP_PSX
            ship_scene_classic_live = false;
#endif
            if (first && before_submit) before_submit(update);
        }
        ship_game_race_view_submit(game, i);
        if (capture) game->host->renderer.scratch_only = false;
        first = false;
    }
    const bool restart = ship_game_race_frame_end(game);
    if (capture) {
        game->host->frame.pause_menu = false;
        game->host->frame.fast_menu = false;
    }
    return restart;
}
