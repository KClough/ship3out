#define _GNU_SOURCE
#include "capture.h"
#include "comparison.h"
#include "profile.h"
#include "receive.h"
#include "stages.h"
#include "window.h"
#include "wipe/dev.h"
#include "wipe/log.h"
#include <stdio.h>
#include <string.h>

/* The race clock counts 4 an update. From the turn a race began on, its
 * second update started on the next turn and its third on the one after,
 * not two later: G cannot time that (machine_main.c), so it is
 * recorded. */
static bool third_update_early(uint32_t begin, uint32_t next, uint32_t after)
{
    return begin / 4 <= 1 && next / 4 == 2 && after / 4 == 3;
}

/* From the turn a race began on (its first update's), its second update
 * started two turns later, not on the next, and its third on the one after. */
static bool second_update_late(uint32_t begin, uint32_t next, uint32_t after)
{
    return begin / 4 == 1 && next / 4 == 1 && after / 4 == 2;
}

/* An early race or restart: whether E's second update committed its sound
 * with the first's, `sounds` being E's sound updates on race frame 0 (or the
 * frame after a restart). Recorded for G, checked against a recording. */
static void race_early(const Machine *m, Demo *recording, const Demo *played, uint32_t restart, uint32_t sounds)
{
    static const char *const names[] = {"none", "same field", "next field"};
    const uint32_t early = m->kind != MACHINE_E || sounds >= 2 ? LINK_EARLY_SAME : LINK_EARLY_NEXT;
    if (recording) demo_record_early(recording, restart, early);
    if (!played || m->kind != MACHINE_E) return;
    const uint32_t recorded = restart ? demo_restart_early(played, restart) : demo_race_early(played, m->starts - 1);
    if (recorded != early)
        log_printf(stdout, LOG_DIFFERENCE, "[%c] demo: the recording's early second update is %s, E's %s\n", tag_of(m),
                   names[recorded], names[early]);
}

/* A race or restart whose second update came a field late: whether that
 * field passed after E's second update sample, `updates` being E's update
 * samples (80123250) on race frame 0 (or the frame after a restart). */
static void race_second(const Machine *m, Demo *recording, const Demo *played, uint32_t restart, uint32_t updates)
{
    static const char *const names[] = {"none", "after its sample", "before its sample"};
    const uint32_t second = m->kind != MACHINE_E || updates ? LINK_SECOND_CLOCK : LINK_SECOND_SAMPLE;
    if (recording) demo_record_second(recording, restart, second);
    if (!played || m->kind != MACHINE_E) return;
    const uint32_t recorded = restart ? demo_restart_second(played, restart) : demo_race_second(played, m->starts - 1);
    if (recorded != second)
        log_printf(stdout, LOG_DIFFERENCE, "[%c] demo: the recording's late second update field is %s, E's %s\n",
                   tag_of(m), names[recorded], names[second]);
}

bool host_sync(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    for (int i = 0; i < host->topology.count; i++) {
        Machine *m = &host->machines[i];
        if (!m->asked || m->last.starts == m->starts) continue;
        uint32_t n = m->starts++;
        /* G reports only the count: it has no retail start words,
         * and takes the recorded page parity at race entry. */
        if (m->kind != MACHINE_E) continue;
        LinkStart got = m->last.start, want = host->cli.replay ? demo_race_start(player->played, n) : got;
        char text[DEMO_START_TEXT];
        demo_start_text(text, &got);
        printf("[%c] entered race %u with start %s\n", tag_of(m), n, text);
        if (!want.instructions_lo && !want.instructions_hi) {
            log_printf(
                stdout, LOG_WARNING,
                "[%c] demo: race %u's `sync race` has no start (E's entry): it runs on the machine's own clocks\n",
                tag_of(m), n);
        } else {
            /* E has no guest instruction counter to compare with G's
             * work clock; its words and its own recording still
             * have to agree. */
            if (host->machines[REF].kind == MACHINE_E) {
                got.instructions_lo = got.instructions_hi = 0;
                want.instructions_lo = want.instructions_hi = 0;
            }
            if (!memcmp(&got, &want, sizeof got)) continue;
            if (m == turn->ref && m->kind == MACHINE_E) {
                /* The demo's start words are the recording machine's
                 * pre-race loading state. E is the oracle, so a
                 * different loading state is not an E failure. The race
                 * inputs and every semantic boundary after the line stay
                 * compared. */
                demo_start_text(text, &want);
                log_printf(stdout, LOG_WARNING,
                           "[%c] demo: race %u's recorded start words differ from E's pre-race state: %s\n", tag_of(m),
                           n, text);
                continue;
            }
            diag->starts_bad = true;
            demo_start_text(text, &want);
            log_printf(stdout, LOG_DIFFERENCE, "[%c] demo: race %u was not entered as recorded: start %s\n", tag_of(m),
                       n, text);
        }
    }
    if (diag->psx) {
        if (turn->ref->asked) psx_compare_feed(diag->psx, 0, &turn->ref->last, turn->ref->psx);
        const Machine *port = &host->machines[host->topology.p_machine];
        if (port->asked) psx_compare_feed(diag->psx, 1, &port->last, port->psx);
    }
    for (int c = 1; c < host->topology.count; c++) {
        Semantic *sem = diag->semantic[c];
        if (!sem) continue;
        const Machine *cand = &host->machines[c];
        for (int side = 0; side < 2; side++) {
            const Machine *m = side ? cand : turn->ref;
            if (!m->asked) continue;
            semantic_feed(sem, side, m->semantic, m->last.semantic_bytes, stdout);
            /* Sound from the line on, keyed by the race's seam and its place in it. */
            if (m->part != DEMO_RACE) continue;
            if (!side && m->last.spu_state_bytes)
                semantic_spu_state(sem, (uint32_t)m->seam, m->spu_state, m->last.spu_state_bytes, stdout);
            semantic_spu(sem, side, (uint32_t)m->seam, m->spu_writes, m->last.spu_writes, m->last.spu_uploads, stdout);
            semantic_sound(sem, side, SEM_OUT_SAMPLES, (uint32_t)m->seam, m->pcm[SRC_SPU], m->last.spu_frames, stdout);
            semantic_sound(sem, side, SEM_OUT_MUSIC, (uint32_t)m->seam, m->pcm[SRC_CD], m->last.cd_frames, stdout);
            semantic_sound(sem, side, SEM_OUT_MUSIC, (uint32_t)m->seam, m->pcm[SRC_XA], m->last.xa_frames, stdout);
        }
    }

    phase_split(PHASE_DBG_WAIT);
    if (turn->profiling) {
        const uint64_t now = SDL_GetTicksNS();
        osd_add(&host->osd, PERF_DECODE, turn->decode_ns);
        osd_add(&host->osd, PERF_MACHINE, now - turn->perf_mark - turn->decode_ns);
        turn->perf_mark = now;
    }
    turn->final_frame = !turn->race_sample && host->frames + 1 == host->cli.frames;
    turn->capture_frame =
        host->cli.range_count && display->scene_machine >= 0 && !turn->race_sample &&
        host->machines[display->scene_machine].asked &&
        in_frames(host->cli.ranges, host->cli.range_count, host->machines[display->scene_machine].last.frame);
    if (turn->sparse_classic && (turn->capture_frame || (host->cli.shot && turn->final_frame)))
        turn->classic_raster = classic_scale(host->classic->resolution);
    /* Advance the PAL page and glow history even when presentation skips
     * a field. The window reuses this cached picture after verification. */
    if (turn->dispatch.classic_checkpoints && turn->ref->asked &&
        (display->classic_scene->field.head.flags & SCENE_FIELD_CLASSIC)) {
        const uint64_t start = turn->profiling ? SDL_GetTicksNS() : 0;
        if (!render_classic(&display->classic_cache, turn->ref, display->classic_scene, 1, true, host->classic->color,
                            turn->classic_raster, turn->classic_limit)) {
            log_printf(stderr, LOG_DIFFERENCE, "cannot render Classic at G frame %u\n", turn->ref->last.frame);
            host->failed = true;
            return false;
        }
        if (turn->profiling) turn->perf_mark += osd_split(&host->osd, PERF_RENDER, start) - start;
    }
    /* Compare each new Classic picture at its PAL endpoint, not
     * interpolated presents, repeated fields or shared RGB menus. */
    if (diag->check_classic && turn->sim->asked && (display->classic_scene->field.head.flags & SCENE_FIELD_CLASSIC) &&
        (display->classic_cache.serial != display->classic_scene->held ||
         display->classic_cache.epoch != display->classic_scene->resource_epoch)) {
        const LinkFrame *f = &turn->sim->last;
        if (!host->topology.dual_scene) display->classic_output->last = *f;
        const uint64_t start = turn->profiling ? SDL_GetTicksNS() : 0;
        const uint8_t *native;
        if (f->picture != LINK_PICTURE_RGB || !f->width || !f->height ||
            f->width != display->classic_output->last.width || f->height != display->classic_output->last.height ||
            !render_classic(&display->classic_cache, display->classic_output, display->classic_scene, 1, true,
                            host->classic->color, turn->classic_raster, turn->classic_limit) ||
            !(native = native_picture(display->classic_output))) {
            log_printf(stderr, LOG_DIFFERENCE, "cannot compare L and C at G frame %u\n", f->frame);
            host->failed = true;
            return false;
        }
        if (turn->profiling) {
            const uint64_t elapsed = SDL_GetTicksNS() - start;
            osd_add(&host->osd, PERF_RENDER, elapsed);
            turn->perf_mark += elapsed;
        }
        compare_pixels(&diag->classic_stats, turn->sim, native, turn->sim->last.width, turn->sim->last.width,
                       diag->desync_dir);
    }
    for (int i = 0; i < host->topology.count; i++) {
        Machine *m = &host->machines[i];
        if (!m->asked) continue;
        if (m->part != DEMO_RACE) continue;
        if (m->race_k == 0) {
            m->start_clock = m->last.race_clock;
            m->start_sounds = m->last.sound_updates;
            m->start_updates = m->last.updates;
            /* P waits for the full PAL interval after setup. If the
             * second poll hasn't run when the recording expects it,
             * delay the controller by a field, not the display. Pairs
             * and standalone runs must consume the same tape. */
            if (i == host->topology.p_machine && !m->start_updates && m->start_clock == m->line_clock &&
                (!player->played || demo_race_second(player->played, m->starts - 1) == LINK_SECOND_NONE)) {
                m->late_poll = true;
                m->input_delay = m->sent;
                m->delayed_controllers = m->controllers;
                m->unplug_delay = m->sent_dev & DEV_UNPLUG_MASK;
            }
            if (player->record_legacy && i == REF && !m->line_clock)
                demo_record_first(player->recording, m->start_clock);
        }
        Demo *const early_out = player->record_legacy && i == REF ? player->recording : NULL;
        const Demo *const early_in = host->cli.replay && !player->exact_playback ? player->played : NULL;
        if (m->race_k == 1 && third_update_early(m->line_clock, m->start_clock, m->last.race_clock))
            race_early(m, early_out, early_in, 0, m->start_sounds);
        if (m->race_k == 1 && second_update_late(m->line_clock, m->start_clock, m->last.race_clock))
            race_second(m, early_out, early_in, 0, m->start_updates);
        if (m->last.restarts != m->restarts) {
            m->restarts = m->last.restarts;
            m->resuming = true;
            m->resume_k = m->race_k;
            m->resume_clock[0] = m->last.race_clock;
        } else if (m->resuming && m->race_k == m->resume_k + 1) {
            m->resume_clock[1] = m->last.race_clock;
            m->resume_sounds = m->last.sound_updates;
            m->resume_updates = m->last.updates;
        } else if (m->resuming && m->race_k == m->resume_k + 2) {
            m->resuming = false;
            if (third_update_early(m->resume_clock[0], m->resume_clock[1], m->last.race_clock))
                race_early(m, early_out, early_in, m->restarts, m->resume_sounds);
            if (second_update_late(m->resume_clock[0], m->resume_clock[1], m->last.race_clock))
                race_second(m, early_out, early_in, m->restarts, m->resume_updates);
        }
        /* A real console keeps scanning out while its CPU works.
         * Compare guest state by update ordinal, pictures by PAL field. */
        if (i == host->topology.p_machine) continue;
        /* The game updates every second field. When its first race update
         * comes one field after race frame 0 rather than two, this frame is
         * race frame 2 and the recording's word for it is never given. */
        if (m->race_k == 1 && m->last.race_clock != m->start_clock) {
            m->race_k = 2;
            printf("[%c] its first race update came a field early; this is race frame 2\n", tag_of(m));
            if (host->cli.replay && !player->exact_playback && !demo_skip(player->played, &m->cursor))
                log_printf(stdout, LOG_DIFFERENCE, "[%c] demo: the recording changes input on the race frame skipped\n",
                           tag_of(m));
            if (early_out) {
                demo_record_dev(early_out, turn->field.legacy_dev); /* dev: */
                demo_record(early_out, m->sent_phase, m->sent_screen, turn->field.legacy_pad,
                            turn->field.legacy_controllers);
            }
            continue;
        }
        /* Slowest waits, by race clock: its update count. A reference
         * ahead waits a turn, which leaves its input unmoved, and the
         * candidate runs it as an extra field on its last pad, as after a
         * restart whose setup time G does not model. A candidate ahead,
         * as when the reference's update 0 comes a field after its line,
         * is parked a turn: it takes that turn's word but runs nothing. */
        const uint32_t clock = m->last.race_clock, ref_clock = turn->ref->last.race_clock;
        if (!turn->dispatch.lockstep || i == REF || !turn->ref->asked || m->race_k != turn->ref->race_k ||
            m->last.restarts != turn->ref->last.restarts || clock == UINT32_MAX || ref_clock == UINT32_MAX ||
            clock == ref_clock)
            continue;
        if (clock < ref_clock) m->catch_up = true;
        else m->wait = true;
        printf("[%c] %s the reference's race clock at race frame %u; %s waits\n", tag_of(m),
               m->catch_up ? "behind" : "ahead of", m->race_k, m->catch_up ? "the reference" : "it");
    }
    return true;
}
