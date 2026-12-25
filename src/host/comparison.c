#define _GNU_SOURCE
#include "capture.h"
#include "comparison.h"
#include "profile.h"
#include "receive.h"
#include "stages.h"
#include "window.h"
#include "wipe/log.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

/* Every line about one machine carries its initial, so a log the two wrote
 * together can be read, and filtered, by machine. */
char tag_of(const Machine *m)
{
    return (char)toupper((unsigned char)m->name[0]);
}

bool host_compare(Host *host, HostTurn *turn)
{
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    /* The race frame each picture shows; a machine held this turn still
     * shows its last. */
    uint32_t ref_k = turn->ref->race_k - !turn->ref->asked;
    if (diag->audit && turn->ref->asked) {
        const LinkFrame *f = &turn->ref->last;
        diag->physics_ns += f->cpu_profile.physics_ns;
        diag->physics_steps += f->physics_steps;
        if (f->semantic_bytes) {
            diag->sample_crc = SDL_crc32(diag->sample_crc, turn->ref->semantic, f->semantic_bytes);
            if (fwrite(&f->semantic_bytes, 4, 1, diag->audit) != 1 ||
                fwrite(turn->ref->semantic, 1, f->semantic_bytes, diag->audit) != f->semantic_bytes) {
                perror(diag->audit_path);
                host->failed = true;
                return false;
            }
        }
        if (turn->ref->part == DEMO_RACE && turn->ref->sent_phase == PHASE_RACE && !f->race_tick) {
            if (!verification_hash(turn->ref)) {
                host->failed = true;
                return false;
            }
            printf("race-picture %u %u %u %u %u %u %016" PRIx64 "\n", (unsigned)turn->ref->seam, ref_k, f->loading,
                   f->halt, f->width, f->height, turn->ref->hash);
        }
    }

    phase_split(PHASE_DBG_SYNC);
    for (int i = 0; i < host->topology.count; i++) {
        const Machine *m = &host->machines[i];
        if (!m->asked || !picture_on_view(&host->cfg.view, display->focus, i) ||
            !in_frames(host->cli.ranges, host->cli.range_count, m->last.frame))
            continue;
        if (!write_shot(diag->shot_dir, m, scanout_name(m))) diag->shot_failed = true;
    }

    phase_split(PHASE_DBG_COMPARE);
    if (turn->dispatch.lockstep && !host->cli.decoupled) {
        for (int c = 1; c < host->topology.count; c++) {
            Machine *cand = &host->machines[c];
            uint32_t cand_k = cand->race_k - !cand->asked;
            if (ref_k != cand_k) continue;
            const bool menu = turn->ref->last.halt || cand->last.halt;
            if (menu != diag->menu_up[c]) {
                diag->menu_up[c] = menu;
                log_printf(stdout, LOG_NEUTRAL,
                           menu ? "%s or %s has a race menu up at race frame %u; pictures are not compared\n"
                                : "%s and %s left the race menu at race frame %u; comparing pictures again\n",
                           cand->name, turn->ref->name, ref_k);
            }
            if (menu) continue;
            /* User-approved: after a load the display keeps the loading
             * screen until the race's first picture is flipped to, and the
             * two machines get there at different race frames. */
            const bool loading = turn->ref->last.loading || cand->last.loading;
            if (loading != diag->loading_up[c]) {
                diag->loading_up[c] = loading;
                log_printf(stdout, LOG_NEUTRAL,
                           loading ? "%s or %s shows the loading screen at race frame %u; pictures are not compared\n"
                                   : "%s and %s show the race from race frame %u; comparing pictures\n",
                           cand->name, turn->ref->name, ref_k);
            }
            if (loading) continue;
            const bool ep = (turn->ref->kind == MACHINE_E && cand->kind == MACHINE_P) ||
                            (turn->ref->kind == MACHINE_P && cand->kind == MACHINE_E);
            bool same = turn->ref->last.width == cand->last.width && turn->ref->last.height == cand->last.height;
            const char *how = "a different picture";
            if (ep) {
                const Machine *e = &host->machines[host->topology.e_machine],
                              *p = &host->machines[host->topology.p_machine];
                const bool cropped = !same && pal_scanout_pair(e, p);
                if (cropped) diag->pal_scanouts++;
                if (same || cropped)
                    same = compare_pixels(&diag->psx_pixels, e, p->rgb, p->last.width, cropped ? 508 : e->last.width,
                                          diag->desync_dir);
                else how = "a different size";
            } else if (same) {
                if (!verification_hash(turn->ref) || !verification_hash(cand)) {
                    log_printf(stderr, LOG_DIFFERENCE, "cannot verify machine scanouts at race frame %u\n", ref_k);
                    host->failed = true;
                    break;
                }
                same = turn->ref->hash == cand->hash;
            } else how = "a different size";
            diag->compared[c]++;
            if (diag->semantic[c]) semantic_picture(diag->semantic[c], (uint32_t)turn->ref->seam, ref_k, same, stdout);
            if (!same) {
                if (!diag->different[c]++) {
                    log_printf(stdout, LOG_DIFFERENCE,
                               "%s parted company with %s at race frame %u (frames %u and %u): %s\n", cand->name,
                               turn->ref->name, ref_k, turn->ref->last.frame, cand->last.frame, how);
                }
                diag->last_different[c] = ref_k;
                if (!diag->picture_diverged[c]) {
                    diag->picture_diverged[c] = true;
                    diag->desync_from[c] = ref_k;
                    diag->desyncs[c]++;
                    /* Pixel masks capture the first comparable E/P mismatch.
                     * A different presentation cadence can disagree every
                     * other field; don't write gigabytes of duplicate pairs. */
                    if (!ep || diag->desyncs[c] == 1)
                        desync_shoot(diag->desync_dir, ++diag->desync_episodes, turn->ref, cand, ref_k);
                }
            } else if (diag->picture_diverged[c]) {
                diag->picture_diverged[c] = false;
                log_printf(stdout, LOG_MATCH,
                           "%s and %s have the same picture again at race frame %u; desync %u spanned %u frames\n",
                           cand->name, turn->ref->name, ref_k, diag->desyncs[c], ref_k - diag->desync_from[c]);
            }
        }
        if (host->failed) return false;
    }
    return true;
}

void host_check_replay(Host *host, const HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostDiagnostics *diag = &host->diag;

    for (int i = 0; i < host->topology.count; i++) {
        Machine *m = &host->machines[i];
        uint64_t want;
        if (!turn->replay.playing || !player->demo_checks || player->watched || !m->asked) continue;
        if (player->exact_playback) {
            if (!demo_check(player->played, &m->cursor, m->cursor.words, &want)) continue;
        } else {
            if (m->part != DEMO_RACE || m->sent_phase != PHASE_RACE ||
                !demo_check(player->played, &m->cursor, m->race_k, &want))
                continue;
        }
        if (!player->exact_playback && m->last.halt) {
            diag->checks_menu[i]++;
            continue;
        }
        diag->checks_seen[i]++;
        if (!verification_hash(m)) {
            log_printf(stderr, LOG_DIFFERENCE, "[%c] missing classic picture hash at frame %u\n", tag_of(m),
                       m->last.frame);
            diag->checks_bad[i]++;
            continue;
        }
        if (player->rerecord && i == REF) demo_record_check(player->recording, turn->field.recorded_word, m->hash);
        if (!host->cli.no_verify && want != m->hash && !diag->checks_bad[i]++)
            log_printf(stdout, LOG_DIFFERENCE, "[%c] demo: does not match the recording at race frame %u (frame %u)\n",
                       tag_of(m), m->race_k, m->last.frame);
    }

    /* Race frames count racing turns: restart setup, whose length is the
     * machine's own, is not one, as the setup before the line is not. */
    for (int i = 0; i < host->topology.count; i++) {
        Machine *m = &host->machines[i];
        const bool racing = m->part == DEMO_RACE && m->last.phase == PHASE_RACE;
        if (!m->asked) {
            /* Parked ahead, it spends this race frame with the reference. */
            if (turn->dispatch.parked[i] && racing) m->race_k++;
            continue;
        }
        /* A candidate catching up repeats this race frame next turn. */
        if (racing && !m->catch_up && !m->last.race_tick) m->race_k++;
        LinkPhase phase = (LinkPhase)m->last.phase;
        bool to_race = phase == PHASE_RACE && m->part != DEMO_RACE;
        bool to_menu = phase == PHASE_MENU && m->part == DEMO_RACE;
        if (!to_race && !to_menu && m->part == DEMO_BOOT) {
            if (m->settle > 0) to_menu = --m->settle == 0;
            else if (m->settle < 0 && phase == PHASE_MENU) m->settle = MENU_SETTLE;
        }
        if (!to_race && !to_menu) continue;
        DemoPart part = to_race ? DEMO_RACE : DEMO_MENU;
        m->seam++;
        m->part = part;
        m->race_k = 0;
        m->resuming = false;
        m->late_poll = false;
        if (to_race) {
            m->line_frame = m->last.frame;
            m->line_clock = m->last.race_clock;
            printf("[%c] reached the line on its frame %u\n", tag_of(m), m->last.frame);
        } else {
            printf("[%c] is at the menu on its frame %u\n", tag_of(m), m->last.frame);
        }
        if (host->cli.replay && !player->exact_playback) demo_enter(player->played, &m->cursor, part);
        if (player->record_legacy && i == REF) {
            demo_record_part(player->recording, part, m->last.frame, m->last.race_clock,
                             m->kind == MACHINE_E && m->starts ? &m->last.start : NULL);
            /* E's start (8012324c) runs in its line turn or, when the
             * first update's work before its clock crosses a blank, the
             * turn before. Earlier is not modelled. */
            if (to_race && m->last.start_frame && m->last.start_frame != m->last.frame) {
                if (m->last.start_frame + 1 != m->last.frame) {
                    fprintf(stderr, "[%c] race start on frame %u, %u frames before its line: not modelled\n", tag_of(m),
                            m->last.start_frame, m->last.frame - m->last.start_frame);
                    abort();
                }
                demo_record_begun(player->recording);
            }
        }
    }
    int seam_now = turn->ref->seam;
    if (host->topology.pair && seam_now > turn->dispatch.met) {
        const Machine *odd = NULL;
        for (int i = 1; i < host->topology.count; i++)
            if ((!diag->compare_psx || host->machines[i].seam == seam_now) &&
                host->machines[i].part != turn->ref->part) {
                odd = &host->machines[i];
                break;
            }
        if (odd)
            log_printf(stdout, LOG_DIFFERENCE, "%s and %s went different ways at seam %d\n", turn->ref->name, odd->name,
                       turn->ref->seam);
        else if (diag->compare_psx && host->machines[host->topology.p_machine].seam < seam_now)
            printf("waiting for P at seam %d\n", seam_now);
        else if (turn->ref->part == DEMO_RACE)
            printf(host->cli.decoupled ? "at the line; side by side, not compared\n"
                   : host->topology.count == 2  ? "both at the line; comparing every frame\n"
                                       : "all at the line; comparing every frame\n");
        else printf(host->topology.count == 2 ? "both at the menu; carrying on\n" : "all at the menu; carrying on\n");
        /* The clock each machine reached the line with is pre-race state,
         * so its difference is part of the pre-race reporting. */
    }
}
