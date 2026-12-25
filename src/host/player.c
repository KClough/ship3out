#define _GNU_SOURCE
#include "audio.h"
#include "player.h"
#include "profile.h"
#include "settings.h"
#include "stages.h"
#include "window.h"
#include "wipe/dev.h"
#include "wipe/log.h"
#include "wipe/pad.h"
#include "wipe/pal.h"
#ifdef SHIP_LAB
#include "../lab/playback.h"
#endif
#include <stdio.h>
#include <sys/stat.h>

int host_start_playback(Host *host)
{
    HostPlayback *player = &host->player;
    HostDisplay *display = &host->display;

    if (host->topology.solo_game && host->profile->steps && !host->cli.legacy) {
        if ((host->cli.replay && !player->exact_playback) || player->record_legacy)
            log_printf(stderr, LOG_NEUTRAL,
                       "[G] Field-indexed demos use stock PAL; the live simulation rate does not apply\n");
        else if (host->cli.verbose)
            log_printf(stderr, LOG_NEUTRAL, "[G] %u× PAL player clock (%s input lag)\n", host->profile->steps,
                       host->profile->input_lag_original ? "Original" : "Reduced");
    }
    player->recording_steps = host->profile->steps;
    if (player->manual_native) {
        LinkSettings settings = game_settings(&host->cfg, display->requested_r ? R_SCALE_MAX : 0, host->cfg.osd_mode,
                                              host->turbo, display->requested_r, host->topology.solo_game,
                                              display->r_gpu != NULL, host->topology.pad_count);
        settings.input_devices |= LINK_INPUT_SIM_LOCKED;
        player->recording = demo_create(NULL);
        /* What G is asked to take at startup when the session is live solo. */
        const LinkOriginal original = host->cfg.view.cell_count == 1 ? host->cfg.original : (LinkOriginal){0};
        if (!player->recording ||
            !demo_record_session(player->recording, &settings, &original, host->card, player->music_seed)) {
            log_printf(stderr, LOG_WARNING, "cannot initialize native recording\n");
            demo_close(player->recording);
            return 1;
        }
        demo_record_pads(player->recording, host->topology.pad_count);
    }
    display->scene_machine =
        host->topology.solo_game || display->classic_cell >= 0 ? host->topology.sim_machine : display->r_machine;
    if (display->renderer) SDL_SetRenderVSync(display->renderer, R_VSYNC_REQUIRED);

    display->race_source_w = 512;
    display->race_source_h = 256;
    return -1;
}

bool host_playback_controls(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;

    turn->replay.last = &turn->ref->last;
    turn->replay.rewind_word = 0;
    turn->replay.restore_start = false;
    turn->replay.viewing = turn->replay.viewer && turn->ref->entered && turn->replay.last->phase == PHASE_RACE;
    turn->replay.restart_viewer = false;
    const unsigned back = HOST_DEV(host, back);
#ifdef SHIP_LAB
    if (host->dev->time_key) {
        turn->hotkey[host->dev->time_key] = true;
        host->dev->time_key = 0;
    }
    if (host->dev->seek && turn->replay.viewing)
        player->director.request = SDL_min(host->dev->seek, player->director.total);
    host->dev->seek = 0;
    host->dev->back = 0;
    turn->replay.branch = false;
    if (player->lab && !lab_playback_controls(host, turn)) return false;
    const bool toggle = player->review_toggle;
    player->review_toggle = false;
    if (player->review && (toggle || !host->paused)) {
        player->review = false;
        player->timeline.held = false;
        controls->hotkey_release = UINT32_MAX;
        turn->replay.rewind_word = player->review_origin;
    } else if (toggle && host->paused && turn->replay.time_enabled && !player->timeline.held &&
               player->race_rec && !player->watched && !player->played && !player->lab) {
        const LinkFrame *f = turn->replay.last;
        const uint32_t origin = rewind_cached(&player->timeline, f, f->history_word);
        if (origin && !f->halt && !f->loading && f->phase == PHASE_RACE &&
            (f->game_flags & (LINK_GAME_DRIVING_1 | LINK_GAME_DRIVING_2))) {
            player->review = true;
            player->review_origin = origin;
            player->review_word = player->review_end = rewind_review_word(&player->timeline, origin);
        } else rewind_notice(&player->timeline, "Review history unavailable");
    }
    if (player->review_origin) {
        /* A review has no writable slots, rate changes or live frame advances. */
        turn->hotkey[LINK_HOTKEY_STATE_SLOT] = turn->hotkey[LINK_HOTKEY_QUICK_SAVE] = false;
        turn->hotkey[LINK_HOTKEY_QUICK_LOAD] = turn->hotkey[LINK_HOTKEY_STATE_RATE] = false;
        turn->hotkey[LINK_HOTKEY_REPLAY_CAMERA] = turn->hotkey[LINK_HOTKEY_TOGGLE_HUD] = false;
        if (!player->review) turn->replay.time_enabled = false;
    }
#endif
    const bool time_keys = turn->replay.time_enabled && !player->watched && !controls->capture.target.op &&
                           !controls->capture_consumed &&
                           !(turn->replay.last->game_flags & (LINK_GAME_ACTION_MENU | LINK_GAME_TEXT));
    turn->replay.racing_now = time_keys && turn->replay.last->phase == PHASE_RACE && !turn->replay.last->halt &&
                              !turn->replay.last->loading &&
                              (turn->replay.last->game_flags & (LINK_GAME_DRIVING_1 | LINK_GAME_DRIVING_2));

    if (time_keys && turn->hotkey[LINK_HOTKEY_STATE_SLOT]) {
        player->timeline.slot = (player->timeline.slot + 1) % STATE_SLOTS;
        rewind_notice(&player->timeline, "Selected");
    }
    if (turn->replay.racing_now && turn->hotkey[LINK_HOTKEY_QUICK_SAVE]) {
        if (player->manual_native) {
            player->timeline.saved[player->timeline.slot] = turn->replay.last->history_word;
            rewind_notice(&player->timeline, "Session bookmark (recent history only)");
        } else {
            bool saved = rewind_save(&player->timeline, player->states, player->race_rec, turn->ref);
            rewind_notice(&player->timeline, saved ? "Saved" : "Could not save race");
        }
    }
    if (time_keys && turn->hotkey[LINK_HOTKEY_QUICK_LOAD] &&
        (turn->replay.racing_now || turn->replay.last->phase == PHASE_MENU)) {
        const uint32_t word =
            rewind_cached(&player->timeline, turn->replay.last, player->timeline.saved[player->timeline.slot]);
        const char *source = NULL;
#ifdef SHIP_LAB
        if (*host->dev->practice) source = host->dev->practice;
#endif
        if (!source && turn->replay.racing_now && word && word <= turn->replay.last->history_word) {
            turn->replay.rewind_word = word;
            rewind_notice(&player->timeline, "Loaded - practice");
        } else if (player->manual_native) {
            rewind_notice(&player->timeline, "Cannot import into a session tape");
        } else {
            player->watched = rewind_open(&player->timeline, player->states, source);
#ifdef SHIP_LAB
            *host->dev->practice = 0;
#endif
            if (player->watched) {
                Demo *practice_tape = demo_rerecord(player->watched);
                if (practice_tape) {
                    demo_close(player->race_rec);
                    player->race_rec = practice_tape;
#ifdef SHIP_LAB
                    player->bookmarks = (Bookmarks){0};
#endif
                    player->race_paused = false;
                    player->race_loads = HOST_DEV(host, loads);
                    rewind_begin(&player->timeline, turn->ref, player->watched);
                    player->timeline.seek = demo_words(player->watched);
                    turn->replay.restore_start = player->timeline.loading = true;
                    player->timeline.was_paused = host->paused;
                    host->paused = false;
                    clear_sound(host->machines, host->topology.count);
                    timing->ticket.ready = false;
                } else {
                    demo_close(player->watched);
                    player->watched = NULL;
                }
            }
            if (!player->watched) rewind_notice(&player->timeline, "Empty or invalid save");
        }
    }
    const bool can_step = (turn->replay.racing_now && !player->watched) ||
                          (turn->replay.viewing && !player->timeline.seek && !player->director.request);
    const bool holding_time =
        can_step && (controls->hotkey_held[LINK_HOTKEY_REWIND] || player->director.down == TR_REWIND);
    if (holding_time && !player->timeline.held) {
        player->timeline.was_paused = host->paused;
        player->timeline.start = player->timeline.next = SDL_GetTicksNS();
        player->timeline.target = player->timeline.origin = rewind_ticks(turn->replay.last);
        host->paused = true;
        clear_sound(host->machines, host->topology.count);
    } else if (!holding_time && player->timeline.held) {
        host->paused = player->timeline.was_paused;
        timing->next_frame_ns = SDL_GetTicksNS();
    }
    player->timeline.held = holding_time;
    if (holding_time && SDL_GetTicksNS() >= player->timeline.next) {
        const uint64_t now = SDL_GetTicksNS();
        const unsigned speed = controls->hotkey_held[LINK_HOTKEY_REWIND_FAST] ? 4 : 1;
        const uint64_t delta = (now - player->timeline.start) * speed / 1000 * PSX_CPU_HZ / 1000000;
        player->timeline.start = now;
        player->timeline.next = now + 16 * SDL_NS_PER_MS;
        const uint64_t clock = rewind_ticks(turn->replay.last);
        player->timeline.target = player->timeline.target > delta ? player->timeline.target - delta : 0;
        if (clock > player->timeline.target)
            turn->replay.rewind_word =
                rewind_find(&player->timeline, turn->replay.last, player->timeline.target, 0, turn->replay.viewing);
    } else if (can_step && !holding_time && (back || (host->paused && turn->hotkey[LINK_HOTKEY_STEP_BACK]))) {
        turn->replay.rewind_word =
            rewind_find(&player->timeline, turn->replay.last, 0, back ? back : 1, turn->replay.viewing);
        if (!turn->replay.rewind_word && !turn->replay.viewing) rewind_notice(&player->timeline, "Start of history");
    } else if (can_step && !holding_time && host->paused && turn->hotkey[LINK_HOTKEY_STEP_FORWARD]) {
        ++controls->keyboard_steps;
    } else if (turn->replay.viewing && host->paused && !player->timeline.seek && !player->director.request &&
               turn->replay.last->history_first &&
               rewind_contains(&player->timeline, turn->replay.last->history_word) &&
               (turn->hotkey[LINK_HOTKEY_REPLAY_CAMERA] || turn->hotkey[LINK_HOTKEY_TOGGLE_HUD] ||
                (turn->watch_pressed & (PAD_TRIANGLE | PAD_SQUARE)))) {
        /* Regenerate the paused picture at the same input, with the new view. */
        turn->replay.rewind_word = turn->replay.last->history_word;
    }
#ifdef SHIP_LAB
    if (player->review_origin) {
        if (player->review && controls->keyboard_steps && !holding_time && !turn->replay.rewind_word)
            turn->replay.rewind_word =
                rewind_review_next(&player->timeline, turn->replay.last->history_word, player->review_origin);
        controls->keyboard_steps = 0;
    }
    if (player->lab && turn->replay.rewind_word) lab_limit_rewind(player, &turn->replay);
#endif
    if (turn->replay.viewing && turn->replay.rewind_word &&
        (!turn->replay.last->history_first || turn->replay.rewind_word < turn->replay.last->history_first)) {
        player->director.request = rewind_position(&player->timeline, turn->replay.rewind_word);
        turn->replay.rewind_word = 0;
        if (player->timeline.held) host->paused = player->timeline.was_paused;
    }
    if (turn->replay.viewing && player->director.request) {
        const uint32_t position = turn->ref->cursor.words;
        const uint32_t target = player->director.request;
        player->director.request = 0;
        /* A recording cannot branch. After rewinding, later points in
         * the ring are just as usable as earlier ones. */
        if (target != position) {
            const int64_t index = (int64_t)turn->replay.last->history_word + target - position;
            const uint32_t word = rewind_cached(&player->timeline, turn->replay.last, index);
            if (word && rewind_position(&player->timeline, word) == target) turn->replay.rewind_word = word;
        }
        if (target < position && !turn->replay.rewind_word) {
            turn->replay.restart_viewer = true;
            rewind_begin(&player->timeline, turn->ref, turn->replay.viewer);
        }
        if (target != position && !turn->replay.rewind_word) {
            player->timeline.seek = target;
            timing->ticket.ready = false;
            clear_sound(host->machines, host->topology.count);
        }
    }
    if (player->timeline.seek || turn->replay.rewind_word) controls->keyboard_steps = 0;
    if (turn->replay.viewer && (holding_time || player->director.down || turn->hotkey[LINK_HOTKEY_PAUSE] ||
                                turn->hotkey[LINK_HOTKEY_REPLAY_CAMERA] || turn->hotkey[LINK_HOTKEY_TOGGLE_HUD])) {
        player->director.visible_until = SDL_GetTicks() + 2500;
    }
    if (turn->replay.rewind_word) {
#ifdef SHIP_LAB
        turn->replay.rewind_start = SDL_GetTicksNS();
#endif
        timing->ticket.ready = false;
        host->step = true;
        clear_sound(host->machines, host->topology.count);
        display->r_scene.sample_ns = display->r_scene.span_ns = timing->event_ns = 0;
        timing->next_frame_ns = SDL_GetTicksNS();
    }
    if (turn->replay.racing_now && turn->hotkey[LINK_HOTKEY_STATE_RATE]) {
        const int old = player->timeline.rate >= 0 ? player->timeline.rate : (int)host->profile->steps;
        player->timeline.rate = old < 2 ? 2 : old < 4 ? 4 : old < 8 ? 8 : 0;
        player->timeline.practice = true;
        char label[48];
        if (player->timeline.rate) snprintf(label, sizeof label, "PAL %dx", player->timeline.rate);
        else SDL_strlcpy(label, "Stock PAL", sizeof label);
        rewind_notice(&player->timeline, label);
    }
    const bool results_request = (turn->replay.last->game_flags & LINK_GAME_REPLAY_RESULT) != 0;
    turn->replay.watch_requested =
        turn->replay.restore_start || results_request ||
        (player->capture_races && (turn->replay.last->game_flags & LINK_GAME_PLAY_RECORDING));

    if (player->watched && !player->timeline.loading && !turn->replay.watch_requested &&
        ((turn->replay.last->game_flags & LINK_GAME_RECORDING_BROWSER) ||
         (player->watch_stopping &&
          (turn->replay.last->phase == PHASE_MENU ||
           (player->post_race && !(turn->replay.last->game_flags & LINK_GAME_WATCHING_RECORDING)))))) {
        demo_close(player->watched);
        player->watched = NULL;
        player->watch_stopping = false;
        player->post_race = false;
        player->director = (Director){0};
        player->race_view = host->cli.race_view;
        player->watch_held = 0;
        turn->ref->entered = false;
        turn->ref->cursor = (DemoCursor){0};
        /* Don't deliver the old launch press to the restored menu. */
        turn->ref->input_delay = turn->ref->unplug_delay = 0;
        turn->ref->delayed_controllers = (LinkControllers){0};
        turn->ref->delayed_race_actions = false;
        controls->menu_route.port = -1; /* a held Cancel must not close the browser too */
    }
    if (results_request && !player->watched && player->completed_race) {
        char error[256];
        player->watched = demo_play_copy(player->completed_race, error, sizeof error);
        if (!player->watched) log_printf(stderr, LOG_WARNING, "%s\n", error);
        else {
            player->post_race = true;
            player->race_view |= LINK_RACE_DIRECTOR;
        }
    } else if (!turn->replay.restore_start && turn->replay.watch_requested && turn->ref->recording_name[0]) {
        char path[sizeof player->recordings + LINK_RECORDING_NAME], error[256];
        struct stat st;
        if (demo_recording_path(path, sizeof path, player->recordings, turn->ref->recording_name) && !stat(path, &st) &&
            S_ISREG(st.st_mode)) {
            player->watched = demo_load(path, error, sizeof error);
#ifdef SHIP_LAB
            player->bookmarks.count = 0;
#endif
            if (!player->watched) log_printf(stderr, LOG_WARNING, "%s\n", error);
            else if (!demo_race_setup(player->watched)) {
                demo_close(player->watched);
                player->watched = NULL;
            }
        }
        turn->ref->recording_name[0] = 0;
    }
    if (!turn->replay.restore_start && turn->replay.watch_requested && player->watched) {
        rewind_begin(&player->timeline, turn->ref, player->watched);
        clear_sound(host->machines, host->topology.count);
    }
    if (player->watched && !player->timeline.loading) {
        uint16_t buttons = HOST_DEV(host, on) ? HOST_DEV(host, pad) : 0;
#ifdef SHIP_TOUCH_PAD
        buttons |= touch_pad_sample(&controls->touch_pad).buttons;
#endif
        turn->watch_pressed |= buttons & ~player->watch_held;
        player->watch_held = buttons;
        const bool *keys = SDL_GetKeyboardState(NULL);
        const bool cancel_watch =
            player->director.pressed == TR_EXIT || ((buttons | turn->watch_pressed) & PAD_START) ||
            controls->system_back_pending ||
            ((turn->escape_pressed || keys[SDL_SCANCODE_ESCAPE]) && controls->blocked_key != SDL_SCANCODE_ESCAPE);
        if (cancel_watch && !HOST_DEV(host, on)) host->paused = false;
        if (cancel_watch) {
            player->director = (Director){0};
            player->timeline.seek = 0;
            turn->replay.rewind_word = 0;
            player->timeline.held = false;
        }
        player->watch_stopping |=
            cancel_watch || (!host->paused && turn->ref->entered && demo_over(player->watched, &turn->ref->cursor));
    }
    if (!player->watched && !turn->replay.viewer && turn->replay.last->phase != PHASE_RACE)
        player->race_view = host->cli.race_view;
    const bool race_hotkeys = turn->replay.last->phase == PHASE_RACE && !turn->replay.last->halt &&
                              !(turn->replay.last->game_flags & LINK_GAME_RESULTS_MENU) &&
                              !controls->capture.target.op && !controls->capture_consumed;
    if ((player->watched && (turn->watch_pressed & PAD_TRIANGLE)) ||
        (race_hotkeys && turn->hotkey[LINK_HOTKEY_REPLAY_CAMERA]))
        player->race_view ^= LINK_RACE_DIRECTOR;
    if ((player->watched && (turn->watch_pressed & PAD_SQUARE)) ||
        (race_hotkeys && turn->hotkey[LINK_HOTKEY_TOGGLE_HUD]))
        player->race_view ^= LINK_RACE_HIDE_HUD;
    const bool live = HOST_DEV(host, live) || HOST_LAB(player, driving);
    turn->replay.playback = player->watched ? player->watched : live ? NULL : player->played;
    turn->replay.playing = turn->replay.playback != NULL;
    turn->replay.settings_available = !turn->replay.playing && !player->record_legacy && host->topology.solo_game;
    return true;
}

TurnResult host_finish_playback(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;

    if ((turn->replay.time_enabled || turn->replay.viewer) && turn->ref->asked) {
        if (turn->ref->last.race_setup || (player->timeline.points && !turn->ref->last.history_word))
            rewind_reset(&player->timeline);
        if (player->timeline.loading && turn->ref->entered) {
            /* Native tapes store consumed inputs, not the live host's
             * delay queue. Seed it before indexing the restored point. */
            const bool saved = player->timeline.from_slot && demo_over(player->watched, &turn->ref->cursor);
            turn->ref->input_delay = saved ? player->timeline.delay : turn->ref->sent;
            turn->ref->unplug_delay = saved ? player->timeline.unplug : turn->ref->sent_dev & DEV_UNPLUG_MASK;
            turn->ref->delayed_controllers = saved ? player->timeline.devices : turn->ref->controllers;
            turn->ref->delayed_race_actions = saved ? player->timeline.actions != 0 : turn->ref->cursor.race_actions;
        }
        if (!player->watched || turn->ref->entered)
            rewind_point(&player->timeline, turn->ref, player->race_rec,
                         player->manual_native ? player->recording : NULL, turn->replay.viewer != NULL);
    }
#ifdef SHIP_LAB
    if (player->lab && !lab_verify_playback(player, turn->ref, host->cli.headless)) {
        host->failed = true;
        return TURN_STOP;
    }
#endif
    if (player->timeline.seek) {
        if (!turn->ref->entered || turn->ref->cursor.words < player->timeline.seek ||
            (demo_frame_hidden(turn->replay.playback, true, &turn->ref->last) &&
             !demo_over(turn->replay.playback, &turn->ref->cursor))) {
            if (turn->replay.restore_start) return TURN_PROCEED;
            return TURN_SKIP;
        }
        player->timeline.seek = 0;
        timing->next_frame_ns = SDL_GetTicksNS();
        if (!player->timeline.loading) {
            player->director.visible_until = SDL_GetTicks() + 2500;
            return TURN_PROCEED;
        }
        if ((player->timeline.from_slot && player->timeline.expected != turn->ref->last.history_witness) ||
            turn->ref->last.phase != PHASE_RACE || !turn->ref->last.history_word) {
            log_printf(stderr, LOG_DIFFERENCE, "Saved race did not reproduce: %08x vs %08x\n",
                       player->timeline.expected, turn->ref->last.history_witness);
            player->watch_stopping = true;
            demo_close(player->race_rec);
            player->race_rec = NULL;
            rewind_reset(&player->timeline);
            rewind_notice(&player->timeline, "Incompatible save");
        } else {
            player->timeline.rate =
                (turn->ref->cursor.settings.flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT;
            /* Reproduce old tapes exactly, then resume live practice at Stock PAL. */
            if (player->timeline.rate == 1) player->timeline.rate = 0;
            player->timeline.practice = true;
            demo_close(player->watched);
            player->watched = NULL;
            turn->ref->cursor = (DemoCursor){0};
            turn->ref->entered = false;
            host->paused = player->timeline.was_paused;
            clear_sound(host->machines, host->topology.count);
            rewind_notice(&player->timeline, "Loaded - practice");
        }
        player->timeline.loading = false;
        return TURN_PROCEED;
    }
    turn->demo_finished = host->cli.replay && !HOST_LAB_ACTIVE(player) && !HOST_DEV(host, on) &&
                          demo_over(player->played, &turn->ref->cursor);
    if (turn->demo_finished) {
        turn->final_frame = true;
        if (host->cli.shot) turn->classic_raster = classic_scale(host->classic->resolution);
        else if (!turn->capture_frame) host->running = false;
    }
#ifdef SHIP_LAB
    if (host->cli.replay && host->dev->on && !host->dev->live && demo_over(player->played, &turn->ref->cursor)) {
        host->dev->live = host->paused = true;
        dev_say("%s is used up at frame %u; paused, taking live input\n", host->cli.replay, turn->ref->last.frame);
    }
#endif

    if (host->running && !turn->demo_finished &&
        (!host->paused ||
         (turn->replay.viewer && turn->keyboard_step && !demo_over(turn->replay.viewer, &turn->ref->cursor))) &&
        demo_frame_hidden(turn->replay.playback, turn->ref->entered, &turn->ref->last)) {
        if (turn->profiling) osd_split(&host->osd, PERF_ANALYSIS, turn->perf_mark);
        return TURN_SKIP;
    }
    turn->menu_picture =
        (turn->live_solo_r || turn->use_classic) && r_menu_picture(&host->machines[display->scene_machine].last);
    turn->menu_changed =
        turn->menu_picture && (!turn->was_menu || turn->previous_scene != display->r_scene.field.serial ||
                               turn->previous_offset[0] != turn->ref->last.screen_offset[0] ||
                               turn->previous_offset[1] != turn->ref->last.screen_offset[1]);
    if (turn->keyboard_step) {
        /* A VBlank may precede the next physics event. Service its pad,
         * audio and textures, but don't spend the key press on it. */
        if (((turn->seek_sample && !turn->race_sample && turn->sim->last.next_event_ticks) ||
             (!turn->race_steps && (turn->replay.racing_now || turn->replay.viewing) &&
              !turn->sim->last.physics_steps && turn->sim->last.phase == PHASE_RACE)) &&
            !turn->sim->last.halt && host->frames + 1 != host->cli.frames) {
            ++host->frames;
            if (turn->profiling) osd_split(&host->osd, PERF_ANALYSIS, turn->perf_mark);
            return TURN_SKIP;
        }
        --controls->keyboard_steps;
    }
    if (turn->paced && !host->paused && host->running && !turn->menu_changed && timing->r_catchup_fields < 2 &&
        !host->cli.range_count && !turn->final_frame && SDL_GetTicksNS() >= timing->next_frame_ns) {
        /* Bound catch-up in PAL fields, not detached substeps. One
         * VSync wait can leave more than two substeps due. */
        timing->r_catchup_fields += !turn->race_sample;
        host->frames += !turn->race_sample;
        phase_split(PHASE_DBG_PRESENT);
        if (turn->profiling) osd_split(&host->osd, PERF_ANALYSIS, turn->perf_mark);
        return TURN_SKIP;
    }
    return TURN_PROCEED;
}

bool host_restore_playback(HostPlayback *player, Machine *ref, const PlaybackTurn *replay, bool report)
{
#ifdef SHIP_LAB
    if (player->review_origin) {
        if (!rewind_review_restore(&player->timeline, ref, replay->rewind_word)) return false;
        player->review_word = rewind_review_word(&player->timeline, replay->rewind_word);
        if (!player->review) player->review_origin = 0;
        if (report)
            dev_say("review word %u/%u state %08x\n", player->review_word, player->review_end,
                    ref->last.history_witness);
        return true;
    }
#endif
    if (!rewind_restore(&player->timeline, ref, player->race_rec, player->manual_native ? player->recording : NULL,
                        replay->rewind_word, replay->viewing))
        return false;
    player->race_paused = false;
#ifdef SHIP_LAB
    if (!replay->viewing) {
        Bookmarks *b = &player->bookmarks;
        b->extend_at = 0;
        unsigned kept = 0;
        for (unsigned i = 0; i < b->count; ++i)
            if (player->race_rec && b->words[i] <= demo_words(player->race_rec)) b->words[kept++] = b->words[i];
        b->count = kept;
    }
    if (replay->branch) {
        if (ref->cursor.words < player->timeline.seek) return true;
        player->timeline.seek = 0;
    }
    if (report)
        dev_say("rewound to %u state %08x in %llu us\n", replay->rewind_word, ref->last.history_witness,
                (unsigned long long)((SDL_GetTicksNS() - replay->rewind_start) / 1000));
#else
    (void)report;
#endif
    return true;
}
