#define _GNU_SOURCE
#include "capture.h"
#include "stages.h"
#include "thread.h"
#include "worker.h"
#include "wipe/dev.h"
#include "wipe/log.h"
#include "wipe/pad.h"
#include "wipe/pal.h"
#include <stdio.h>
#include <string.h>

void host_route_inputs(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    /* E is the oracle, so its seam is the gate.  A candidate may run at
     * that seam or behind it, but never ahead: G waits at each seam until
     * E has reached it.  (The previous minimum let either machine hold the
     * other back, which made E look as if its input had stopped.) */
    for (int i = 0; i < host->topology.count; i++)
        if (host->machines[i].seam != turn->dispatch.met || host->machines[i].part != DEMO_RACE)
            turn->dispatch.lockstep = false;
    uint32_t lowest_k = UINT32_MAX;
    for (int i = 0; i < host->topology.count; i++)
        if (host->machines[i].race_k < lowest_k) lowest_k = host->machines[i].race_k;
    memset(turn->dispatch.parked, 0, sizeof turn->dispatch.parked);
    memset(turn->dispatch.holding, 0, sizeof turn->dispatch.holding);
#ifdef SHIP_LAB
    if (player->watched && host->dev->on && host->dev->pad_turns > 0 && !--host->dev->pad_turns) host->dev->pad = 0;
#endif
    for (int i = 0; i < host->topology.count; i++) {
        Machine *m = &host->machines[i];
        m->asked = m->seam <= turn->dispatch.met;
        /* P boots from its disc, not E's extracted executable. Don't
         * spend E's race input while the second drive is still loading. */
        if (diag->compare_psx && m->seam > host->machines[host->topology.p_machine].seam) m->asked = false;
        /* A machine whose race update came a field early is a race frame
         * ahead; it waits once for the others. */
        if (turn->dispatch.lockstep && m->race_k > lowest_k) m->asked = false;
        if (!m->asked) continue;
        uint32_t pad = turn->live;
        LinkControllers devices = turn->controllers;
        bool race_actions = player->capture_native && !turn->in_menu;
        /* The pad chosen on seeing the line is read before the first race
         * frame, as the recordings have it. */
        LinkPhase phase = (LinkPhase)m->last.phase;
        if (phase == PHASE_RACE && m->part == DEMO_RACE && m->last.frame == m->line_frame) phase = PHASE_ELSEWHERE;
        const bool menu_input = turn->live_solo_r && ((phase == PHASE_MENU && m->last.screen != UINT32_MAX) ||
                                                      (phase == PHASE_RACE && m->last.halt == 1));
        /* Parked at an in-race restart, a machine spends the reference's
         * restart-setup turns with it; the reference takes no words there. */
        const bool restarting = phase == PHASE_LINE && m->part == DEMO_RACE;
        if (turn->replay.rewind_word || (player->watched ? !m->entered || player->watch_stopping
                                                  : turn->replay.playing && player->race_demo && !m->entered)) {
            pad = 0;
            devices = (LinkControllers){0};
        } else if (turn->replay_rate) {
            pad = demo_pad(player->watched ? player->watched : player->played, &m->cursor, phase, m->last.screen);
            devices = m->cursor.controllers;
            if (player->rerecord && !player->watched && i == REF)
                turn->field.recorded_word = demo_rerecord_field(player->recording, &m->cursor);
            if (player->timeline.loading) demo_rerecord_field(player->race_rec, &m->cursor);
        } else if (m->catch_up) {
            pad = m->sent;
            devices = m->controllers;
            race_actions = m->sent_race_actions;
        } else if (m->settle > 0 && !menu_input) {
            pad = 0;
            devices = (LinkControllers){0};
            race_actions = false;
        } else if (turn->replay.playing) {
            /* P boots from CD and can outlast the tape's entire boot
             * segment. Movies need fresh button edges, not a held pad.
             * Stop at the first menu poll, before the settle interval. */
            const bool skip_intro = m->kind == MACHINE_P && m->part == DEMO_BOOT && m->settle < 0 &&
                                    phase == PHASE_ELSEWHERE && demo_part_over(player->played, &m->cursor) &&
                                    demo_has_next_part(player->played, &m->cursor);
            pad = demo_pad(player->played, &m->cursor, phase, m->last.screen);
            devices = m->cursor.controllers;
            if (skip_intro && m->last.frame % 10 < 5) pad |= PAD_START;
        }
        /* Recorded race state applies on the same update for every machine.
         * Only unplug events follow the pad delay below. */
        uint32_t dev_bits = 0;
        if (m->catch_up) dev_bits = m->sent_dev;
        else if (turn->replay.playing) dev_bits = turn->replay_rate || m->part == DEMO_RACE ? m->cursor.dev : 0;
#ifdef SHIP_LAB
        else {
            const Dev *dev = host->dev;
            dev_bits = dev->autopilot ? DEV_AUTOPILOT | DEV_WARP_BITS(dev->warp) : DEV_PICKUP_BITS(dev->pickup);
            if (dev->rescue) dev_bits |= DEV_RESCUE;
            if (m->part == DEMO_RACE) dev_bits |= dev->unplugged * DEV_UNPLUG(0);
        }
#endif
        /* Live decoupled race: G's pad, stamped with G's clock, is held
         * back so G's picture answers it when E's does (to be validated).
         * Measured input-to-picture lag: E averages 120.7 ms across its
         * 40 ms update. Reduced: R 9/13/13 ms at 2×/4×/8×, classic
         * G 18/37/29. Original reads once per update, so it holds a
         * field plus whole updates: with the stock field's delay R answers
         * 70.5 ms before E (held 100, 9.5 late), Classic 40.2 (held 60). */
        const bool held_back =
            turn->live_decoupled && turn->race_steps && i == host->topology.sim_machine && phase == PHASE_RACE;
        if (turn->live_decoupled && i == host->topology.sim_machine) {
            const uint64_t now = (uint64_t)m->last.instructions_hi << 32 | m->last.instructions_lo;
            if (host->held_n && now < host->held[(host->held_n - 1) % HELD_PADS].ticks)
                host->held_n = 0; /* a snapshot loaded */
            host->held[host->held_n++ % HELD_PADS] = (HeldPad){now, pad, dev_bits & DEV_UNPLUG_MASK, devices};
        }
        if (held_back) {
            const uint64_t now = (uint64_t)m->last.instructions_hi << 32 | m->last.instructions_lo;
            const uint64_t held_ms = host->profile->input_lag_original ? (display->r_machine >= 0 ? 100 : 60)
                                     : display->r_machine >= 0         ? (turn->race_steps == 2 ? 112 : 108)
                                                                       : (turn->race_steps == 2 ? 101 : 88);
            const uint64_t lag = held_ms * PSX_CPU_HZ / 1000;
            const unsigned first = host->held_n > HELD_PADS ? host->held_n - HELD_PADS : 0;
            unsigned k = host->held_n - 1;
            while (k > first && host->held[k % HELD_PADS].ticks + lag > now) k--;
            const HeldPad *h = &host->held[k % HELD_PADS];
            pad = h->pad;
            devices = h->devices;
            dev_bits = (dev_bits & ~DEV_UNPLUG_MASK) | h->unplug;
        }
        /* Field-indexed tapes carry the shared input, not G's delayed
         * copy. Playback applies the machine's delay again. */
        if (player->record_legacy && i == REF) {
            turn->field.legacy_pad = pad;
            turn->field.legacy_controllers = devices;
            turn->field.legacy_dev = dev_bits;
        }
        /* E reads the shared pad one PAL field later than G. Keep
         * that alignment for comparisons, legacy demos/recordings and
         * Original race input, but not for live solo R's menus. Native
         * recordings store the actual fields sent to G, replayed undelayed. */
        if (!held_back && !turn->replay_rate && !m->catch_up &&
            ((!host->cli.replay && !player->record_legacy) || m->part != DEMO_BOOT) &&
            (m->kind == MACHINE_G || m->late_poll)) {
            uint32_t delayed = m->input_delay;
            const LinkControllers old_devices = m->delayed_controllers;
            const bool delayed_race_actions = m->delayed_race_actions;
            if (!m->last.race_tick) {
                m->input_delay = pad;
                m->delayed_controllers = devices;
                m->delayed_race_actions = race_actions;
            }
            if (!turn->reduce_lag && !menu_input) {
                pad = delayed;
                devices = old_devices;
                race_actions = delayed_race_actions;
            }
            const uint32_t unplug = dev_bits & DEV_UNPLUG_MASK; /* dev: */
            if (!turn->reduce_lag && !menu_input) dev_bits = (dev_bits & ~DEV_UNPLUG_MASK) | m->unplug_delay;
            if (!m->last.race_tick) m->unplug_delay = unplug;
        }
        m->catch_up = false;
        m->sent = pad;
        m->controllers = devices;
        m->sent_race_actions = race_actions;
        m->sent_dev = dev_bits; /* dev: */
        m->sent_phase = phase;
        m->sent_screen = m->last.screen;
        /* A machine parked before the line, or for a turn ahead of the
         * reference, takes its pad every turn, so the delay above holds
         * the previous field's when it is released. While the reference
         * waits, a candidate already level with its race clock waits too.
         * Parked ahead in a race it runs nothing; parked at its line it
         * holds there, running the field as retail runs setup fields. */
        const bool level = turn->dispatch.lockstep && i != REF && !turn->ref->asked &&
                           m->last.race_clock != UINT32_MAX && turn->ref->last.race_clock != UINT32_MAX &&
                           m->last.race_clock >= turn->ref->last.race_clock;
        turn->dispatch.parked[i] =
            i != REF && m->seam == turn->dispatch.met &&
            (m->wait || level || (restarting ? turn->ref->last.restarts <= m->last.restarts : phase == PHASE_LINE));
        turn->dispatch.holding[i] = turn->dispatch.parked[i] && phase == PHASE_LINE;
        m->wait = false;
        m->asked = !turn->dispatch.parked[i];
    }
    /* Only a resume word can leave a race tape's blind pause. Keep the
     * worker clock and pad history exact, but don't send those scenes or
     * rasterize Classic for them. Resume requests get the normal picture. */
    turn->field.blind_idle = host->topology.solo_game && !host->paused && !player->watch_stopping &&
                       (player->watched || (turn->replay.playing && player->race_demo)) &&
                       turn->ref->last.phase == PHASE_RACE && turn->ref->last.halt == 1 && !turn->ref->cursor.resume;
    const bool seeking = player->timeline.seek && turn->ref->entered && turn->ref->cursor.words < player->timeline.seek;
    /* Refill the display queue and both feedback pages before landing.
     * Each tick can span two fields plus the detached input samples. */
    turn->dispatch.skip_view = seeking && player->timeline.seek - turn->ref->cursor.words > 6 * (turn->race_steps + 2);
    turn->dispatch.scene_publish =
        !seeking &&
        (display->r_diagnostic || (turn->independent && !turn->field.blind_idle && !host->topology.no_renderer));
#ifdef SHIP_LAB
    if (host->cli.lab_trace) {
        turn->dispatch.skip_view = true;
        turn->dispatch.scene_publish = false;
    }
#endif
    /* Acknowledge a hotkey on the existing picture before changing banks. */
    if (turn->switchable && turn->dispatch.capture_classic != turn->use_classic) display->changing_bank = true;
    const bool need_hash = host->cli.record || player->demo_checks || diag->audit;
    turn->dispatch.classic_checkpoints =
        host->topology.solo_game && turn->dispatch.capture_classic && turn->dispatch.scene_publish && need_hash &&
        turn->classic_distance == SCENE_DRAW_CLASSIC && host->classic->fps == R_FPS_PAL;
    turn->dispatch.legacy_checkpoints = need_hash && !turn->dispatch.classic_checkpoints;
    if ((turn->dispatch.scene_publish || !turn->scene_capture) && (!host->topology.solo_game || !turn->independent))
        turn->dispatch.scene_picture = LINK_PICTURE_RGB;
    /* Decoupled: the others take a field only on the turn after G's
     * crossed one, so its detached race samples run between their fields. */
    if (turn->live_decoupled && host->machines[host->topology.sim_machine].asked &&
        host->machines[host->topology.sim_machine].last.race_tick)
        for (int i = 0; i < host->topology.count; i++)
            if (i != host->topology.sim_machine) host->machines[i].asked = false;
    /* The reference's line or restart, seen this turn, releases a parked
     * machine in the same turn: its start and first update run on the pad
     * the reference's first update reads. A machine holding at its line
     * is asked then too, holding on unless released. */
    memset(turn->dispatch.release, 0, sizeof turn->dispatch.release);
}

bool host_send(Host *host, HostTurn *turn, int pass)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    if (pass) {
        /* E's start (8012324c) runs in its line turn, or in the turn
         * before for a recorded `begun` start: G then takes its start
         * and update-0 samples in that turn, with E's, and holds once
         * more for the line. */
        const bool ref_start =
            turn->ref->asked && turn->ref->last.start_frame && turn->ref->last.start_frame == turn->ref->last.frame;
        const bool ref_line = turn->ref->last.phase == PHASE_RACE && turn->ref->part != DEMO_RACE;
        bool any = false;
        for (int i = 0; i < host->topology.count; i++) {
            const Machine *m = &host->machines[i];
            const bool begun =
                ref_start && host->cli.replay && m->last.starts && demo_race_begun(player->played, m->last.starts - 1);
            turn->dispatch.release[i] = turn->dispatch.parked[i] &&
                               (m->part == DEMO_RACE ? turn->ref->last.restarts > m->last.restarts : ref_line || begun);
            any = any || turn->dispatch.release[i] || turn->dispatch.holding[i];
        }
        if (!any) return false;
    }
    for (int i = 0; host->running && i < host->topology.count; i++) {
        Machine *m = &host->machines[i];
        if (pass ? !turn->dispatch.release[i] && !turn->dispatch.holding[i] : !m->asked) continue;
        m->asked = true;
        LinkOriginal original = {0};
        const uint32_t replayed = m->cursor.settings.flags;
        const unsigned steps =
            turn->replay_rate ? (replayed & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT : turn->race_steps;
        const bool early_race =
            turn->replay_rate ? (replayed & LINK_SETTINGS_INPUT_LAG) && !(replayed & LINK_SETTINGS_INPUT_LAG_ORIGINAL)
                              : turn->reduce_lag;
        if (turn->replay.playing && player->exact_playback) {
            original = player->played_original;
        } else if (turn->replay.settings_available) {
            original = host->cfg.original;
            original.present |= LINK_ORIGINAL_KEEP;
        }
        const uint32_t watch_command =
            (turn->replay.restart_viewer || (turn->replay.watch_requested && player->watched))
                ? player->post_race ? LINK_RACE_FROM_GRID
                                    : LINK_RACE_ENTER | LINK_RACE_BROWSER |
                                          (demo_pads(turn->replay.playback) == 2 ? LINK_RACE_SECOND_PAD : 0)
            : player->watched       ? LINK_RACE_BLIND | (player->watch_stopping ? LINK_RACE_STOP : 0)
            : turn->replay.watch_requested ? LINK_RACE_REJECT
                                    : 0;
        LinkAsk ask = {
            .pad = m->sent,
            .controllers = m->controllers,
            .start = host->cli.replay ? demo_race_start(player->played, m->starts) : (LinkStart){0},
            .late = host->cli.replay && demo_race_late(player->played, m->starts),
            .begun = host->cli.replay && demo_race_begun(player->played, m->starts),
            .early = host->cli.replay ? demo_race_early(player->played, m->starts) : LINK_EARLY_NONE,
            .early_restart =
                host->cli.replay ? demo_restart_early(player->played, m->last.restarts + 1) : LINK_EARLY_NONE,
            .second = host->cli.replay ? demo_race_second(player->played, m->starts) : LINK_SECOND_NONE,
            .second_restart =
                host->cli.replay ? demo_restart_second(player->played, m->last.restarts + 1) : LINK_SECOND_NONE,
            .spu_state = diag->semantic_any && i == REF && m->part == DEMO_RACE && m->race_k == 0,
            .dev = player->watched ? player->watch_stopping
                                         ? 0
                                         : m->sent_dev & (DEV_AUTOPILOT | DEV_RESCUE | DEV_WARP_BITS(15) |
                                                          DEV_PICKUP_BITS(15) | DEV_UNPLUG_MASK)
                                   : m->sent_dev | HOST_DEV(host, ask[i]),
            .hold = pass && turn->dispatch.holding[i] && !turn->dispatch.release[i],
            .e_digital = m->kind != MACHINE_G ? turn->e_digital : 0,
            .scene_distance = turn->scene_capture && i == display->scene_machine
                                  ? (turn->dispatch.capture_classic ? turn->classic_distance
                                     : host->topology.mirror_r      ? 0
                                                                    : host->r_profile->draw_distance)
                                  : 0,
            .scene_picture = turn->dispatch.scene_picture,
            .scene_flags = (early_race ? LINK_SCENE_EARLY_RACE : 0) | (turn->live_solo_r ? LINK_SCENE_EARLY_PAUSE : 0) |
                           (turn->scene_capture && !turn->dispatch.scene_publish ? LINK_SCENE_DEFER : 0) |
                           (turn->dispatch.skip_view ? LINK_SCENE_SEEK : 0) |
                           (turn->dispatch.legacy_checkpoints ? LINK_SCENE_CHECKPOINTS : 0) |
                           (turn->profiling ? LINK_SCENE_PROFILE : 0),
            .race_steps = steps,
            .music_seed = player->music_seed,
            .music_sources = turn->replay.settings_available ? turn->music_sources : 0,
#ifndef __EMSCRIPTEN__
            .music_picker = turn->replay.settings_available ? host->music_setup.picker : (LinkMusicPicker){0},
#endif
#ifdef SHIP_RELEASE
            .update = turn->replay.settings_available ? host->update.page : 0,
#endif
            .menu_tap = turn->replay.playing ? m->cursor.menu_tap : turn->field.menu_tap,
            .settings = turn->replay_rate && (!player->watch_stopping || turn->replay.watch_requested)
                            ? m->cursor.settings
                            : turn->field.settings,
            .input_menu = turn->replay.playing && player->exact_playback && m->cursor.input_menu ? *m->cursor.input_menu
                          : turn->field.action_menu || turn->field.menu_hints
                              ? turn->field.input_menu
                              : (LinkInputMenu){.disc = turn->disc_status},
            .original = original,
            .race_demo = watch_command                               ? watch_command
                         : player->race_demo && turn->replay.playing ? m->entered   ? LINK_RACE_BLIND
                                                                       : m->last.ok ? 0
                                                                                    : LINK_RACE_ENTER
                         : (player->capture_races && !turn->replay.playing) || player->indexed_session
                             ? LINK_RACE_CAPTURE | player->save_status
                             : 0,
            .rewind = turn->replay.rewind_word,
            .resume = turn->replay.playing && m->cursor.resume ? *m->cursor.resume : (LinkRaceResume){0},
            .adapters = turn->adapter_prompt};
        ask.race_demo |= player->race_view;
        if (player->post_race && player->watch_stopping) ask.race_demo |= player->save_status;
        if (player->capture_races && !player->manual_native &&
            (!turn->replay.playing || turn->replay.restore_start || player->timeline.loading))
            ask.race_demo |= LINK_RACE_KEEP_GRID;
        /* Explicit recordings and playback must not draw local track
         * metadata. Background race capture leaves live play alone. */
        if (host->cli.record || host->cli.replay || player->watched) ask.race_demo |= LINK_RACE_HIDE_MUSIC_TITLE;
        bool history = player->profile_history || turn->replay.time_enabled || turn->replay.viewer;
#ifdef SHIP_LAB
        host->dev->ask[i] = 0;
        if (player->lab || host->cli.lab_trace) ask.race_demo |= LINK_RACE_LAB;
        if (turn->replay.branch) ask.race_demo |= LINK_RACE_BRANCH;
        /* Keep the future and race eligibility. history_input replaces BLIND
         * with the original live flags before executing the stored requests. */
        if (player->review_origin && ask.rewind) ask.race_demo |= LINK_RACE_BLIND;
        /* A case can't seek behind its fork. Keep only enough lead-in
         * for two complete PAL checkpoint intervals and scene refill. */
        if (player->lab)
            history = turn->replay.viewer && m->cursor.words + 64 >= player->lab->cases[player->lab->index].fork;
#endif
        if (history) ask.race_demo |= LINK_RACE_HISTORY;
        if (turn->replay.restore_start || (!turn->replay.playing && player->timeline.practice))
            ask.race_demo |= LINK_RACE_PRACTICE;
        memcpy(ask.text, turn->replay.playing ? m->cursor.text : turn->field.text, sizeof ask.text);
        const bool enter = (ask.race_demo & LINK_RACE_ENTER) != 0;
        const LinkRaceSetup *setup = player->watched ? demo_race_setup(player->watched) : player->race_setup;
        const bool mirror = host->topology.mirror_r && i == host->topology.sim_machine;
        for (unsigned copy = 0; copy <= (unsigned)mirror; copy++) {
            Machine *target = copy ? display->scene_source : m;
            if (copy) {
                ask.scene_distance = host->r_profile->draw_distance;
                ask.scene_flags &= ~(LINK_SCENE_CLASSIC_PAL | LINK_SCENE_CHECKPOINTS);
                ask.scene_picture = LINK_PICTURE_NONE;
                ask.spu_state = 0;
            }
            if ((turn->use_r || host->topology.no_renderer) && target == display->scene_source &&
                (host->topology.mirror_r || !picture_on_view(&host->cfg.view, -1, host->topology.sim_machine)))
                ask.race_demo |= LINK_RACE_DIRECTOR_CLEARANCE;
            if (ask.scene_distance == turn->classic_distance && host->classic->fps == R_FPS_PAL)
                ask.scene_flags |= LINK_SCENE_CLASSIC_PAL;
            if (timing->ticket.ready && timing->ticket.due_ns) {
                MachineThread *worker = target->thread;
                worker->ports = turn->poll_gamepads ? host->topology.pad_count : 0;
                if (turn->poll_gamepads)
                    worker->gamepads = (HostInputs){.cfg = &host->cfg,
                                                    .pads = controls->gamepads,
                                                    .count = controls->gamepad_slots,
                                                    .route = &controls->route};
                if (worker->profile_overlap) SDL_SetAtomicInt(&worker->started, 0);
                worker->not_before_ns = timing->ticket.due_ns;
            }
            if (!io_full(target, &ask, sizeof ask, true) ||
                (enter && (!io_full(target, (void *)setup, sizeof *setup, true) ||
                           !io_full(target, (void *)demo_race_ghost(player->watched ? player->watched : player->played),
                                    setup->ghost_bytes, true)))) {
                log_printf(stderr, LOG_DIFFERENCE, "[%s] the machine went away\n", target->name);
                host->running = false;
                host->failed = true;
                break;
            }
        }
    }
    return true;
}
