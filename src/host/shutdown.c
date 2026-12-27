#define _GNU_SOURCE
#ifdef SHIP_MUSIC_PANEL
#include "../rgds_panel.h"
#endif
#include "activation.h"
#include "capture.h"
#include "comparison.h"
#include "gpu.h"
#ifdef SHIP_LAB
#include "../lab/harness.h"
#endif
#include "input.h"
#include "platform.h"
#include "player.h"
#include "profile.h"
#include "stages.h"
#include "window.h"
#include "worker.h"
#include "wipe/log.h"
#include "wipe/platform.h"
#include "../r/r_trace.h"
#include <stdio.h>
#include <stdlib.h>

int host_finish(Host *host)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

#ifdef __ANDROID__
    SDL_SetAtomicInt(&android_display_event, 0);
    if (host->timing.android_rate_set) android_set_frame_rate(0);
#endif
    if (diag->perf.file && !perf_capture_close(&diag->perf)) {
        log_printf(stderr, LOG_DIFFERENCE, "cannot write performance capture %s\n", host->cli.perf_csv);
        host->failed = true;
    }

    phase_report();
    if (host->cli.shot) {
        const ViewCell *cell = &host->cfg.view.cells[display->focus >= 0 ? display->focus : 0];
        const Machine *picture =
            cell->classic && display->classic_picture ? display->classic_picture : &host->machines[cell->machine];
        if (cell->r) {
            if (!display->r_gpu || !r_gpu_shot(display->r_gpu, host->cli.shot)) {
                log_printf(stderr, LOG_DIFFERENCE, "cannot write %s: %s\n", host->cli.shot,
                           display->r_gpu ? SDL_GetError() : "R is unavailable");
                diag->shot_failed = true;
            }
        } else if (!write_rgb_shot(host->cli.shot, picture)) {
            log_printf(stderr, LOG_DIFFERENCE, "cannot write %s\n", host->cli.shot);
            diag->shot_failed = true;
        }
    }
    for (int i = 0; i < host->topology.count; i++) {
        const LinkFrame *f = &host->machines[i].last;
        printf("[%c] %u frames, %llu %s\n", tag_of(&host->machines[i]), f->frame,
               (unsigned long long)f->instructions_lo | (unsigned long long)f->instructions_hi << 32,
               host->machines[i].kind == MACHINE_G ? "PAL clock ticks" : "core ticks");
    }
    if (diag->r_fields[0] || diag->r_fields[1] || diag->r_fields[2]) {
        printf("[G] %u scene fields, %u video, %u blank; %llu scene bytes, max %u; recorder %.1f ms; R draw submission "
               "%.1f ms;"
               " %u scenes dropped; %llu projections checked; %llu scanout RGB bytes while recording scenes\n",
               diag->r_fields[1], diag->r_fields[2], diag->r_fields[0], (unsigned long long)diag->r_bytes,
               diag->r_largest, diag->r_record_ns / 1e6, diag->r_draw_ns / 1e6, diag->r_dropped,
               (unsigned long long)diag->r_projection, (unsigned long long)diag->r_scene_rgb_bytes);
    }
    if (host->race_samples) printf("[G] %lu independent gameplay ticks\n", host->race_samples);
    if (host->player_substeps) printf("[G] %lu intermediate player physics steps\n", host->player_substeps);
    for (int c = 1; c < host->topology.count; c++) {
        if (diag->compared[c] && !diag->different[c])
            log_printf(stdout, LOG_MATCH, "%s vs %s: %u race frames compared, identical throughout\n",
                       host->machines[REF].name, host->machines[c].name, diag->compared[c]);
        else if (diag->compared[c])
            log_printf(stdout, LOG_DIFFERENCE,
                       "%s vs %s: %u race frames compared, %u different, the last at race frame %u\n",
                       host->machines[REF].name, host->machines[c].name, diag->compared[c], diag->different[c],
                       diag->last_different[c]);
    }
    if (diag->check_classic) {
        if (diag->classic_stats.different)
            log_printf(stdout, LOG_DIFFERENCE,
                       "L vs C: %u pictures compared, %u different, total differing pixels: %llu\n",
                       diag->classic_stats.compared, diag->classic_stats.different,
                       (unsigned long long)diag->classic_stats.pixels);
        else if (diag->classic_stats.compared)
            log_printf(stdout, LOG_MATCH, "L vs C: %u pictures compared, identical throughout\n",
                       diag->classic_stats.compared);
        else log_printf(stdout, LOG_NEUTRAL, "L vs C: no Classic pictures to compare\n");
    }
    bool semantic_ok = true;
    if (diag->psx) {
        semantic_ok = psx_compare_report(diag->psx, host->cli.replay && host->machines[REF].starts);
        if (diag->pal_scanouts)
            printf("E vs P: %u PAL pictures compared at 508x256 (E: 1 black padding column, P: 4 extra columns)\n",
                   diag->pal_scanouts);
        if (diag->psx_pixels.different)
            printf("E vs P: %llu differing pixels over %u mismatching pictures\n",
                   (unsigned long long)diag->psx_pixels.pixels, diag->psx_pixels.different);
        free(diag->psx);
    }
    if (diag->pattern)
        log_printf(stdout, LOG_NEUTRAL, "Presentation schedule: %u skipped, %u repeated, %u recreated\n", diag->dropped,
                   diag->repeated, (unsigned)diag->recreated);
    if (host->topology.check_mirror) {
        const bool mirror_ok = !host->failed && diag->mirror_samples[SEM_AT_SESSION_ENTER] &&
                               diag->mirror_samples[SEM_AT_START] && diag->mirror_samples[SEM_AT_UPDATE];
        semantic_ok = semantic_ok && mirror_ok;
        log_printf(stdout, mirror_ok ? LOG_MATCH : LOG_DIFFERENCE,
                   "C vs R: %u semantic starts and %u gameplay updates compared, %s\n",
                   diag->mirror_samples[SEM_AT_START], diag->mirror_samples[SEM_AT_UPDATE],
                   mirror_ok ? "identical throughout" : "FAILED");
        log_printf(stdout, LOG_NEUTRAL, "C vs R: semantic CRC32 %08x, %u presents\n", diag->mirror_crc,
                   diag->mirror_presents);
    }
    for (int c = 1; c < host->topology.count; c++)
        if (diag->semantic[c]) {
            semantic_finish(diag->semantic[c], stdout);
            semantic_report(diag->semantic[c], stdout, host->cli.verbose);
            semantic_ok = semantic_ok && semantic_passed(diag->semantic[c]);
            semantic_free(diag->semantic[c]);
        }
    if (diag->audit) {
        if (fclose(diag->audit)) {
            perror(diag->audit_path);
            host->failed = true;
        }
        printf("race-audit: semantic CRC32 %08x, %" PRIu64 " physics steps, %" PRIu64 " ns physics\n", diag->sample_crc,
               diag->physics_steps, diag->physics_ns);
    }
    bool replay_ok = true;
    if (host->cli.replay && !HOST_LAB_ACTIVE(player)) {
        for (int i = 0; i < host->topology.count; i++) {
            const uint32_t reached = diag->checks_seen[i] + diag->checks_menu[i];
            if (reached != player->demo_checks || !demo_over(player->played, &host->machines[i].cursor))
                log_printf(stdout, LOG_DIFFERENCE,
                           "[%c] demo: incomplete playback -- %u of %u checkpoints reached, %u mismatching\n",
                           tag_of(&host->machines[i]), reached, player->demo_checks, diag->checks_bad[i]);
            else if (host->cli.no_verify)
                printf("[%c] demo: completed input playback (picture verification disabled)\n",
                       tag_of(&host->machines[i]));
            else if (!player->demo_checks)
                printf("[%c] demo: completed input playback (no picture checkpoints recorded)\n",
                       tag_of(&host->machines[i]));
            else if (!diag->checks_seen[i])
                log_printf(stdout, LOG_DIFFERENCE, "[%c] demo: verified nothing -- no checkpoint was reached\n",
                           tag_of(&host->machines[i]));
            else if (!diag->checks_bad[i])
                log_printf(stdout, LOG_MATCH,
                           "[%c] demo: %u checkpoints, all matching the recording (%u under a race menu)\n",
                           tag_of(&host->machines[i]), diag->checks_seen[i], diag->checks_menu[i]);
            else
                log_printf(stdout, LOG_DIFFERENCE,
                           "[%c] demo: %u of %u checkpoints do not match the recording (%u under a race menu)\n",
                           tag_of(&host->machines[i]), diag->checks_bad[i], diag->checks_seen[i], diag->checks_menu[i]);
        }
        for (int i = 0; i < host->topology.count; i++)
            if (host->machines[i].cursor.skipped)
                log_printf(stdout, LOG_DIFFERENCE,
                           "[%c] demo: went off the rails -- %u held buttons dropped on screens it went past\n",
                           tag_of(&host->machines[i]), host->machines[i].cursor.skipped);
        for (int i = 0; i < host->topology.count; i++)
            replay_ok = replay_ok && (!player->demo_checks || diag->checks_seen[i]) &&
                        diag->checks_seen[i] + diag->checks_menu[i] == player->demo_checks &&
                        demo_over(player->played, &host->machines[i].cursor) && !diag->checks_bad[i] &&
                        !host->machines[i].cursor.skipped;
        /* The semantic profile holds the pictures (video.picture) itself. */
        replay_ok = replay_ok && !diag->starts_bad;
        replay_ok = replay_ok && semantic_ok;
    }
    if ((player->manual_native || (player->rerecord && replay_ok)) && !host->failed) {
        if (demo_record_copy(player->recording, host->cli.record))
            log_printf(stdout, LOG_MATCH, "recorded: %s\n", host->cli.record);
        else {
            log_printf(stderr, LOG_DIFFERENCE, "cannot write %s\n", host->cli.record);
            host->failed = true;
        }
    }
    demo_close(player->played);
#ifdef SHIP_LAB
    lab_close(player->lab);
#endif
    demo_close(player->watched);
    rewind_reset(&player->timeline);
    demo_close(player->recording);
    demo_close(player->race_rec);
    demo_close(player->completed_race);
    free(host->cli.ranges);
#ifndef __EMSCRIPTEN__
    disc_session_stop(&host->disc);
#endif

#ifdef SHIP_LAB
    dev_close(host->dev); /* dev: */
#endif
    for (int i = 0; i <= host->topology.count; i++) {
        if (host->machines[i].thread) stop_thread(&host->machines[i], host->failed);
#ifdef SHIP_PROCESSES
        else if (i < host->topology.count || host->topology.mirror_r) stop_process(&host->machines[i], host->failed);
#endif
        if (host->machines[i].texture) SDL_DestroyTexture(host->machines[i].texture);
        free(host->machines[i].rgb);
        free(host->machines[i].video);
        free(host->machines[i].semantic);
        free(host->machines[i].psx);
        free(host->machines[i].spu_writes);
        free(host->machines[i].spu_state);
        free(host->machines[i].scene);
        free(host->machines[i].menu);
        free(host->machines[i].race_ghost);
        for (int s = 0; s < SRC_COUNT; s++) free(host->machines[i].pcm[s]);
    }
    for (size_t g = 0; g < controls->gamepad_slots; g++) {
        HostGamepad *pad = &controls->gamepads[g];
        if (!pad->handle) continue;
        gamepad_rumble(pad, 0, 0);
        gamepad_adaptive_airbrakes(pad, 0, 0);
        SDL_CloseGamepad(pad->handle);
    }
    r_gpu_destroy(display->r_gpu);
    scene_free(&display->r_scene);
    if (diag->probe) {
        if (!diag->probe->done) scene_free(&diag->probe->scene);
        free(diag->probe);
    }
    if (display->frozen) {
        scene_free(display->frozen);
        free(display->frozen);
    }
    if (display->pending_bank) {
        scene_free(display->pending_bank);
        free(display->pending_bank);
    }
    if (host->topology.dual_scene) {
        scene_free(display->classic_scene);
        free(display->classic_scene);
    }
    classic_present_free(display->classic_cache.renderer);
    free(display->classic_cache.native);
    menu_ink_clear(&classic_menu);
    menu_ink_clear(&remastered_menu);
    menu_ink_clear(&renderer_label);
    r_trace_close(); /* dev: */
#ifndef __EMSCRIPTEN__
    music_setup_close(&host->music_setup);
#endif
#ifdef SHIP_MUSIC_PANEL
    rgds_panel_close();
#endif
    if (display->renderer) SDL_DestroyRenderer(display->renderer);
    destroy_gpu_adapters(display->adapters, &display->adapter_count);
    r_profile_quit();
    SDL_DestroyWindow(display->window);
#ifdef SHIP_RELEASE
    if (host->update.worker) {
        int result;
        SDL_WaitThread(host->update.worker, &result);
#ifndef __ANDROID__
        if (host->update.page == UPDATE_INSTALLING && result == 0) host->update.restart = true;
#endif
        host->update.worker = NULL;
    }
#endif
    SDL_Quit();
#ifdef SHIP_RELEASE
    if (host->update.restart) {
#ifdef SHIP_PROCESSES
        host_release_instance();
#endif
        return ship_update_restart();
    }
#endif
    return host->failed || diag->shot_failed || !replay_ok || diag->classic_stats.different ? 1 : 0;
}
