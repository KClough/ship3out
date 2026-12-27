#define _GNU_SOURCE
#ifdef SHIP_MUSIC_PANEL
#include "../rgds_panel.h"
#endif
#include "capture.h"
#include "overlays.h"
#include "profile.h"
#include "receive.h"
#include "stages.h"
#include "thread.h"
#include "window.h"
#include "wipe/log.h"
#include <stdio.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

bool host_draw(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

redraw:;
    const uint64_t draw_start = timing->pipeline && turn->paced ? SDL_GetTicksNS() : 0;
    int ow, oh;
    SDL_GetRenderOutputSize(display->renderer, &ow, &oh);
    if (display->changing_bank) {
        if (!display->frozen && !scene_matches(&display->r_scene, &turn->sim->last, turn->use_r)) return true;
        if (display->requested_r == turn->use_r) display->changing_bank = false;
    }
    /* Only a single, unobscured race picture can stand in for the whole
     * window. Keep a heartbeat for diagnostics and don't busy-loop when
     * an uncapped renderer relies on Present for pacing. */
    const LinkFrame *visible = &turn->sim->last;
    bool race_window =
        host->topology.solo_game && visible->phase == PHASE_RACE && !visible->loading && !visible->halt &&
        !visible->rgb24 && !visible->menu_view && !visible->menu_glyphs &&
        visible->screen_offset[0] == turn->previous_offset[0] &&
        visible->screen_offset[1] == turn->previous_offset[1] && !turn->menu_picture && !turn->menu_changed &&
        !host->paused && !turn->force_present && !host->cli.range_count && host->osd_mode != OSD_CURRENT &&
        (!turn->paced || turn->present_period) &&
        (!turn->use_r || (display->r_scene.field.serial && !(display->r_scene.field.head.flags & SCENE_FIELD_UI)));
#ifdef SHIP_TOUCH_PAD
    bool flex_moving = false;
    const float flex_height = flex_game_height(oh, &flex_moving);
    if (!turn->replay.playing || flex_top(oh) || flex_moving) race_window = false;
#endif
    const bool defer_clear = !diag->pattern && !display->announce_switch && !display->renderer_notice && race_window &&
                             diag->last_race_present && diag->presented_osd == host->osd_mode &&
                             SDL_GetTicksNS() - diag->last_race_present < 100 * SDL_NS_PER_MS;
    if (!defer_clear) {
        SDL_SetRenderDrawColor(display->renderer, 0, 0, 0, 255);
        SDL_RenderClear(display->renderer);
    }
    const int cell_count = (int)host->cfg.view.cell_count;
    const bool responsive = host->topology.solo_game && host->cfg.view.cells[0].r;
    const AspectMode aspect = cell_count > 1 ? ASPECT_4_3
                              : responsive   ? host->r_profile->aspect
                                             : host->classic->aspect;
    SDL_FRect panes[VIEW_CELLS_MAX], cells[VIEW_CELLS_MAX];
    bool shown[VIEW_CELLS_MAX] = {false};
    bool fresh[VIEW_CELLS_MAX] = {false};
    bool r_drawn = false;
    classic_menu.picture = remastered_menu.picture = NULL;
    const uint32_t previous_menu_view = controls->menu_touch.picture.view;
    controls->menu_touch.picture.view = 0;
    for (int c = 0; c < cell_count; c++) shown[c] = display->focus < 0 || display->focus == c;
    display->classic_picture = NULL;
    const bool showing_frozen =
        display->frozen && !!(display->frozen->field.head.flags & SCENE_FIELD_CLASSIC) != turn->use_r;
    const DecodedScene *picture_scene = showing_frozen ? display->frozen : &display->r_scene;
    double blend = 1;
    if (turn->independent && !showing_frozen) {
        display->r_sample.hud_clock_ms = 0;
        const bool paced_blend = turn->paced && timing->r_fps != R_FPS_PAL && display->r_scene.span_ns;
        display->r_sample.road_paced = paced_blend;
        if (paced_blend) {
            /* Non-player state still interpolates between PAL checkpoints. */
            const uint64_t elapsed =
                turn->blend_ns > display->r_scene.sample_ns ? turn->blend_ns - display->r_scene.sample_ns : 0;
            if (elapsed < display->r_scene.span_ns) blend = (double)elapsed / display->r_scene.span_ns;
            if (turn->race_steps == 1)
                display->r_sample.hud_clock_ms = SDL_min(SCENE_HUD_TICK_MS - 1, (uint32_t)(blend * SCENE_HUD_TICK_MS));
        }
        /* PAL 2X-8X: state captured once per PAL update (cameras without
         * live motion, resolved models, scenery) follows the published
         * substep, from the previous PAL scene to this one, also when
         * stepping or unpaced. Paced, the clock picks within the substep. */
        if (display->r_scene.motion.steps > 1 && display->r_scene.previous) {
            const double low = (double)display->r_scene.motion.phase / display->r_scene.motion.steps;
            const double high = (display->r_scene.motion.phase + 1.0) / display->r_scene.motion.steps;
            blend = paced_blend ? SDL_clamp(blend, low, high) : low;
        }
    }
    for (int c = 0; c < cell_count && host->running; c++) {
        if (!shown[c]) continue;
        SDL_FRect cell = display->focus >= 0
                             ? (SDL_FRect){0, 0, (float)ow, (float)oh}
                             : (SDL_FRect){c * (float)ow / cell_count, 0, (float)ow / cell_count, (float)oh};
#ifdef SHIP_TOUCH_PAD
        if ((display->focus >= 0 || cell_count == 1) && flex_height < oh) cell.h = flex_height;
#endif
        panes[c] = cell;
        Machine *m = &host->machines[host->cfg.view.cells[c].machine];
        if (!host->cfg.view.cells[c].r) {
            const bool replay = c == display->classic_cell;
            if (replay && host->topology.dual_scene) m = display->classic_output;
            const DecodedScene *page_scene = host->topology.dual_scene ? display->classic_scene : picture_scene;
            const bool classic_scene_ready = replay && (page_scene->field.head.flags & SCENE_FIELD_CLASSIC);
            if (classic_scene_ready) {
                if (!host->topology.solo_game && !host->topology.dual_scene) {
                    display->classic_output->last = m->last;
                    m = display->classic_output;
                }
                /* Keep comparison and display on the same PAL glow history,
                 * even when the window interpolates between endpoints. */
                const bool pal = host->classic->fps == R_FPS_PAL;
                if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_COMPOSE, turn->perf_mark);
                if (!render_classic(&display->classic_cache, m, page_scene, pal ? 1 : blend, diag->check_classic || pal,
                                    host->classic->color, turn->classic_raster, turn->classic_limit)) {
                    log_printf(stderr, LOG_DIFFERENCE, "[C] cannot present Classic scene %u at frame %u (%ux%u)\n",
                               page_scene->held, m->last.frame, m->last.width, m->last.height);
                    host->failed = true;
                    host->running = false;
                    break;
                }
                if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_RENDER, turn->perf_mark);
            } else if (replay) {
                display->classic_cache.serial = 0;
            }
            if (replay) {
                display->classic_picture = m;
                if (turn->capture_frame && !write_shot(diag->shot_dir, m, "c")) diag->shot_failed = true;
                if (classic_scene_ready && turn->sparse_classic) continue;
            }
            /* The race draws into the other page until PutDispEnv. Outside
             * that path (notably the startup logo), VRAM can change in place. */
            const LinkFrame *f = &m->last;
            const uint32_t page = !classic_scene_ready && m->kind == MACHINE_G && f->phase == PHASE_RACE &&
                                          !f->loading && !f->rgb24 && f->display_serial != UINT32_MAX
                                      ? f->display_serial
                                      : 0;
            const bool upload = classic_scene_ready ? display->classic_cache.dirty : !page || page != m->tex_display;
            const AspectMode framing = aspect == ASPECT_OFF ? ASPECT_4_3 : aspect;
            cells[c] = fit(cell, framing);
            if (defer_clear) {
                if (!upload) return true;
                SDL_SetRenderDrawColor(display->renderer, 0, 0, 0, 255);
                SDL_RenderClear(display->renderer);
            }
            if (draw(display->renderer, m, cells[c], framing,
                     host->topology.solo_game && !turn->replay.playing && !player->record_legacy
                         ? &controls->menu_touch.picture
                         : NULL,
                     upload, page)) {
                fresh[c] = classic_scene_ready ? display->classic_cache.dirty : f->display_serial != diag->displayed[c];
                diag->displayed[c] = f->display_serial;
                if (classic_scene_ready) display->classic_cache.dirty = false;
            } else if (classic_scene_ready) {
                log_printf(stderr, LOG_DIFFERENCE, "[C] cannot display Classic picture: %s\n", SDL_GetError());
                host->failed = true;
                host->running = false;
            }
            continue;
        }
        m = display->scene_source;
        const bool scene = picture_scene->field.serial != 0;
        const bool menu = scene && (picture_scene->field.head.flags & SCENE_FIELD_UI);
        const bool video = !scene && m->last.video;
        const bool world = scene && !menu;
        const SDL_FRect viewport = fit(cell, aspect);
        const AspectMode still_aspect =
            responsive && video && (aspect == ASPECT_16_9 || (aspect == ASPECT_OFF && cell.w * 9 >= cell.h * 16))
                ? ASPECT_16_9
                : ASPECT_4_3;
        const SDL_FRect at = world ? viewport : fit(viewport, still_aspect);
        cells[c] = (SDL_FRect){SDL_floorf(at.x), SDL_floorf(at.y), (float)(int)at.w, (float)(int)at.h};
        if (cells[c].w < 1 || cells[c].h < 1) continue;
        if (responsive && menu && at.w < viewport.w) {
            const uint8_t *rgb = picture_scene->views[0].view.clear;
            SDL_SetRenderDrawColor(display->renderer, rgb[0], rgb[1], rgb[2], 255);
            SDL_RenderFillRect(display->renderer, &viewport);
        }
        /* The R cell is already black until a picture is submitted. */
        if (!scene && !video) {
            diag->r_drawn_frame = 0;
            continue;
        }
        /* Relative to retail 4:3 framing, change horizontal FOV only. */
        const float horizontal = responsive && world ? (4 * cells[c].h) / (3 * cells[c].w) : 1;
        const uint64_t r_start = SDL_GetTicksNS();
        if (turn->profiling) {
            osd_add(&host->osd, PERF_COMPOSE, r_start - turn->perf_mark);
            turn->perf_mark = r_start;
        }
        int w = SDL_min((int)cells[c].w, display->r_texture_limit);
        int h = SDL_min((int)cells[c].h, display->r_texture_limit), factor = 1;
        const int source_w = (int)m->last.width, source_h = (int)m->last.height;
        SDL_FRect source;
        const bool cropped = video && movie_crop(&m->last, still_aspect, &source);
        if (world && source_w && source_h && (host->r_profile->resolution || host->r_profile->box)) {
            const int box_w = host->r_profile->box ? r_grid_width(source_w, horizontal, display->r_texture_limit) : 0;
            const int box_limit =
                box_w ? r_box_limit(box_w, source_h, display->r_texture_limit, display->gpu != NULL) : 0;
            if (host->r_profile->box && host->r_profile->box <= (unsigned)box_limit / 2) {
                const unsigned output = host->r_profile->box;
                unsigned raster = host->r_profile->resolution;
                if (!raster) {
                    raster = SDL_max((w + box_w - 1) / box_w, (h + source_h - 1) / source_h);
                    raster = (raster + output - 1) / output * output;
                }
                factor = (int)(r_box_raster(raster, output, box_limit) / output);
                w = box_w * (int)output;
                h = source_h * (int)output;
                display->box_unavailable = false;
            } else {
                if (host->r_profile->box && !display->box_unavailable)
                    log_printf(stderr, LOG_WARNING,
                               "[R] Cannot downsample to %ux: needs at least %ux raster, GPU fits %dx\n",
                               host->r_profile->box, 2 * host->r_profile->box, box_limit);
                display->box_unavailable = host->r_profile->box != 0;
                if (host->r_profile->resolution) {
                    const int base_w = r_grid_width(512, horizontal, display->r_texture_limit), base_h = 384;
                    const unsigned limit = r_raster_limit(base_w, base_h, display->r_texture_limit);
                    const unsigned raster = SDL_min(host->r_profile->resolution, limit);
                    if (raster < host->r_profile->resolution &&
                        display->r_clamped_request != host->r_profile->resolution)
                        log_printf(stderr, LOG_DIFFERENCE, "[R] %ux raster limited to %ux by GPU texture size\n",
                                   host->r_profile->resolution, limit);
                    display->r_clamped_request = raster < host->r_profile->resolution ? host->r_profile->resolution : 0;
                    w = base_w * (int)raster;
                    h = base_h * (int)raster;
                }
            }
        }
        display->r_sample.blend = blend;
        SDL_Texture *picture =
            scene ? r_gpu_draw(display->r_gpu, picture_scene, display->r_sample, w, h, factor, display->r_texture_limit,
                               host->r_profile->color, source_w, source_h, horizontal)
                  : r_gpu_video(display->r_gpu, m->video_version, m->video, source_w, source_h, m->video_pitch);
        diag->r_draw_ns += SDL_GetTicksNS() - r_start;
        if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_RENDER, turn->perf_mark);
        if (turn->profiling) {
            const RProfile *p = r_gpu_profile(display->r_gpu);
            for (unsigned stage = 0; stage < R_CPU_STAGES; ++stage)
                osd_add(&host->osd, PERF_R + stage, (uint64_t)(p->cpu_ms[stage] * 1e6));
            osd_add(&host->osd, PERF_R + R_CPU_STAGES, (uint64_t)(p->cpu_total_ms * 1e6));
            if (p->gpu_state == R_GPU_READY && p->gpu_frame != diag->profiled_gpu_frame) {
                diag->profiled_gpu_frame = p->gpu_frame;
                for (unsigned stage = 0; stage < R_GPU_STAGES; ++stage)
                    osd_sample(&host->osd, PERF_GPU + stage, (uint64_t)(p->gpu_ms[stage] * 1e6));
                osd_sample(&host->osd, PERF_GPU + R_GPU_STAGES, (uint64_t)(p->gpu_total_ms * 1e6));
            }
        }
        if (!picture) {
            log_printf(stderr, LOG_DIFFERENCE, "[R] cannot draw: %s\n", SDL_GetError());
            host->running = false;
            host->failed = true;
            continue;
        }
        if (defer_clear) {
            if (r_gpu_profile(display->r_gpu)->cache_reused) return true;
            SDL_SetRenderDrawColor(display->renderer, 0, 0, 0, 255);
            SDL_RenderClear(display->renderer);
        }
        diag->r_drawn_frame = m->last.frame;
        r_drawn |= render_picture(display->renderer, picture, cropped ? &source : NULL, cells[c], cells[c], &m->last,
                                  responsive && world);
        fresh[c] = r_drawn && !r_gpu_profile(display->r_gpu)->cache_reused;
        if (scene && (m->last.menu_glyphs || m->last.menu_view)) {
            SDL_FRect layout = responsive && world ? fit(cells[c], ASPECT_4_3) : cells[c];
            layout.x += SDL_clamp(m->last.screen_offset[0], -16, 16) *
                        (responsive && world ? 4 * cells[c].h / 3 : cells[c].w) / source_w;
            layout.y += SDL_clamp(m->last.screen_offset[1], -16, 16) * cells[c].h / source_h;
            menu_ink_draw(&remastered_menu, display->renderer, picture, cells[c], layout, &m->last, m->menu);
            if (host->topology.solo_game && !turn->replay.playing && !player->record_legacy)
                menu_touch_picture(&controls->menu_touch.picture, cells[c], layout, &m->last, m->menu);
        }
        if (!turn->overlapping && turn->advance && !turn->race_sample && host->machines[display->r_machine].asked &&
            m->last.frame != diag->r_shot_frame && in_frames(host->cli.ranges, host->cli.range_count, m->last.frame)) {
            diag->r_shot_frame = m->last.frame;
            if (!write_r_shot(display->r_gpu, diag->shot_dir, m->last.frame)) diag->shot_failed = true;
        }
    }
    host_overlays(host, turn, cell_count, panes, cells, shown, r_drawn);
    if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_COMPOSE, turn->perf_mark);
#ifdef __ANDROID__
    const uint64_t present_start = SDL_GetTicksNS();
#endif
    const bool presented = SDL_RenderPresent(display->renderer);
    if (presented) display->announce_switch = false;
#ifdef SHIP_MUSIC_PANEL
    rgds_panel_frame(host->machines[REF].last.rgb24);
#endif
    diag->last_race_present = 0;
#ifdef __ANDROID__
    timing->hint_wait += SDL_GetTicksNS() - present_start;
#endif
    if (!presented) controls->menu_touch.picture.view = 0;
    if (controls->menu_touch.picture.view != previous_menu_view) {
        controls->menu_touch.pressed = 0;
        controls->menu_touch.wheel = 0;
    }
    if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_PRESENT, turn->perf_mark);
    if (presented) {
        const uint64_t now = SDL_GetTicksNS();
        if (draw_start && !turn->menu_picture) {
            /* Smooth isolated stalls and never take input more than
             * one field early, even after a blocked swapchain. */
            const uint64_t cost = SDL_min(now - draw_start, timing->field_period);
            timing->draw_cost_ns = timing->draw_cost_ns ? (3 * timing->draw_cost_ns + cost) / 4 : cost;
        }
        if (race_window) diag->last_race_present = now;
        diag->presented_osd = host->osd_mode;
        if (host->topology.check_mirror) ++diag->mirror_presents;
        for (int c = 0; c < cell_count; ++c)
            if (fresh[c]) rate_push(&diag->pictures[c], now);
        if (diag->perf.file)
            diag->perf.overlap =
                turn->overlapping && (!timing->ticket.due_ns || SDL_GetAtomicInt(&turn->sim->thread->started));
        if (diag->perf.file && !perf_capture_sample(&diag->perf, &host->osd, now, turn->present_period,
                                                    &turn->sim->last, diag->perf_replies, turn->race_steps, turn->fast,
                                                    timing->r_vsync, r_drawn ? r_gpu_profile(display->r_gpu) : NULL)) {
            log_printf(stderr, LOG_DIFFERENCE, "performance capture stopped: %s\n", SDL_GetError());
            host->running = false;
            host->failed = true;
        }
        osd_present(&host->osd, now);
        /* If a draw finished sooner than expected, interpolate again
         * instead of parking an uncapped renderer until the deadline. */
        if (turn->overlapping && host->running && now < turn->sample_ns && timing->r_fps == R_FPS_UNCAPPED &&
            !turn->present_period && !timing->r_vsync &&
            (!turn->use_r || !r_gpu_profile(display->r_gpu)->cache_reused)) {
            turn->blend_ns = now;
            goto redraw;
        }
    }
    if (turn->draws > 1 && presented && host->running) {
        /* Repeat from the same decoded scene, once with a cold consumer.
         * Do not advance the worker, sample a pad or replay a field. */
        if (turn->use_classic && display->classic_cache.renderer) {
            display->classic_cache.serial = 0;
            if (!diag->recreated) {
                classic_present_free(display->classic_cache.renderer);
                display->classic_cache.renderer = NULL;
                diag->recreated = true;
            }
        } else if (turn->use_r && r_drawn && !diag->recreated) {
            r_gpu_destroy(display->r_gpu);
            display->r_gpu = r_gpu_create(display->renderer, &display->r_texture_limit);
            if (!display->r_gpu) {
                log_printf(stderr, LOG_DIFFERENCE, "[R] cannot recreate renderer: %s\n", SDL_GetError());
                host->failed = true;
                return false;
            }
            diag->recreated = true;
        }
        --turn->draws;
        ++diag->repeated;
        goto redraw;
    }
#ifdef __EMSCRIPTEN__
    /* Let the browser present and dispatch input even when simulation is paused. */
    emscripten_sleep(0);
#endif
    return true;
}
