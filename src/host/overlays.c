#define _GNU_SOURCE
#include "director.h"
#include "overlays.h"
#include "profile.h"
#include "rewind.h"
#include "window.h"
#include <stdio.h>
#ifdef SHIP_LAB
#include "../lab/bookmark_controls.h"
#endif

#ifdef __EMSCRIPTEN__
#include "../web/window.h"
#endif

void host_overlays(Host *host, const HostTurn *turn, int cell_count, const SDL_FRect *panes, const SDL_FRect *cells,
                   const bool *shown, bool r_drawn)
{
    HostPlayback *player = &host->player;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    if (host->osd_mode == OSD_CURRENT && host->running) {
        char note[96], state_line[MAX_MACHINES][80] = {{0}}, picture_line[MAX_MACHINES][48] = {{0}};
        for (int c = 1; c < host->topology.count; c++) {
            if (diag->semantic[c]) semantic_note(diag->semantic[c], state_line[c], sizeof state_line[c]);
            if (diag->psx && c == host->topology.p_machine)
                snprintf(state_line[c], sizeof state_line[c], "%u TICKS - %u DIFFERENT", diag->psx->matched,
                         diag->psx->different);
            if (!diag->compared[c]) snprintf(picture_line[c], sizeof picture_line[c], "PICTURES NOT COMPARED");
            else if (diag->picture_diverged[c])
                snprintf(picture_line[c], sizeof picture_line[c], "DESYNC AT RACE %u - %u DESYNC%s",
                         diag->desync_from[c], diag->desyncs[c], diag->desyncs[c] == 1 ? "" : "S");
            else if (diag->desyncs[c])
                snprintf(picture_line[c], sizeof picture_line[c], "SYNCED - %u DESYNC%s", diag->desyncs[c],
                         diag->desyncs[c] == 1 ? "" : "S");
            else snprintf(picture_line[c], sizeof picture_line[c], "SYNCED");
        }
        for (int c = 0; c < cell_count; c++) {
            if (!shown[c]) continue;
            const int i = (int)host->cfg.view.cells[c].machine;
            const int info = i > REF ? i : (display->focus >= 0 && host->topology.count > 1 ? 1 : -1);
            const char *state = info > 0 ? state_line[info] : NULL;
            const double fps = host->machines[i].last.display_serial == UINT32_MAX
                                   ? -1
                                   : rate_hz(&diag->pictures[c], SDL_GetTicksNS());
            if (host->cfg.view.cells[c].r) {
                if (display->r_scene.field.serial)
                    snprintf(note, sizeof note, "R - SCENE %u, %u VIEW%s", display->r_scene.held,
                             display->r_scene.view_count, display->r_scene.view_count == 1 ? "" : "S");
                else snprintf(note, sizeof note, "R - %s", host->machines[i].last.video ? "VIDEO" : "BLANK");
                const char *lines[] = {note, state};
                if (r_drawn) overlay(display->renderer, cells[c], &host->machines[i], fps, 'R', lines, 2);
                continue;
            }
            cell_note(note, sizeof note, &host->machines[i], slowest_other(host->machines, host->topology.count, i),
                      host->paused, host->turbo);
            const char *lines[] = {note, state, info > 0 ? picture_line[info] : NULL};
            overlay(display->renderer, panes[c], &host->machines[i], fps, cell_tag(&host->cfg.view, host->machines, c),
                    lines, 3);
        }
    }
    if (host->osd_mode > OSD_CURRENT && host->running) {
        for (int c = 0; c < cell_count; c++) {
            if (!shown[c]) continue;
            const bool remastered = host->cfg.view.cells[c].r;
            const Machine *m = &host->machines[host->cfg.view.cells[c].machine];
            const uint64_t now = SDL_GetTicksNS();
            OsdRow rows[OSD_ROWS] = {
                {"CPU host (elapsed)",
                 host->osd.ms[PERF_INPUT] + host->osd.ms[PERF_DECODE] + host->osd.ms[PERF_ANALYSIS] +
                     host->osd.ms[PERF_RENDER] + host->osd.ms[PERF_COMPOSE],
                 OSD_CPU, true},
                {"Input / events", host->osd.ms[PERF_INPUT], OSD_CPU, false},
                {"Scene decode", host->osd.ms[PERF_DECODE], OSD_CPU, false},
                {"Checks / recording", host->osd.ms[PERF_ANALYSIS], OSD_CPU, false},
                {"Classic / R render", host->osd.ms[PERF_RENDER], OSD_CPU, false},
                {"Window / OSD", host->osd.ms[PERF_COMPOSE], OSD_CPU, false},
                {"CPU game (active elapsed)",
                 host->osd.ms[PERF_GAME] + host->osd.ms[PERF_GAME + 1] + host->osd.ms[PERF_VISIT] +
                     host->osd.ms[PERF_GAME + 2] + host->osd.ms[PERF_GAME + 3] + host->osd.ms[PERF_GAME + 4] +
                     host->osd.ms[PERF_GAME + 5] + host->osd.ms[PERF_GAME + 6],
                 OSD_CPU, true},
                {"Game / SDK", host->osd.ms[PERF_GAME], OSD_CPU, false},
                {"Simulation", host->osd.ms[PERF_GAME + 1] + host->osd.ms[PERF_VISIT], OSD_CPU, false},
                {"Game draw preparation", host->osd.ms[PERF_GAME + 2], OSD_CPU, false},
                {"Classic raster", host->osd.ms[PERF_GAME + 3], OSD_CPU, false},
                {"Scene recording", host->osd.ms[PERF_GAME + 4], OSD_CPU, false},
                {"Audio", host->osd.ms[PERF_GAME + 5], OSD_CPU, false},
                {"Reply / autosave", host->osd.ms[PERF_GAME + 6], OSD_CPU, false},
                {"Host hand-off / idle", -1, OSD_WAIT, true},
                {"Machine roundtrip", host->osd.ms[PERF_MACHINE], OSD_WAIT, false},
                {"Present / GPU queue", host->osd.ms[PERF_PRESENT], OSD_WAIT, false},
                {"Frame pacing", host->osd.ms[PERF_PACE], OSD_WAIT, false},
            };
            unsigned row_count = 18;
            char detail[192] = "", gpu_status[192] = "";
            if (remastered && display->r_gpu) {
                const RProfile *p = r_gpu_profile(display->r_gpu);
                static const char *const cpu_labels[R_CPU_STAGES] = {
                    "Resources / targets", "Track / model update", "Effects / sorting", "Upload preparation",
                    "Command encoding",    "Box resolve encoding", "Driver submit"};
                static const char *const gpu_labels[R_GPU_STAGES] = {"Upload / transfers", "Opaque / geometry",
                                                                     "Depth copies",       "Translucency / effects",
                                                                     "Box resolve",        "Other / barriers"};
                double total = 0;
                for (unsigned stage = 0; stage < R_CPU_STAGES; ++stage) total += host->osd.ms[PERF_R + stage];
                rows[row_count++] = (OsdRow){"CPU R (within host)", host->osd.ms[PERF_R + R_CPU_STAGES], OSD_CPU, true};
                for (unsigned stage = 0; stage < R_CPU_STAGES; ++stage)
                    rows[row_count++] = (OsdRow){cpu_labels[stage], host->osd.ms[PERF_R + stage], OSD_CPU, false};
                rows[row_count++] = (OsdRow){"Other / query polling",
                                             SDL_max(0, host->osd.ms[PERF_R + R_CPU_STAGES] - total), OSD_CPU, false};
                const bool ready = p->gpu_state == R_GPU_READY;
                rows[row_count++] =
                    (OsdRow){"GPU R (timed draws)", ready ? host->osd.ms[PERF_GPU + R_GPU_STAGES] : -1, OSD_GPU, true};
                for (unsigned stage = 0; stage < R_GPU_STAGES; ++stage)
                    rows[row_count++] =
                        (OsdRow){gpu_labels[stage], ready ? host->osd.ms[PERF_GPU + stage] : -1, OSD_GPU, false};
                if (!ready) snprintf(gpu_status, sizeof gpu_status, "GPU: %s", p->gpu_reason);
                else
                    snprintf(gpu_status, sizeof gpu_status, "GPU age %llu; skipped %llu%s",
                             (unsigned long long)p->gpu_age, (unsigned long long)p->gpu_dropped,
                             p->cache_reused ? "; cached" : "");
                char resolution[16] = "Auto", box[16] = "Off";
                if (host->r_profile->resolution)
                    snprintf(resolution, sizeof resolution, "%ux", host->r_profile->resolution);
                if (host->r_profile->box) snprintf(box, sizeof box, "%ux", host->r_profile->box);
                snprintf(detail, sizeof detail,
                         "Resolution %s  Downsample to %s\n%dx%d -> %dx%d\nTiles %u  Passes %u  Depth %u", resolution,
                         box, p->raster_w, p->raster_h, p->output_w, p->output_h, p->tiles, p->render_passes,
                         p->depth_copies);
            } else {
                snprintf(gpu_status, sizeof gpu_status, "GPU: timings require Remastered");
                if (c == display->classic_cell && display->classic_picture && display->classic_picture->classic_rgb)
                    snprintf(detail, sizeof detail, "Resolution %ux\n%ux%u", display->classic_cache.scale,
                             display->classic_cache.width * display->classic_cache.scale,
                             display->classic_cache.height * display->classic_cache.scale);
            }
            const OsdInfo info = {
                .tag = {cell_tag(&host->cfg.view, host->machines, c)},
                .frame = m->last.frame,
                .fps = m->last.display_serial == UINT32_MAX ? -1 : rate_hz(&diag->pictures[c], now),
                .physics_hz = m->kind == MACHINE_G ? rate_hz(&m->physics, now) : -1,
                .fields = host->osd_mode == OSD_FULL ? rate_hz(&m->frames, now) : 0,
                .budget_ms = turn->present_period / 1e6,
                .turbo = turn->fast,
                .vsync = timing->r_vsync,
                .rows = rows,
                .row_count = row_count,
                .detail = detail,
                .gpu_status = gpu_status,
            };
            osd_draw(display->renderer, panes[c], host->osd_mode, &host->osd, &info);
        }
    }
    if (display->renderer_notice) {
        const bool pending = display->requested_r != turn->use_r;
        const uint64_t age = pending ? 0 : SDL_GetTicks() - display->renderer_notice;
        if (age < 1000) {
            SDL_FRect area = panes[0];
            area.y += host->osd_mode == OSD_CURRENT ? 24 : 8;
            area.w -= 8;
            menu_ink_renderer_label(&renderer_label, display->renderer, area, display->requested_r, pending,
                                    age <= 800 ? 255 : (Uint8)((1000 - age) * 255 / 200));
        } else display->renderer_notice = 0;
    }
    if (turn->replay.viewer && turn->ref->entered && !player->watch_stopping && turn->ref->last.phase == PHASE_RACE) {
        SDL_FRect pane = panes[0];
        float density = 0;
#ifdef SHIP_TOUCH_PAD
        SDL_Rect safe;
        if (SDL_GetRenderSafeArea(display->renderer, &safe)) {
            const SDL_FRect area = {safe.x, safe.y, safe.w, safe.h};
            SDL_GetRectIntersectionFloat(&pane, &area, &pane);
        }
#ifdef __EMSCRIPTEN__
        density = ship_web_touch_scale();
#else
        density = SDL_GetWindowDisplayScale(display->window);
#endif
#endif
        TransportLayout layout = tr_layout(pane, density, player->watched != NULL);
        uint32_t position = turn->ref->cursor.words;
#ifdef SHIP_LAB
        if (player->lab) {
            layout.marker = player->lab->cases[player->lab->index].pair[player->lab->recorded].event_ms + 1;
            position = lab_elapsed(player->lab, position) + 1;
        } else {
            layout.bookmarks = player->bookmarks.words;
            layout.bookmark_count = player->bookmarks.count;
        }
#endif
        director_overlay(&player->director, display->renderer, layout, position, player->race_view, host->paused);
#ifdef SHIP_LAB
        if (player->lab && player->lab->browsing) lab_browser_draw(player->lab, display->renderer, pane);
        else if (player->lab) lab_panel_draw(player->lab, display->renderer, pane, density, turn->ref->cursor.words);
    } else if (player->lab && player->lab->driving) {
        transport_notice(display->renderer, panes[0], "Practice  /  D or click to return", false);
#endif
    } else if (turn->replay.time_enabled)
        rewind_overlay(&player->timeline, display->renderer, panes[0], &host->machines[REF].last);
#ifdef SHIP_LAB
    if (!player->lab) bookmark_overlay(host, panes[0]);
#endif
#ifdef SHIP_TOUCH_PAD
    if (!turn->replay.playing) touch_pad_draw(&host->controls.touch_pad, display->renderer);
#endif
}
