#define _GNU_SOURCE
#include "port_display.h"
#include "capture.h"
#include "gpu.h"
#include "input.h"
#include "platform.h"
#include "profile.h"
#include "settings.h"
#include "stages.h"
#include "thread.h"
#include "window.h"
#include "wipe/log.h"
#include "wipe/pal.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __SWITCH__
#include <switch/services/applet.h>
#endif
#ifdef __ANDROID__
#include "../android/perf_hint.h"
#endif

int host_open_window(Host *host)
{
    HostDisplay *display = &host->display;

    int win_w, win_h;
    window_size(&host->cfg, &win_w, &win_h);
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
    if (host->cli.headless) flags |= SDL_WINDOW_HIDDEN;
    if (host->cfg.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
    if (SDL_getenv("SHIP3OUT_VULKAN")) flags |= SDL_WINDOW_VULKAN;
#ifdef __SWITCH__
    /* Follow handheld/docked output, including operation-mode changes.
     * No EGL surface beside deko3d: SDL_GPU owns the screen's NWindow. */
    const bool handheld = appletGetOperationMode() == AppletOperationMode_Handheld;
    win_w = handheld ? 1280 : 1920;
    win_h = handheld ? 720 : 1080;
    flags = SDL_WINDOW_RESIZABLE;
    SDL_PropertiesID window_props = SDL_CreateProperties();
    SDL_SetStringProperty(window_props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "ship3out");
    SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, win_w);
    SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, win_h);
    SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, (Sint64)flags);
    SDL_SetBooleanProperty(window_props, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
    display->window = window_props ? SDL_CreateWindowWithProperties(window_props) : NULL;
    SDL_DestroyProperties(window_props);
#else
    display->window = port_create_window("ship3out", win_w, win_h, flags);
#endif
    if (display->window) set_window_title(display->window, host->machines, &host->cfg.view, display->focus);
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__SWITCH__)
    if (display->window && !host->cli.headless) set_window_icon(display->window);
#endif
    /* Both solo game presentations share the window and the same running G. */

    display->selected_adapter = -1;

#ifdef __EMSCRIPTEN__
    const char *classic_renderer = "software";
#elif defined(__SWITCH__)
    const char *classic_renderer = "gpu";
#else
    const char *classic_renderer = NULL;
#endif
    if (display->window && !host->topology.no_renderer && display->r_machine >= 0) {
        const bool first_gpu_choice = host->cfg.gpu_adapter < 0;
        const bool force_gpu = host->cli.r_backend && !strcmp(host->cli.r_backend, "gpu");
        if (!host->cli.r_backend || force_gpu)
            display->adapter_count =
                open_gpu_adapters(display->adapters, GPU_ADAPTERS_MAX, !(force_gpu && host->cli.headless));
        int wanted = -1;
        if (display->adapter_count && host->cfg.gpu_adapter >= 0) {
            if ((unsigned)host->cfg.gpu_adapter < display->adapter_count) wanted = host->cfg.gpu_adapter;
            else {
                log_printf(stderr, LOG_WARNING, "gpu-adapter %d is unavailable; detected adapters:\n",
                           host->cfg.gpu_adapter);
                for (unsigned a = 0; a < display->adapter_count; a++)
                    log_printf(stderr, LOG_NEUTRAL, "  %u: %s\n", a, display->adapters[a].name);
                log_printf(stderr, LOG_WARNING, "using SDL's automatic choice\n");
            }
        } else if (display->adapter_count) {
            wanted = 0; /* SDL's default, normally the high-performance device */
        }
        char name[GPU_ADAPTER_NAME_MAX];
        bool opened = false;
        if (wanted >= 0) {
            opened = open_r_renderer(display->window, display->adapters[wanted].device, &display->renderer,
                                     &display->r_gpu, &display->r_texture_limit, name);
            if (!opened)
                log_printf(stderr, LOG_WARNING, "GPU adapter %d failed: %s; trying another device\n", wanted,
                           SDL_GetError());
        }
        if (!opened) {
            for (unsigned a = 0; a < display->adapter_count; a++) {
                if ((int)a == wanted) continue;
                if (open_r_renderer(display->window, display->adapters[a].device, &display->renderer, &display->r_gpu,
                                    &display->r_texture_limit, name)) {
                    wanted = (int)a;
                    opened = true;
                    break;
                }
            }
        }
        if (opened) {
            display->gpu = display->adapters[wanted].device;
            display->selected_adapter = wanted;
            const char *driver = SDL_GetGPUDeviceDriver(display->gpu);
            log_printf(stdout, LOG_NEUTRAL, "R GPU: %s (%s)\n", name, driver ? driver : "unknown");
            if (first_gpu_choice && !host->cli.no_save) {
                host->cfg.gpu_adapter = display->selected_adapter;
                config_save(&host->cfg);
            }
        }
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
        if (!opened && !force_gpu) {
            destroy_gpu_adapters(display->adapters, &display->adapter_count);
#if defined(__arm__) || defined(__aarch64__) || defined(__ANDROID__)
            const char *drivers[] = {"opengles2", "opengl"};
#else
            const char *drivers[] = {"opengl", "opengles2"};
#endif
            for (size_t i = 0; i < SDL_arraysize(drivers); ++i) {
                if (host->cli.r_backend && strcmp(host->cli.r_backend, drivers[i])) continue;
#if defined(__linux__) && (defined(__arm__) || defined(__aarch64__))
                /* X11's GLX ES profile lacks EGL's cross-context fences on VC4. */
                if (!strcmp(drivers[i], "opengles2"))
                    SDL_SetHintWithPriority(SDL_HINT_OPENGL_ES_DRIVER, "1", SDL_HINT_DEFAULT);
#endif
                display->renderer = SDL_CreateRenderer(display->window, drivers[i]);
                if (display->renderer) display->r_gpu = r_gpu_create(display->renderer, &display->r_texture_limit);
                if (display->r_gpu) {
                    log_printf(stdout, LOG_NEUTRAL, "R GPU: %s\n", SDL_GetRendererName(display->renderer));
                    break;
                }
                log_printf(stderr, LOG_WARNING, "Remastered %s unavailable: %s\n", drivers[i], SDL_GetError());
                if (display->renderer) SDL_DestroyRenderer(display->renderer);
                display->renderer = NULL;
            }
        }
#endif
        if (!display->r_gpu && host->topology.solo_game &&
            (!display->solo_r || (!host->cli.headless && !host->cli.r_backend))) {
            if (display->solo_r) {
                log_printf(stderr, LOG_WARNING, "Remastered unavailable: %s; using Classic\n", SDL_GetError());
                config_fallback_classic(&host->cfg);
                display->requested_r = false;
                display->classic_cell = 0;
                host->profile = host->classic;
                set_window_title(display->window, host->machines, &host->cfg.view, display->focus);
            }
            if (display->renderer) SDL_DestroyRenderer(display->renderer);
            display->renderer = NULL;
            destroy_gpu_adapters(display->adapters, &display->adapter_count);
            display->gpu = NULL;
            display->r_machine = -1;
            display->renderer = SDL_CreateRenderer(display->window, classic_renderer);
        }
    } else if (display->window && !host->topology.no_renderer) {
        display->renderer = SDL_CreateRenderer(display->window, classic_renderer);
    }
    if (!host->topology.no_renderer && (!display->renderer || (display->r_machine >= 0 && !display->r_gpu))) {
        log_printf(stderr, LOG_DIFFERENCE, "SDL%s: %s\n", display->r_machine >= 0 ? " GPU, for R" : "", SDL_GetError());
        return 1;
    }
    if (display->renderer && !display->r_gpu)
        display->r_texture_limit = (int)SDL_GetNumberProperty(SDL_GetRendererProperties(display->renderer),
                                                              SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 16384);
    if (!display->r_gpu && !host->cli.headless)
        log_printf(stdout, LOG_NEUTRAL, "SDL renderer: %s\n", SDL_GetRendererName(display->renderer));
    return -1;
}

static void start_timing(HostTiming *timing, SDL_Window *window)
{
    const double frame_ns = (double)PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN * 1e9 / PSX_CPU_HZ;
    timing->next_frame_ns = SDL_GetTicksNS();
    timing->field_period = (uint64_t)frame_ns;

    timing->refresh = refresh_period(window);
    timing->r_fps = R_FPS_COUNT;
    timing->r_sync_requested = R_VSYNC_REQUIRED;
    timing->r_vsync = R_VSYNC_REQUIRED;
}

static void start_services(Host *host)
{
    HostControls *controls = &host->controls;
    controls->gamepad_slots = LINK_PAD_SLOTS;

#ifdef SHIP_RELEASE
    /* The updater restarts without arguments and would switch profiles. */
    host->update_supported = host->topology.solo_game && !host->cli.data_dir && !host->cli.no_save &&
                             !host->cli.record && !host->cli.replay && ship_update_supported();

    if (host->update_supported) host->update.page = config_update_page(&host->cfg, time(NULL));
#endif

    controls->keyboards = (HostKeyboards){.distinct = keyboards_distinct()};

#ifndef __EMSCRIPTEN__
    if (host->has_game && !host->read_only_assets)
        music_setup_init(&host->music_setup, host->disc.root, host->cli.os_file_picker);
#endif
    controls->menu_route = (InputRoute){.port = 0};
    controls->blocked_key = SDL_SCANCODE_UNKNOWN;
    start_timing(&host->timing, host->display.window);
    host->running = true;
    host->osd_mode = host->cfg.osd_mode;

    /* A split view can present different pictures from the same machine. */
    host->diag.presented_osd = OSD_OFF;
}

static bool start_comparisons(Host *host)
{
    HostDiagnostics *diag = &host->diag;

    for (int c = 1; c < host->topology.count; c++) {
        if (host->cli.decoupled || c == host->topology.p_machine) continue;
        static const SemMachine as_semantic[MACHINE_COUNT] = {
            [MACHINE_E] = SEM_MACHINE_E,
            [MACHINE_G] = SEM_MACHINE_G,
        };
        const SemMachine kinds[2] = {as_semantic[host->machines[REF].kind], as_semantic[host->machines[c].kind]};
        const char *const names[2] = {host->machines[REF].name, host->machines[c].name};
        char manifest[sizeof host->exe + sizeof host->cfg.assets + sizeof host->cfg.disc + sizeof host->cfg.exe +
                      sizeof host->cfg.core + 384];
        snprintf(manifest, sizeof manifest,
                 "machine %s, assets %s, input %s, music %s, dither %d, disc %s, exe %s, core %s", host->exe,
                 host->cfg.assets, host->cli.replay ? host->cli.replay : "live", host->cfg.music ? "on" : "off",
                 (int)host->classic->color, host->cfg.disc, host->cfg.exe, host->cfg.core);
        if (!(diag->semantic[c] = semantic_new(SEM_PROFILE_E_G, kinds, names, manifest))) return false;
        diag->semantic_any = true;
    }

    host_profile_init();

    diag->psx = diag->compare_psx ? calloc(1, sizeof *diag->psx) : NULL;
    if (diag->compare_psx && !diag->psx) return false;

    if (diag->semantic_any || diag->check_classic || diag->compare_psx) {
        if (!diag->desync_dir) {
            if (snprintf(diag->default_desync_dir, sizeof diag->default_desync_dir, "%s/desync", diag->shot_dir) >=
                (int)sizeof diag->default_desync_dir - 32) {
                log_printf(stderr, LOG_DIFFERENCE, "comparison capture path is too long\n");
                return false;
            }
            diag->desync_dir = diag->default_desync_dir;
        }
        if (diag->semantic_any || diag->compare_psx) wipe_shots(diag->desync_dir);
        if (!SDL_CreateDirectory(diag->desync_dir))
            log_printf(stderr, LOG_DIFFERENCE, "cannot create %s: %s\n", diag->desync_dir, SDL_GetError());
    }
    return true;
}

int host_start_runtime(Host *host)
{
    HostTiming *timing = &host->timing;
    HostDiagnostics *diag = &host->diag;

    start_services(host);
    if (!start_comparisons(host)) return 1;

    timing->pipeline = host->topology.solo_game && !HOST_LAB_ACTIVE(&host->player) &&
                       !HOST_DEV(host, on) && !diag->pattern &&
                       !getenv("SHIP3OUT_SERIAL_PRESENT");
    if (host->cli.perf_csv && !(diag->perf.file = fopen(host->cli.perf_csv, "w"))) {
        log_printf(stderr, LOG_DIFFERENCE, "cannot open %s for performance capture: %s\n", host->cli.perf_csv,
                   strerror(errno));
        return 1;
    }
    if (timing->pipeline && diag->perf.file && host->machines[REF].thread)
        host->machines[REF].thread->profile_overlap = true;
    /* OPAQUE DIAGNOSTIC BEGIN */
    diag->perf.opaque = diag->perf.file && r_profile_opaque_mode() != R_OPAQUE_OFF;
    /* OPAQUE DIAGNOSTIC END */
#ifdef __ANDROID__
    timing->android_frame_event = SDL_RegisterEvents(1);
    SDL_SetAtomicInt(&android_display_event, timing->android_frame_event);
    ship_hint_join();
    timing->hint_start = SDL_GetTicksNS();
#endif
    return -1;
}
