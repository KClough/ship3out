#define _GNU_SOURCE
#include "harness.h"
#include "receive.h"
#include "stages.h"
#include "window.h"
#include "wipe/log.h"
#include <stdio.h>

TurnResult host_select_view(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    turn->profiling = diag->audit || diag->perf.file || host->osd_mode == OSD_FULL;
    turn->switchable = host->topology.solo_game && display->r_gpu;
    turn->classic_distance =
        host->classic->draw_distance == SCENE_DRAW_ALL ? SCENE_DRAW_CLASSIC_FULL : SCENE_DRAW_CLASSIC;

    if (turn->switchable && host->cfg.view.cells[0].r != display->requested_r) {
        Machine *m = &host->machines[REF];
        const bool live_ready =
            display->frozen ? !!(display->frozen->field.head.flags & SCENE_FIELD_CLASSIC) == display->requested_r
                            : scene_matches(&display->r_scene, &m->last, display->requested_r);
        if (host->paused && !display->announce_switch && !live_ready && !display->frozen &&
            display->r_scene.field.serial) {
            if (!frozen_picture(m, &display->r_scene,
                                display->requested_r ? host->r_profile->draw_distance : turn->classic_distance,
                                &display->frozen)) {
                log_printf(stderr, LOG_DIFFERENCE, "[G] cannot rebuild paused picture\n");
                host->failed = true;
                return TURN_STOP;
            }
            if (!display->frozen) {
                /* A track unload can outlive its last displayed picture. */
                display->requested_r = host->cfg.view.cells[0].r;
                display->save_presentation = false;
                return TURN_SKIP;
            }
        }
        const bool ready = live_ready || (host->paused && display->frozen);
        /* Classic measures nozzle visibility in its preceding page. Use
         * the first real Classic update for that page, never a catch-up
         * loop over missed frames. Leave the old picture on screen. */
        const bool needs_glow = ready && !host->paused && !display->requested_r && !m->last.video &&
                                display->r_scene.view_count && display->r_scene.views[0].classic.glow_count;
        if (needs_glow && !display->glow_seed && !display->announce_switch) {
            if (!render_classic(&display->classic_cache, m, &display->r_scene, 1, host->classic->fps == R_FPS_PAL,
                                host->classic->color, 1, display->r_texture_limit)) {
                log_printf(stderr, LOG_DIFFERENCE, "[C] cannot prepare Classic glow history\n");
                host->failed = true;
                return TURN_STOP;
            }
            display->glow_seed = display->r_scene.field.serial;
        }
        if (ready && !display->announce_switch &&
            (!needs_glow || display->r_scene.field.serial != display->glow_seed)) {
            if (display->renderer_notice) display->renderer_notice = SDL_GetTicks();
            display->changing_bank = false;
            host->cfg.view.cells[0] = (ViewCell){.r = display->requested_r, .classic = !display->requested_r};
            display->classic_cell = display->requested_r ? -1 : 0;
            display->classic_picture = NULL;
            host->profile = &host->cfg.video[timing_profile(&host->cfg.view)];
            set_window_title(display->window, host->machines, &host->cfg.view, display->focus);
            timing->next_present_ns = timing->event_ns = 0;
            display->r_scene.sample_ns = display->r_scene.span_ns = 0;
            diag->last_race_present = 0;
            timing->draw_cost_ns = 0;
            diag->r_drawn_frame = 0;
            m->frames.n = 0;
            diag->pictures[0].n = 0;
            m->tex_display = 0;
            if (display->save_presentation) config_save(&host->cfg);
            display->save_presentation = false;
        }
    } else {
        display->glow_seed = 0;
    }
    turn->use_r = display->r_gpu && (!host->topology.solo_game || host->cfg.view.cells[0].r);
    turn->use_classic = display->classic_cell >= 0;
    turn->independent = turn->use_r || turn->use_classic;
    const int resolution_step = turn->hotkey[LINK_HOTKEY_RESOLUTION_UP] - turn->hotkey[LINK_HOTKEY_RESOLUTION_DOWN];
    if (turn->use_classic && resolution_step && (!turn->use_r || display->focus == display->classic_cell)) {
        const unsigned scale = classic_step_resolution(host->classic->resolution, resolution_step);
        if (scale != classic_scale(host->classic->resolution)) {
            host->classic->resolution = scale;
            config_remember_custom(&host->cfg, TIMING_C);
            if (!host->cli.replay && !host->cli.record) config_save(&host->cfg);
        }
    } else if (turn->use_r && (turn->hotkey[LINK_HOTKEY_BOX] || resolution_step)) {
        SDL_FRect viewport = {0};
        const unsigned limit =
            r_view_box_limit(display->renderer, host->r_profile->aspect, display->race_source_w, display->race_source_h,
                             display->r_texture_limit, display->gpu != NULL, &viewport);
        if (turn->hotkey[LINK_HOTKEY_BOX]) {
            host->r_profile->box = r_next_box(host->r_profile->box, limit);
            if (host->r_profile->box && host->r_profile->resolution)
                host->r_profile->resolution = r_box_raster(host->r_profile->resolution, host->r_profile->box, limit);
        }
        if (resolution_step && viewport.h > 0) {
            const float horizontal = 4 * viewport.h / (3 * viewport.w);
            const int grid =
                r_grid_width(host->r_profile->box ? display->race_source_w : 512, horizontal, display->r_texture_limit);
            const int height = host->r_profile->box ? display->race_source_h : 384;
            const unsigned max =
                host->r_profile->box ? limit : (unsigned)r_raster_limit(grid, height, display->r_texture_limit);
            const unsigned automatic =
                SDL_max(((int)viewport.w + grid - 1) / grid, ((int)viewport.h + height - 1) / height);
            host->r_profile->resolution =
                r_hotkey_resolution(host->r_profile->resolution, host->r_profile->box, max, automatic, resolution_step);
        }
        config_remember_custom(&host->cfg, TIMING_R);
        if (!host->cli.replay && !host->cli.record) config_save(&host->cfg);
    }
    turn->scene_capture = turn->independent || turn->switchable || display->r_traced;
    if (display->r_gpu) r_gpu_profile_enable(display->r_gpu, turn->profiling && turn->use_r);
    if (host->dev->on && !player->timeline.seek) /* dev: */
        dev_turn(host->dev, host->machines, host->topology.count, player->recording, diag->semantic, &host->cfg.view,
                 display->classic_picture, /* dev: */
                 &diag->semantic_any, diag->shot_dir, turn->use_r ? display->r_gpu : NULL,
                 diag->r_drawn_frame, /* dev: */
                 diag->different, turn->switchable ? &display->requested_r : NULL, &host->paused, &host->step,
                 &host->running); /* dev: */
    return host->running ? TURN_PROCEED : TURN_STOP;
}
