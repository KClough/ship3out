/* Ship3out runs the game (G) in a thread or, with --g-process or beside
 * a PSX guest, in a separate process. E (retail) and P (the PSX port)
 * each own a core. Compare their gameplay at matching simulation updates.
 * Legacy (L), Classic (C) and Remastered (R) are views of G. When a replay
 * uses separate C and R workers, their gameplay must stay identical. */

#define _GNU_SOURCE
#include "host/audio.h"
#ifdef SHIP_LAB
#include "lab/harness.h"
#include "lab/bookmark_controls.h"
#endif
#include "host/stages.h"
#include <SDL3/SDL_main.h>

/* Run one request/reply pair, plus the optional release of machines parked
 * at a race seam. A reserved draw must finish before receive can overwrite
 * the scene bank. No extra scene copy or input poll is needed. */
static bool host_exchange(Host *host, HostTurn *turn)
{
    PresentTicket *ticket = &host->timing.ticket;
    for (int pass = 0; host->running && pass < 2; ++pass) {
        if (!host_send(host, turn, pass)) break;
        if (host->running && ticket->ready) {
            ticket->ready = false;
            turn->overlapping = true;
            turn->blend_ns = ticket->blend_ns;
            turn->present_period = ticket->period;
            if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_MACHINE, turn->perf_mark);
            if (!host_draw(host, turn) || !host->running) return false;
            if (turn->paced) turn->turn_ns = SDL_max(SDL_GetTicksNS(), turn->sample_ns);
            turn->overlapping = false;
#ifdef __SWITCH__
            /* The retained picture consumed this swapchain opportunity. */
            turn->present_ready = 0;
#endif
            if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_COMPOSE, turn->perf_mark);
        }
        host_receive(host, turn, pass);
    }
    if (!host->running) return false;
#ifdef SHIP_LAB
    dev_received(host->dev, host->machines, host->topology.count);
#endif
    return true;
}

static TurnResult host_advance(Host *host, HostTurn *turn)
{
    if (!turn->advance) {
        if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_INPUT, turn->perf_mark);
        return TURN_PROCEED;
    }
    host_prepare_settings(host, turn);
    host_sample_input(host, turn);
    host_route_inputs(host, turn);
    if (!host_exchange(host, turn)) return TURN_STOP;
    if (turn->replay.rewind_word) {
        if (host_restore_playback(&host->player, turn->ref, &turn->replay, HOST_DEV(host, on))) return TURN_PROCEED;
        host->failed = true;
        return TURN_STOP;
    }
    if (!host_sync(host, turn) || !host_compare(host, turn)) return TURN_STOP;
    if (!host_record(&host->player, turn->ref, &turn->field, &host->cfg, host->topology.pad_count,
                     HOST_DEV(host, loads))) {
        host->failed = true;
        return TURN_STOP;
    }
    host_check_replay(host, turn);
    return host_finish_playback(host, turn);
}

static void host_run(Host *host)
{
    while (host->running) {
        HostTurn turn;
        turn.ref = &host->machines[REF];
        if (!host_poll_events(host, &turn)) break;
        host_hotkeys(host, &turn);
        const TurnResult view = host_select_view(host, &turn);
        if (view == TURN_STOP) break;
        if (view == TURN_SKIP) continue;
#ifdef SHIP_LAB
        if (host->dev->on) bookmark_commands(host, &turn);
#endif
        if (!host_playback_controls(host, &turn) || !host_menu(host, &turn)) break;
        host_feedback(host, &turn);
        host_schedule(host, &turn);

        const TurnResult result = host_advance(host, &turn);
        if (result == TURN_STOP) break;
        if (result == TURN_SKIP) continue;
        if (host_present_due(host, &turn) && !host_draw(host, &turn)) break;
        host_pace(host, &turn);
    }
}

int main(int argc, char **argv)
{
    Host host = {0};
    int status = host_configure(&host, argc, argv);
    if (status >= 0) return status;
    status = host_plan_session(&host);
    if (status >= 0) return status;
    status = host_prepare_storage(&host);
    if (status >= 0) return status;
    status = host_start_workers(&host);
    if (status >= 0) return status;
    status = host_start_media();
    if (status >= 0) return status;
    status = host_open_window(&host);
    if (status >= 0) return status;
    status = host_start_playback(&host);
    if (status >= 0) return status;
    status = host_start_runtime(&host);
    if (status >= 0) return status;

    host_run(&host);
    return host_finish(&host);
}
