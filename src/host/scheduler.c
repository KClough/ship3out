#define _GNU_SOURCE
#include "platform.h"
#include "profile.h"
#include "stages.h"
#include "window.h"
#include <limits.h>
#include <stdio.h>
#ifdef __ANDROID__
#include "../android/perf_hint.h"
#endif
#ifdef __EMSCRIPTEN__
#include "../web/window.h"
#include <emscripten.h>
#endif

void host_schedule(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    /* Live solo play: no field-indexed demo to keep on stock PAL. */
    turn->live_solo = host->topology.solo_game && !turn->replay.playing && !player->record_legacy;
    /* Live decoupled play: G's detached race beside the others' PAL fields. */
    turn->live_decoupled =
        host->cli.decoupled && host->topology.sim_machine >= 0 && !turn->replay.playing && !host->cli.record;
    turn->live_solo_r = turn->live_solo && turn->use_r && display->requested_r;
    /* A native recording's settings hold the rate each request went with;
     * its last word paces the window, and each request takes its own. */
    turn->replay_rate = turn->replay.playing && (player->exact_playback || player->watched);
    turn->race_steps =
        turn->live_solo && player->timeline.rate >= 0 ? (unsigned)player->timeline.rate
        : turn->live_solo || turn->live_decoupled
            ? (player->manual_native ? player->recording_steps : host->profile->steps)
        : turn->replay_rate && host->topology.sim_machine >= 0
            ? (host->machines[host->topology.sim_machine].cursor.settings.flags & LINK_SETTINGS_SIM_MASK) >>
                  LINK_SETTINGS_SIM_SHIFT
            : 0;

    /* A detached race runs on G's own deadlines in either presentation. */
    turn->paced = (turn->independent || turn->race_steps) && !turn->fast;
    turn->race_sync = turn->independent && !turn->fast && host->profile->vsync;
    if (turn->paced != timing->r_paced || timing->r_fps != host->profile->fps) {
        /* Changes to the presentation clock never rebase the PAL clock. */
        timing->next_present_ns = 0;
        timing->ticket.ready = false;
        timing->draw_cost_ns = 0;
        timing->r_fps = host->profile->fps;
    }
    if (turn->paced != timing->r_paced) {
        timing->r_paced = turn->paced;
        display->r_scene.sample_ns = display->r_scene.span_ns = 0;
        timing->next_frame_ns = SDL_GetTicksNS();
        timing->event_ns = 0;
    }
    turn->turn_ns = turn->paced ? SDL_GetTicksNS() : 0;
    if (!host->paused) controls->keyboard_steps = 0;
    turn->keyboard_step = controls->keyboard_steps != 0;
    turn->force_present = host->step || turn->keyboard_step;
    const bool hiding = demo_frame_hidden(turn->replay.playback, turn->ref->entered, turn->replay.last);
    turn->dragging = player->director.down == TR_SEEK;
    if (host->paused || turn->dragging || turn->force_present || hiding || display->changing_bank ||
        display->announce_switch || display->frozen)
        timing->ticket.ready = false;
    turn->advance = turn->force_present || player->timeline.seek || turn->shuttling ||
                    (!host->paused && !turn->dragging &&
                     (!turn->paced || hiding || timing->ticket.ready || turn->turn_ns >= timing->next_frame_ns));
#ifdef SHIP_LAB
    if (player->review_origin) turn->advance = turn->replay.rewind_word != 0;
#endif

    if (turn->replay.viewing && host->paused && !player->timeline.seek && !turn->replay.rewind_word &&
        !player->watch_stopping &&
        turn->ref->cursor.words >= host_viewer_end(player)) {
        controls->keyboard_steps = 0;
        turn->advance = false;
    }
    turn->race_sample = false;
    turn->capture_frame = false;
    turn->final_frame = false;
    turn->demo_finished = false;
    turn->overlapping = false;

    turn->draws = 1;
    /* Sparse captures still need native draws for page feedback and glow
     * history. Only rasterize extra samples for pictures we actually save. */
    turn->sparse_classic =
        host->cli.headless && !HOST_DEV(host, on) && !diag->perf.file && (host->cli.range_count || host->cli.shot);
    turn->classic_limit = turn->sparse_classic ? 0 : display->r_texture_limit;
    turn->classic_raster = turn->sparse_classic ? 1 : classic_scale(host->classic->resolution);
    turn->sample_ns = 0;
    if (turn->paced) {
        /* The worker clock advances through unseen fields, the viewer's
         * clock does not. Don't schedule that gap again after resume. */
        if (host->paused || hiding) {
            timing->next_frame_ns = turn->turn_ns;
            display->r_scene.sample_ns = display->r_scene.span_ns = 0;
            timing->event_ns = 0;
        } else if (turn->advance) {
            if (turn->turn_ns > timing->next_frame_ns &&
                turn->turn_ns - timing->next_frame_ns > 4 * timing->field_period) {
                timing->next_frame_ns = turn->turn_ns;
                display->r_scene.sample_ns = display->r_scene.span_ns = 0;
                timing->event_ns = 0;
            }
            turn->sample_ns = timing->next_frame_ns;
            timing->next_frame_ns += timing->field_period * (HOST_LAB(player, slow) ? 2 : 1);
        }
    }
    host->step = false;
    turn->sim = &host->machines[host->topology.sim_machine >= 0 ? host->topology.sim_machine : REF];
    turn->seek_sample =
        turn->keyboard_step && turn->race_steps && turn->sim->last.next_event_ticks && !turn->sim->last.halt;
    turn->was_menu =
        (turn->live_solo_r || turn->use_classic) && r_menu_picture(&host->machines[display->scene_machine].last);
    turn->menu_picture = turn->was_menu;
    turn->menu_changed = false;
    turn->previous_scene = display->r_scene.field.serial;
    turn->previous_offset[0] = turn->ref->last.screen_offset[0];
    turn->previous_offset[1] = turn->ref->last.screen_offset[1];

    turn->reduce_lag = (turn->live_solo || turn->live_decoupled) && !host->profile->input_lag_original;
    turn->poll_gamepads = timing->ticket.ready && timing->ticket.due_ns && turn->live_solo && turn->reduce_lag &&
                          !turn->in_menu && !turn->ref->catch_up &&
                          (controls->route.pads[0] || controls->route.pads[1]);

    turn->field.finishes = turn->ref->last.finishes;
    turn->request_ns = 0;
    turn->e_digital = 0;
    turn->field.menu_tap = 0;
    turn->field.recorded_word = 0;
    turn->field.legacy_pad = 0;
    turn->field.legacy_dev = 0;
    turn->field.legacy_controllers = (LinkControllers){0};
    turn->dispatch.met = turn->ref->seam;
    turn->dispatch.lockstep = host->topology.pair && !turn->live_decoupled;
    turn->field.blind_idle = false;
    turn->dispatch.scene_publish = false;
    turn->dispatch.skip_view = false;
    turn->dispatch.classic_checkpoints = false;
    turn->dispatch.legacy_checkpoints = false;
    turn->dispatch.scene_picture = LINK_PICTURE_NONE;
    turn->dispatch.capture_classic =
        turn->switchable && !display->announce_switch ? !display->requested_r : turn->use_classic;

    phase_begin(); /* SHIP3OUT_PHASES: the pad is the first phase of the turn */
}

bool host_present_due(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    turn->present_period = 0;
    turn->display_paced = false;
    turn->blend_ns = turn->turn_ns;
    if (host->topology.sparse_mirror && !turn->capture_frame) return false;
    if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_ANALYSIS, turn->perf_mark);
    timing->r_catchup_fields = 0;
    /* Present changed menus on this turn, without a race cap or (where
     * controllable) SDL's VSync queue. Refresh idle menus for window/overlay changes. */
    const bool sync = R_VSYNC_REQUIRED || (turn->race_sync && !turn->menu_picture);
    if (sync != timing->r_sync_requested || turn->menu_picture != timing->r_menu_pacing) {
        timing->next_present_ns = 0;
        timing->r_menu_pacing = turn->menu_picture;
        if (sync != timing->r_sync_requested) {
            timing->r_sync_requested = sync;
            timing->r_vsync = SDL_SetRenderVSync(display->renderer, sync ? 1 : 0) && sync;
        }
    }
#ifdef __ANDROID__
    float target_rate = 0;
    if (turn->paced && turn->independent && !turn->menu_picture) {
        if (timing->r_fps == R_FPS_DISPLAY) {
            if (timing->android_frame_event) target_rate = -1;
        } else {
            const uint64_t cap =
                r_present_period(timing->r_fps, timing->field_period, timing->refresh, timing->r_vsync);
            if (cap) target_rate = (float)((double)SDL_NS_PER_SECOND / cap);
        }
    }
    if (target_rate != timing->android_rate) {
        timing->android_rate = target_rate;
        timing->android_rate_set = android_set_frame_rate(target_rate);
        timing->android_frame_ns = 0;
        timing->next_present_ns = 0;
    }
    turn->display_paced = timing->android_rate_set && target_rate < 0;
    if (turn->display_paced && timing->android_frame_ns) turn->blend_ns = timing->android_frame_ns;
#endif
#ifdef __EMSCRIPTEN__
    const unsigned web_frame = ship_web_presentation_frame();
    /* Don't block simulation on refresh; only coalesce canvas submissions. */
    if (timing->web_frame_seen == web_frame && !turn->force_present && !host->cli.range_count) {
        emscripten_sleep(1);
        return false;
    }
#endif
    if (turn->paced) {
        if (!turn->display_paced)
            turn->present_period =
                turn->menu_picture || !turn->independent
                    ? timing->field_period
                    : r_present_period(timing->r_fps, timing->field_period, timing->refresh, timing->r_vsync);
        if (!turn->display_paced && !turn->present_period &&
            (host->paused || (SDL_GetWindowFlags(display->window) & SDL_WINDOW_MINIMIZED)))
            turn->present_period = timing->refresh;
        const uint64_t now = SDL_GetTicksNS();
#ifdef __SWITCH__
        if (!turn->present_ready && !turn->force_present && !turn->capture_frame && !turn->final_frame) return false;
#endif
#ifdef __ANDROID__
        if (turn->display_paced) {
            /* Use the newest pulse, not one submission for every missed refresh. */
            if (!timing->android_frame_ns && !turn->force_present && !turn->capture_frame && !turn->final_frame)
                return false;
            timing->android_frame_ns = 0;
        }
#endif
        if (turn->menu_changed) {
            timing->next_present_ns = now + turn->present_period;
        } else if (turn->present_period && now < timing->next_present_ns) {
            if (!turn->force_present && !turn->capture_frame && !turn->final_frame) return false;
        } else if (turn->present_period) {
            /* Keep a steady deadline, but do not burst missed presentations. */
            if (!timing->next_present_ns || now - timing->next_present_ns >= turn->present_period)
                timing->next_present_ns = now;
            timing->next_present_ns += turn->present_period;
        }
    }
#ifdef __EMSCRIPTEN__
    timing->web_frame_seen = web_frame;
#endif
    if (diag->pattern && turn->sim->last.phase == PHASE_RACE && !turn->sim->last.loading &&
        display->r_scene.field.serial && !(display->r_scene.field.head.flags & SCENE_FIELD_UI)) {
        if (diag->sampled_scene == display->r_scene.held) return false;
        diag->sampled_scene = display->r_scene.held;
        turn->draws = *diag->draw_count++ - '0';
        if (!*diag->draw_count) diag->draw_count = diag->pattern;
        if (!turn->draws) {
            ++diag->dropped;
            return false;
        }
    }
    /* Sample the next pad only when the next deadline falls within
     * one expected draw. This estimate controls input lead, never the
     * simulation clock. A process worker can only take already-due work. */
    if (timing->pipeline && turn->independent && host->running && !host->paused && !turn->dragging &&
        !player->timeline.seek && !turn->force_present && !turn->final_frame && !turn->capture_frame &&
        !turn->demo_finished && !display->changing_bank && !display->announce_switch && !display->frozen &&
        !turn->menu_picture && turn->sim->last.phase == PHASE_RACE && !turn->sim->last.halt &&
        !turn->sim->last.loading && display->r_scene.field.serial &&
        !(display->r_scene.field.head.flags & SCENE_FIELD_UI)) {
        const uint64_t now = SDL_GetTicksNS();
        /* SDL pumps keys and touch only on the window thread. Don't
         * reserve a slow draw's entire duration on those inputs. */
        uint64_t lead = turn->sim->thread ? timing->draw_cost_ns : 0;
        if (!controls->route.pads[0] && !controls->route.pads[1]) lead = SDL_min(lead, SDL_NS_PER_MS);
        if (turn->fast || timing->next_frame_ns <= now ||
            (timing->next_frame_ns - now <= lead &&
             (!turn->present_period || timing->next_frame_ns <= timing->next_present_ns))) {
            timing->ticket.ready = true;
            timing->ticket.period = turn->present_period;
            timing->ticket.blend_ns = turn->blend_ns;
            timing->ticket.due_ns = !turn->fast && turn->sim->thread ? timing->next_frame_ns : 0;
            return false;
        }
    }
    return true;
}

void host_pace(Host *host, HostTurn *turn)
{
    HostTiming *timing = &host->timing;

    if (turn->advance && !turn->race_sample && ++host->frames == host->cli.frames) host->running = false;
    if (turn->demo_finished) host->running = false;
    if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_COMPOSE, turn->perf_mark);
    if (timing->ticket.ready) {
        /* Re-poll input immediately, before this presentation, rather
         * than sleeping until the following presentation deadline. */
        phase_split(PHASE_DBG_PRESENT);
        return;
    }

#ifdef __ANDROID__
    /* Work since the last pacing wait, catch-up turns included, less
     * the swap chain's wait. Turbo has no deadline; a short target
     * keeps it boosted. */
    uint64_t hint_target = turn->fast ? timing->field_period / 8 : timing->field_period;
    const uint64_t paced_period = turn->display_paced ? timing->refresh : turn->present_period;
    if (turn->paced && paced_period && paced_period < hint_target) hint_target = paced_period;
    const uint64_t hint_work = SDL_GetTicksNS() - timing->hint_start;
    ship_hint_report(hint_target, hint_work > timing->hint_wait ? hint_work - timing->hint_wait : 1);
#endif
    if (turn->paced) {
#ifdef __ANDROID__
        if (turn->display_paced && host->running) {
            /* Wake for either the display or the next independent simulation deadline. */
            const uint64_t now = SDL_GetTicksNS();
            const uint64_t until = host->paused ? now + timing->field_period : timing->next_frame_ns;
            if (now < until) {
                const uint64_t delay = SDL_min(until - now, timing->field_period);
                if (delay >= SDL_NS_PER_MS) SDL_WaitEventTimeout(NULL, (int)(delay / SDL_NS_PER_MS));
                else SDL_DelayPrecise(delay);
            }
        } else
#endif
            if (turn->present_period) {
            const uint64_t until = host->paused || turn->dragging
                                       ? timing->next_present_ns
                                       : SDL_min(timing->next_present_ns, timing->next_frame_ns);
            const uint64_t now = SDL_GetTicksNS();
            if (now < until) {
#ifdef __EMSCRIPTEN__
                emscripten_sleep((until - now + 999999) / 1000000);
#else
                SDL_DelayPrecise(until - now);
#endif
            }
        }
    } else {
        const uint64_t now = SDL_GetTicksNS();
        if (turn->fast) timing->next_frame_ns = now;
        else if (now < timing->next_frame_ns) {
#ifdef __EMSCRIPTEN__
            emscripten_sleep((timing->next_frame_ns - now + 999999) / 1000000);
#else
            SDL_DelayNS(timing->next_frame_ns - now);
#endif
        } else if (now - timing->next_frame_ns > 4 * timing->field_period) timing->next_frame_ns = now;
        timing->next_frame_ns += timing->field_period * (HOST_LAB(&host->player, slow) ? 2 : 1);
    }
    phase_split(PHASE_DBG_PRESENT);
#ifdef __ANDROID__
    timing->hint_start = SDL_GetTicksNS();
    timing->hint_wait = 0;
#endif
    if (turn->profiling) osd_split(&host->osd, PERF_PACE, turn->perf_mark);
}
