#define _GNU_SOURCE
#include "capture.h"
#include "gpu.h"
#include "input.h"
#include "receive.h"
#include "settings.h"
#include "stages.h"
#include "thread.h"
#include "window.h"
#include "wipe/log.h"
#include "wipe/pal.h"
#include "../r/r_trace.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef __EMSCRIPTEN__
#include "../web/window.h"
#endif

void host_receive(Host *host, HostTurn *turn, int pass)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;
    const bool slow = HOST_LAB(player, slow);

    for (int i = 0; host->running && i < host->topology.count; i++) {
        if (!(pass ? turn->dispatch.release[i] || turn->dispatch.holding[i] : host->machines[i].asked)) continue;
        const bool latch_delay = !host->machines[i].last.race_tick;
        const Route sound = player->timeline.seek || turn->shuttling || slow
                                ? ROUTE_MUTE
                                : route_for(&host->cfg.view, display->focus, i);
        if (!receive(&host->machines[i], sound, turn->replay.playback, turn->race_sync && !R_VSYNC_REQUIRED,
                     host->cfg.music, diag->perf.file ? &host->osd : NULL)) {
            host->running = false;
            host->failed = true;
            continue;
        }
        if (turn->poll_gamepads) {
            /* Record exactly the sample G consumed. Preserve the
             * field history if the player later switches to Original. */
            turn->ref->sent = turn->ref->thread->pad;
            turn->ref->controllers = turn->ref->thread->controllers;
            if (latch_delay) {
                turn->ref->input_delay = turn->ref->sent;
                turn->ref->delayed_controllers = turn->ref->controllers;
            }
        }
        if (host->topology.mirror_r && i == host->topology.sim_machine) {
            const LinkFrame *a = &host->machines[i].last, *b = &display->scene_source->last;
            char error[160] = "worker reply or clock mismatch";
            /* Different camera visibility changes GPU work within a
             * field. Match the input boundary (field and physics
             * sample), not the cost of drawing up to that boundary. */
            if (!receive(display->scene_source, ROUTE_MUTE, turn->replay.playback, false,
                         host->cfg.music, diag->perf.file ? &host->osd : NULL) ||
                a->frame != b->frame || a->race_clock != b->race_clock || a->race_tick != b->race_tick ||
                a->physics_steps != b->physics_steps ||
                (host->topology.check_mirror &&
                 !semantic_mirror(diag->mirror_samples, host->machines[i].semantic, a->semantic_bytes,
                                  display->scene_source->semantic, b->semantic_bytes, error, sizeof error)) ||
                (host->topology.dual_scene && turn->dispatch.scene_publish &&
                 !scene_read(display->classic_scene, host->machines[i].scene, a->scene_bytes, turn->sample_ns, error,
                             sizeof error))) {
                log_printf(stderr, LOG_DIFFERENCE, "[G] %s: frame %u/%u, race %u/%u, sample %u/%u, steps %u/%u (R)\n",
                           error, a->frame, b->frame, a->race_clock, b->race_clock, a->race_tick, b->race_tick,
                           a->physics_steps, b->physics_steps);
                host->failed = true;
                host->running = false;
                break;
            }
            /* Exact comparison above; this fingerprint also lets us
             * compare the entire matched stream across replay runs. */
            if (host->topology.check_mirror && a->semantic_bytes)
                diag->mirror_crc = SDL_crc32(diag->mirror_crc, host->machines[i].semantic, a->semantic_bytes);
        }
        if ((player->race_demo || player->watched) && host->machines[i].last.phase == PHASE_LINE)
            host->machines[i].entered = true;
        if (diag->perf.file && &host->machines[i] == turn->sim) {
            diag->perf.request_ns = turn->request_ns;
            diag->perf_replies++;
        }
        if (turn->profiling && host->machines[i].last.cpu_profile.samples) {
            const LinkCpuProfile *p = &host->machines[i].last.cpu_profile;
            osd_add(&host->osd, PERF_GAME, p->game_ns);
            osd_add(&host->osd, PERF_GAME + 1, p->physics_ns);
            osd_add(&host->osd, PERF_GAME + 2, p->graphics_ns);
            osd_add(&host->osd, PERF_GAME + 3, p->raster_ns);
            osd_add(&host->osd, PERF_GAME + 4, p->scene_ns);
            osd_add(&host->osd, PERF_GAME + 5, p->audio_ns);
            osd_add(&host->osd, PERF_GAME + 6, p->reply_ns);
            osd_add(&host->osd, PERF_VISIT, p->visit_ns);
            osd_add(&host->osd, PERF_ASK_WAIT, p->wait_ns);
        }
        if (turn->replay.settings_available && (host->machines[i].last.game_flags & LINK_GAME_EXIT)) {
            host->running = false;
            break;
        }
        const LinkInputCommand command = host->machines[i].last.input_command;
#ifdef SHIP_RELEASE
        if (turn->replay.settings_available && host->machines[i].last.phase == PHASE_MENU)
            update_command(&host->update, &host->cfg, command.op);
#endif
#ifndef __EMSCRIPTEN__
        if (!host->read_only_assets && turn->replay.settings_available && host->machines[i].last.phase == PHASE_MENU &&
            command.op >= LINK_DISC_EXTRACT && command.op <= LINK_DISC_CLEANUP)
            disc_session_command(&host->disc, command.op);
#endif
        if (turn->replay.settings_available && menu_has_back(&host->machines[i].last)) {
#ifdef __EMSCRIPTEN__
            if (command.op == LINK_MUSIC_ADD) ship_web_choose_music();
#else
            if (!host->read_only_assets) music_setup_command(&host->music_setup, display->window, command);
#endif
        }
        if (turn->replay.settings_available && command.op == LINK_RUMBLE_SET && command.port < 2) {
            host->cfg.rumble[command.port] = command.value != 0;
            config_save(&host->cfg);
        }
        if (turn->replay.settings_available && command.op && command.kind == LINK_BIND_MAP &&
            command.port < LINK_MAP_PAGES && command.value < config_map_rows(command.port)) {
            bool save = false;
            switch (command.op) {
            case LINK_BIND_RESET:
                host_map_reset(&host->cfg, &turn->inputs, command.port);
                save = true;
                break;
            case LINK_BIND_BEGIN:
                host_capture_begin(&controls->capture, &command, &turn->inputs, SDL_GetTicksNS());
                break;
            case LINK_BIND_CLEAR:
                config_map_delete_newest(host->cfg.map[command.port][command.value]);
                save = true;
                break;
            case LINK_BIND_ACCEPT:
                if (controls->capture.conflict && command.port == controls->capture.target.port &&
                    command.value == controls->capture.target.value) {
                    host_map_add(&host->cfg, &turn->inputs, command.port, command.value, controls->capture.candidate);
                    save = true;
                }
                controls->capture = (HostCapture){0};
                break;
            case LINK_BIND_CANCEL:
                controls->capture = (HostCapture){0};
                break;
            }
            if (save) config_save(&host->cfg);
        }
        const LinkOriginal *kept = &host->machines[i].last.original;
        if (turn->replay.settings_available && (kept->present & LINK_ORIGINAL_ALL)) {
            host->cfg.original = *kept;
            host->cfg.original.present &= (1u << LINK_ORIGINAL_BUTTON) - 1;
            config_save(&host->cfg);
        }
        const LinkSettings *edit = &host->machines[i].last.settings;
        if (turn->replay.settings_available && (edit->flags & LINK_SETTINGS_ENABLED)) {
            const bool fullscreen = (edit->flags & LINK_SETTINGS_FULLSCREEN) != 0;
            const bool resize = edit->scale != (uint32_t)host->cfg.scale;
            host->cfg.scale = (int)edit->scale;
            host->cfg.music = (edit->flags & LINK_SETTINGS_MUSIC) != 0;
            host->cfg.skip_movies = (edit->flags & LINK_SETTINGS_SKIP_MOVIES) != 0;
            if (edit->rewind_mode) host->cfg.rewind = edit->rewind_mode == LINK_REWIND_ON;
#ifdef SHIP_RELEASE
            if (host->update_supported && ((edit->flags ^ turn->field.settings.flags) & LINK_SETTINGS_STARTUP_UPDATES))
                host->cfg.startup_updates = (edit->flags & LINK_SETTINGS_STARTUP_UPDATES) != 0;
#endif
#ifdef SHIP_TOUCH_PAD
            host->cfg.touch_overlay = link_touch_overlay(edit->input_devices);
            host->cfg.touch_digital = (edit->input_devices & LINK_INPUT_TOUCH_DIGITAL) != 0;
#endif
            host->cfg.language = (edit->flags & LINK_SETTINGS_LANGUAGE_MASK) >> LINK_SETTINGS_LANGUAGE_SHIFT;
            for (unsigned p = 0; p < 2; p++) {
                const unsigned brakes = link_settings_brakes(edit, p);
                host->cfg.analog_airbrakes[p] = (brakes & LINK_BRAKE_ANALOG) != 0;
                host->cfg.trigger_feedback[p] = brakes >> LINK_BRAKE_FEEDBACK_SHIFT;
            }
            host->cfg.osd_mode = host->osd_mode = link_osd_mode(edit);
            host->cfg.recording = edit->input_devices & LINK_INPUT_RECORDING_OFF ? RECORD_OFF
                                  : edit->flags & LINK_SETTINGS_AUTO_RECORD      ? RECORD_AUTOSAVED
                                                                                 : RECORD_ENABLED;
            const unsigned previous_steps = host->profile->steps;
            const ColourMode previous_color = host->classic->color;
            const bool want_remastered = edit_video(&host->cfg, &turn->field.settings, edit);
            diag->last_race_present = 0;
            if (host->profile->steps != previous_steps) timing->event_ns = 0;
            if (host->classic->color != previous_color) host->machines[i].tex_display = 0;
            if (want_remastered != host->cfg.view.cells[0].r) {
                display->requested_r = want_remastered;
                display->renderer_notice = 0;
                display->announce_switch = false;
                display->save_presentation = !host->cli.no_save;
            }
            if (fullscreen != host->cfg.fullscreen) set_fullscreen(display->window, &host->cfg, fullscreen);
            else if (resize && !host->cfg.fullscreen) apply_window_size(display->window, &host->cfg);
            config_save(&host->cfg);
        }
        if (turn->replay.settings_available && i == display->r_machine &&
            host->machines[i].last.adapter_edit != LINK_ADAPTER_NONE) {
            const unsigned wanted = host->machines[i].last.adapter_edit;
            if (wanted < display->adapter_count && (int)wanted != display->selected_adapter) {
                /* Every machine's picture texture belongs to the old renderer. */
                for (int k = 0; k < host->topology.count; k++) {
                    if (host->machines[k].texture) SDL_DestroyTexture(host->machines[k].texture);
                    host->machines[k].texture = NULL;
                    host->machines[k].tex_w = host->machines[k].tex_h = 0;
                }
                const bool switched = switch_r_gpu(display->window, display->adapters, display->adapter_count, wanted,
                                                   &display->gpu, &display->renderer, &display->r_gpu,
                                                   &display->r_texture_limit, &display->selected_adapter);
                timing->r_sync_requested = false;
                if (switched && display->selected_adapter >= 0) {
                    host->cfg.gpu_adapter = display->selected_adapter;
                    config_save(&host->cfg);
                } else if (!switched && !display->r_gpu) {
                    host->running = false;
                    host->failed = true;
                }
            }
        }
        if (i != host->topology.sim_machine) continue;
        const LinkFrame *f = &host->machines[i].last;
        turn->race_sample = f->race_tick != 0;
        host->race_samples += f->race_tick == LINK_RACE_CHECKPOINT;
        host->player_substeps += f->race_tick > LINK_RACE_CHECKPOINT;
        if (turn->race_steps && turn->sample_ns) {
            if (f->next_event_ticks) {
                const uint64_t second_ns = slow ? 2000000000ull : 1000000000ull;
                const uint64_t ticks = ((uint64_t)f->instructions_hi << 32) | f->instructions_lo;
                if (timing->event_ns && ticks >= timing->event_ticks) {
                    turn->sample_ns = timing->event_ns + (ticks - timing->event_ticks) * second_ns / PSX_CPU_HZ;
                } else {
                    /* A field-only reply doesn't schedule the first detached event.
                     * Start that clock at the request that actually reached it. */
                    turn->sample_ns = turn->turn_ns;
                    display->r_scene.sample_ns = display->r_scene.span_ns = 0;
                }
                timing->event_ns = turn->sample_ns;
                timing->event_ticks = ticks;
                timing->next_frame_ns = turn->sample_ns + f->next_event_ticks * second_ns / PSX_CPU_HZ;
            } else {
                timing->event_ns = 0;
            }
        }
        if (!turn->scene_capture || i != display->scene_machine) continue;
        if (!turn->dispatch.scene_publish) continue;
        if (display->frozen) {
            /* Even a single N step can land inside the bank change.
             * Decode its atlas reset, but keep BOTH pictures selectable
             * until G publishes a complete replacement. */
            const LinkFrame *next = &display->scene_source->last;
            const SceneField *field = (const void *)display->scene_source->scene;
            if (!next->video && next->scene_bytes >= sizeof *field && !field->serial) {
                if (!display->pending_bank) {
                    display->pending_bank = calloc(1, sizeof *display->pending_bank);
                    if (!display->pending_bank) {
                        host->failed = true;
                        host->running = false;
                        break;
                    }
                    display->pending_bank->resource_epoch = display->r_scene.resource_epoch;
                    display->pending_bank->texture_version = display->r_scene.texture_version;
                }
                char error[160];
                if (!scene_read(display->pending_bank, display->scene_source->scene, next->scene_bytes, 0, error,
                                sizeof error)) {
                    log_printf(stderr, LOG_DIFFERENCE, "[G] renderer transition: %s\n", error);
                    host->failed = true;
                    host->running = false;
                    break;
                }
                continue;
            }
            if (display->classic_cache.epoch == display->frozen->resource_epoch || display->pending_bank) {
                display->classic_cache.serial = 0;
                turn->ref->classic_rgb = NULL;
            }
            if (display->pending_bank) {
                scene_free(&display->r_scene);
                display->r_scene = *display->pending_bank;
                free(display->pending_bank);
                display->pending_bank = NULL;
            }
            scene_free(display->frozen);
            free(display->frozen);
            display->frozen = NULL;
        }
        if ((!f->next_event_ticks || f->pause_picture) && display->r_scene.motion.head.type) {
            display->r_scene.motion = (SceneRaceMotion){0};
            ++display->r_scene.motion_version;
        }
        /* A pause scene is a menu picture, not an interpolation
         * endpoint. Resume with a fresh pair of racing scenes. */
        const uint64_t scene_ns = turn->live_solo_r && f->pause_picture ? 0 : turn->sample_ns;
        char error[160] = "no scene section";
        const uint64_t decode_start = turn->profiling ? SDL_GetTicksNS() : 0;
        f = &display->scene_source->last;
        if (!f->scene_bytes || !scene_read(&display->r_scene, display->scene_source->scene, f->scene_bytes, scene_ns,
                                           error, sizeof error)) {
            log_printf(stderr, LOG_DIFFERENCE, "[G] scene decode: %s at frame %u\n", error, f->frame);
            host->running = false;
            host->failed = true;
            continue;
        }
        if (diag->probe && !diag->probe->done) {
            bool ok = true;
            const ColourMode color = turn->use_r ? host->r_profile->color : host->classic->color;
            if (!diag->probe->serial) {
                ok = scene_read(&diag->probe->scene, display->scene_source->scene, f->scene_bytes, scene_ns, error,
                                sizeof error);
                if (!ok) SDL_SetError("%s", error);
                if (ok && f->phase == PHASE_RACE && !f->loading && !f->halt && f->race_clock &&
                    display->r_scene.field.serial && !(display->r_scene.field.head.flags & SCENE_FIELD_UI)) {
                    ok = check_retained(diag->probe, display->renderer, display->r_texture_limit, color, 1);
                    diag->probe->serial = display->r_scene.field.serial;
                    diag->probe->clock = f->race_clock;
                }
            } else if (display->r_scene.field.serial && display->r_scene.field.serial != diag->probe->serial &&
                       f->race_clock != diag->probe->clock) {
                ok = check_retained(diag->probe, display->renderer, display->r_texture_limit, color, 100);
                if (ok)
                    log_printf(stdout, LOG_NEUTRAL, "Retained scene %u after %u: 100 matching redraws (%08x)\n",
                               diag->probe->serial, display->r_scene.field.serial, diag->probe->crc);
                diag->probe->done = true;
                scene_free(&diag->probe->scene);
            }
            if (!ok) {
                log_printf(stderr, LOG_DIFFERENCE, "Retained scene check: %s\n", SDL_GetError());
                host->failed = true;
                host->running = false;
                continue;
            }
        }
        if (turn->profiling) turn->decode_ns += SDL_GetTicksNS() - decode_start;
        r_trace_scene(&display->r_scene, f->race_clock); /* dev: */
        const bool scene = display->r_scene.field.serial != 0;
        diag->r_fields[scene ? 1 : f->video ? 2 : 0]++;
        if (host->machines[i].last.picture == LINK_PICTURE_RGB)
            diag->r_scene_rgb_bytes += (uint64_t)f->width * f->height * 3;
        if (scene && !(display->r_scene.field.head.flags & SCENE_FIELD_UI) && f->width && f->height) {
            display->race_source_w = (int)f->width;
            display->race_source_h = (int)f->height;
        }
        if (f->scene_bytes > diag->r_largest) diag->r_largest = f->scene_bytes;
        diag->r_dropped = display->r_scene.field.dropped;
        diag->r_record_ns += display->r_scene.field.record_ns;
        diag->r_bytes += f->scene_bytes;
        diag->r_projection += display->r_scene.field.projection_checks;
    }
}
