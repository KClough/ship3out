#define _GNU_SOURCE
#include "activation.h"
#include "capture.h"
#include "gpu.h"
#include "settings.h"
#include "stages.h"
#include "storage.h"
#include "worker.h"
#include "wipe/dev.h"
#include "wipe/log.h"
#include "../r/r_trace.h"
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifndef __EMSCRIPTEN__
#include "../disc_import.h"
#include "../disc_setup.h"
#endif

/* Startup stages return a process exit status, or -1 to continue startup. */
int host_configure(Host *host, int argc, char **argv)
{
    HostPlayback *player = &host->player;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    const int status = cli_parse(&host->cli, &host->cfg, argc, argv);
    if (status >= 0) return status;
    log_install();
#ifndef __EMSCRIPTEN__
    const int status_instance = host_claim_instance(&host->cli);
    if (status_instance >= 0) return status_instance;
    const char *import_image = host->cli.import_image;
    if (import_image) {
        DiscImport job = {0};
        job.lock = SDL_CreateMutex();
        const bool ok = job.lock && disc_import(&job, import_image, host->cfg.assets);
        if (ok) {
            log_printf(stderr, LOG_NEUTRAL, "imported %s into %s\n", import_image, host->cfg.assets);
            DiscSource source = {.mode = DISC_SOURCE_EXTRACTED};
            if ((!job.zip && SDL_strlcpy(source.image, import_image, sizeof source.image) >= sizeof source.image) ||
                !disc_source_save(host->cfg.assets, &source))
                log_printf(stderr, LOG_WARNING, "could not remember the imported disc source\n");
        } else log_printf(stderr, LOG_DIFFERENCE, "import failed: %s\n", job.lock ? job.error : SDL_GetError());
        SDL_DestroyMutex(job.lock);
        return ok ? 0 : 1;
    }
#endif
    if (*host->cfg.video_driver) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, host->cfg.video_driver);
    if (*host->cfg.audio_driver) SDL_SetHint(SDL_HINT_AUDIO_DRIVER, host->cfg.audio_driver);
#if defined(__linux__) && !defined(__ANDROID__)
    /* Don't let SDL retry software Vulkan for the setup window or CPU pictures.
     * A user-supplied SDL_RENDER_DRIVER takes precedence over these defaults. */
    if (!host->cli.headless) {
#ifdef __arm__
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengles2,opengl,software", SDL_HINT_DEFAULT);
#else
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengl,opengles2,software", SDL_HINT_DEFAULT);
#endif
    }
#endif

    config_local_directory(diag->screenshots, sizeof diag->screenshots, "screenshots");
    if (host->cli.recordings_dir) SDL_strlcpy(player->recordings, host->cli.recordings_dir, sizeof player->recordings);
    else config_local_directory(player->recordings, sizeof player->recordings, "recordings");

    config_local_directory(player->states, sizeof player->states, "states");
    diag->shot_dir = host->cli.shot_dir ? host->cli.shot_dir : diag->screenshots;

#ifdef SHIP_LAB
    if (host->cli.lab) {
        player->lab = lab_open(host->cli.lab);
        if (!player->lab) return 1;
        host->cli.replay = player->lab->path;
        host->cli.no_verify = true;
    }
    if (host->cli.lab_trace) {
        host->cli.no_verify = true;
        setenv("SHIP3OUT_LAB_TRACE", host->cli.lab_trace, 1);
    } else unsetenv("SHIP3OUT_LAB_TRACE");
#endif

    diag->desync_dir = host->cli.desync_dir;

    host->classic = &host->cfg.video[TIMING_C];
    host->r_profile = &host->cfg.video[TIMING_R];
    display->classic_cell = -1;
    for (unsigned i = 0; i < host->cfg.view.cell_count; i++) {
        if (host->cfg.view.cells[i].classic) display->classic_cell = (int)i;
    }
    host->profile = &host->cfg.video[timing_profile(&host->cfg.view)];
    host->turbo = host->cfg.turbo;

    if (host->cli.list_adapters) {
        bool video_ready = SDL_Init(SDL_INIT_VIDEO);
#ifndef __EMSCRIPTEN__
        if (!video_ready) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
            video_ready = SDL_Init(SDL_INIT_VIDEO);
        }
        if (!video_ready) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
            video_ready = SDL_Init(SDL_INIT_VIDEO);
        }
#endif
        if (!video_ready) {
            log_printf(stderr, LOG_DIFFERENCE, "SDL_Init: %s\n", SDL_GetError());
            return 1;
        }
        GpuAdapter adapters[GPU_ADAPTERS_MAX];
        unsigned count = open_gpu_adapters(adapters, GPU_ADAPTERS_MAX, !host->cli.headless);
        if (!count) {
            log_printf(stderr, LOG_DIFFERENCE, "no GPU adapters: %s\n", SDL_GetError());
            SDL_Quit();
            return 1;
        }
        for (unsigned i = 0; i < count; i++) printf("%u: %s\n", i, adapters[i].name);
        destroy_gpu_adapters(adapters, &count);
        SDL_Quit();
        return 0;
    }
    return -1;
}

int host_plan_session(Host *host)
{
    HostPlayback *player = &host->player;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    player->played = host->cli.recorded;
    if (host->cli.replay && !player->played) {
        char err[256];
        player->played = host->cli.replay_race
                             ? demo_load_race(host->cli.replay, host->cli.replay_race, err, sizeof err)
                             : demo_load(host->cli.replay, err, sizeof err);
        if (!player->played) {
            log_printf(stderr, LOG_DIFFERENCE, "%s\n", err);
            return 1;
        }
    }
    player->card_state = demo_session(player->played);
    player->exact_playback = player->card_state >= 0;
    player->played_original = demo_original(player->played);
    player->race_setup = demo_race_setup(player->played);
    player->race_demo = player->race_setup != NULL;
    player->rerecord = player->exact_playback && host->cli.record;
    if (player->rerecord && host->cli.legacy) {
        log_printf(stderr, LOG_DIFFERENCE, "native replays require --record, not --record-legacy\n");
        demo_close(player->played);
        return 2;
    }
#ifdef SHIP_LAB
    /* dev: the harness */
    static Dev harness;
    host->dev = &harness;
    for (int i = 0; i < DEV_MACHINES; i++) host->dev->saving[i] = -1;
    if (host->cli.dev_fifo && !(host->dev->on = dev_listen(host->cli.dev_fifo))) {
        log_printf(stderr, LOG_DIFFERENCE, "cannot listen on %s\n", host->cli.dev_fifo);
        return 1;
    }
#endif

    if (!machine_path(host->exe, sizeof host->exe)) {
        log_printf(stderr, LOG_DIFFERENCE, "cannot find the machines beside this program\n");
        return 1;
    }
#ifdef SHIP_PROCESSES
    signal(SIGPIPE, SIG_IGN); /* a machine process's socket may close first */
#endif

    /* The parser maps each display cell to its machine. Machine 0 leads. */

    host->topology.count = (int)host->cfg.view.count;
    host->topology.e_machine = -1;
    host->topology.p_machine = -1;
    for (int i = 0; i < host->topology.count; i++) {
        host->machines[i].kind = host->cfg.view.machines[i];
        host->machines[i].name = machine_name(host->machines[i].kind);
        if (host->machines[i].kind == MACHINE_E) host->topology.e_machine = i;
        if (host->machines[i].kind == MACHINE_P) host->topology.p_machine = i;
    }

    host->topology.pair = host->topology.count > 1;

    /* A list starts split; one cell has only one view.  Focus is a cell. */
    display->focus = host->cfg.view.cell_count > 1 ? -1 : 0;
    host->topology.game_only = host->topology.count == 1 && host->machines[REF].kind == MACHINE_G;
    host->topology.solo_game = host->topology.game_only && host->cfg.view.cell_count == 1;
#ifdef SHIP_LAB
    if ((player->lab || host->cli.lab_trace) &&
        (!host->topology.solo_game || !player->race_demo || (player->lab && getenv("SHIP3OUT_NO_REWIND")))) {
        fprintf(stderr, "Director lab requires a native race and a single classic or remastered view with history\n");
        return 2;
    }
    if (player->lab && demo_words(player->played) < lab_word(player->lab, UINT_MAX)) {
        fprintf(stderr, "Truncated case tape: %s\n", player->lab->path);
        return 1;
    }
#endif
    player->manual_native = host->cli.record && !host->cli.legacy && !host->cli.replay && host->topology.solo_game;
    player->record_legacy = host->cli.record && !player->manual_native && !player->rerecord;
    /* Live solo game keeps both ports connected for menu mode changes.
     * CLI playback and legacy runs keep their recorded or configured ports. */
    host->topology.pad_count = player->played                                       ? demo_pads(player->played)
                               : host->topology.solo_game && !player->record_legacy ? 2
                                                                                    : host->cfg.pads;
    bool keep_profile = host->cli.recorded != NULL;
#ifdef SHIP_LAB
    keep_profile |= player->lab != NULL || host->cli.lab_trace != NULL;
#endif
    if (player->exact_playback && !keep_profile) {
        const bool remastered = host->cfg.view.cells[0].r;
        const LinkSettings launch = game_settings(&host->cfg, remastered ? R_SCALE_MAX : 0, host->cfg.osd_mode,
                                                  host->turbo, remastered, true, true, host->topology.pad_count);
        demo_apply_profile(player->played, &launch);
    }
    setenv("SHIP3OUT_PADS", host->topology.pad_count == 2 ? "2" : "1", 1);
    /* Field-indexed recordings run on PAL fields (see race_steps). Never
     * apply this constraint to the editable renderer profile. */
    if (host->cli.legacy && host->profile->steps)
        log_printf(stderr, LOG_NEUTRAL, "--record-legacy uses Stock PAL; ignoring the detached simulation rate\n");
    if (player->record_legacy) {
        player->recording = demo_create(host->cli.record);
        if (!player->recording) {
            log_printf(stderr, LOG_DIFFERENCE, "cannot write %s\n", host->cli.record);
            return 1;
        }
        demo_record_pads(player->recording, host->topology.pad_count);
    }
    /* R draws the machine its cell names, which is G. */
    display->r_machine = -1;
    for (unsigned c = 0; c < host->cfg.view.cell_count; c++)
        if (host->cfg.view.cells[c].r) display->r_machine = (int)host->cfg.view.cells[c].machine;
    /* Keep Legacy's scanout with Classic: R can move its director camera
     * clear of walls. The second worker mirrors input, not cursors or sound.
     * Its unused RGB buffer holds the window's Classic presentation. */
    host->topology.dual_scene = display->r_machine >= 0 && display->classic_cell >= 0;
    display->classic_output = &host->machines[host->topology.count];

    /* The G whose race clock paces the window. */
    host->topology.sim_machine = -1;
    for (int i = 0; i < host->topology.count && host->topology.sim_machine < 0; i++)
        if (host->machines[i].kind == MACHINE_G) host->topology.sim_machine = i;
#ifdef SHIP_PROCESSES
    /* F8 can activate at any point. Keep R separate from any PAL picture
     * the user sees or compares, even when Classic isn't displayed. */
    host->topology.mirror_r =
        display->r_machine >= 0 && (host->topology.dual_scene || (host->topology.pair && !host->cli.decoupled) ||
                                    picture_on_view(&host->cfg.view, -1, host->topology.sim_machine));
#else
#endif
    /* Both native workers receive the same requests, even with the
     * emulators present. Their samples are independent of E/G checks. */
    host->topology.check_mirror = host->topology.dual_scene && host->cli.replay && !host->cli.decoupled;
    /* A single-machine trace observes its ordinary requests. In particular,
     * no peer parks the machine, repeats its pad or supplies its clock. */
    diag->audit_path = getenv("SHIP3OUT_RACE_AUDIT");

    if (diag->audit_path) {
        if (!host->cli.replay || host->topology.count != 1 || host->topology.dual_scene) {
            fprintf(stderr, "SHIP3OUT_RACE_AUDIT needs a single-view replay\n");
            return 1;
        }
        diag->audit = fopen(diag->audit_path, "wb");
        if (!diag->audit) {
            perror(diag->audit_path);
            return 1;
        }
    }
    diag->compare_psx = host->topology.p_machine >= 0 && host->topology.e_machine >= 0 && !host->cli.decoupled;
    diag->comparison = (host->topology.pair && host->topology.sim_machine >= 0 && !host->cli.decoupled) ||
                               (diag->audit && host->topology.e_machine >= 0)
                           ? "semantic"
                       : host->topology.check_mirror || diag->audit ? "mirror"
                                                                    : "none";

    display->scene_source = host->topology.mirror_r           ? display->classic_output
                            : host->topology.sim_machine >= 0 ? &host->machines[host->topology.sim_machine]
                                                              : NULL;

    diag->check_classic = display->classic_cell >= 0 && host->classic->draw_distance == SCENE_DRAW_ORIGINAL &&
                          picture_on_view(&host->cfg.view, -1, host->topology.sim_machine) && !host->cli.decoupled;

    display->classic_scene = host->topology.dual_scene ? calloc(1, sizeof *display->classic_scene) : &display->r_scene;
    if (!display->classic_scene) return 1;
    display->solo_r = display->r_machine >= 0 && host->cfg.view.cell_count == 1;
    display->requested_r = display->solo_r;

    display->r_traced = host->topology.solo_game && r_trace_open(); /* dev: scenes are read without R presenting */
    display->r_diagnostic = display->r_traced || getenv("SHIP3OUT_R_CHECK_PROJECTION") != NULL;
    /* Only Classic needs a standby Remastered device for F7. Legacy
     * presents G's framebuffer directly, without a scene consumer. */
    if (host->topology.solo_game && display->classic_cell >= 0) display->r_machine = REF;
    /* Even with verification off, refresh checks at their original requests. */
    player->demo_checks =
        player->played && (!host->cli.no_verify || player->rerecord) ? demo_check_count(player->played) : 0;
    /* Replay diagnostic: keep the two presentation policies in G, but
     * attach the consumers only on requested fields. No screenshots means
     * no renderer at all, not even an offscreen SDL GPU device. */
    host->topology.sparse_mirror = host->topology.game_only && host->topology.check_mirror && !diag->check_classic &&
                                   host->cli.headless && host->turbo && host->cli.no_verify && !HOST_DEV(host, on) &&
                                   !host->cli.record && !host->cli.perf_csv && !display->r_diagnostic &&
                                   !host->cli.shot && getenv("SHIP3OUT_SPARSE_REPLAY");

    host->topology.no_renderer = host->topology.sparse_mirror && !host->cli.range_count;
    /* Consumer stress diagnostic: cycle draws per new race picture. The
     * worker, page feedback and checkpoint paths never see the pattern. */
    diag->pattern = host->topology.solo_game && player->played && host->cli.headless && host->turbo && !HOST_DEV(host, on) &&
                            !host->cli.record && !host->cli.perf_csv && !display->r_diagnostic && !host->cli.shot &&
                            !host->cli.range_count
                        ? getenv("SHIP3OUT_PRESENT_PATTERN")
                        : NULL;

    if (diag->pattern && (!*diag->pattern || diag->pattern[strspn(diag->pattern, "0123456789")])) diag->pattern = NULL;
    diag->draw_count = diag->pattern;

    diag->probe = diag->pattern && getenv("SHIP3OUT_RETAIN_CHECK") ? calloc(1, sizeof *diag->probe) : NULL;
    diag->r_shot_frame = UINT32_MAX;
    return -1;
}

int host_start_workers(Host *host)
{
    HostPlayback *player = &host->player;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    /* Only solo E uses the requested aspect; comparison cells stay 4:3. */
    if (host->topology.count == 1 && host->machines[REF].kind != MACHINE_G && host->classic->aspect == ASPECT_16_9)
        setenv("goosestation_display_force_4_3_for_24bit", "zoom_16_9", 0);
    /* Core options keep the core's own names.  E's option lookup reads them
     * back from the environment, so the config controls the core directly. */
    for (unsigned i = 0; i < host->cfg.core_option_count; i++)
        setenv(host->cfg.core_options[i].key, host->cfg.core_options[i].value, 1);
    if (host->cli.verbose) setenv("SHIP3OUT_VERBOSE", "1", 1);
#ifndef SHIP_PROCESSES
    const bool g_thread = true; /* no machine processes here */
#else
    /* Beside E, the window renders sound for the comparison on the SPU model
     * G would share as a thread. */
    bool g_thread = !host->cli.g_process;
    for (int i = 0; i < host->topology.count; i++)
        if (host->machines[i].kind != MACHINE_G) g_thread = false;
#endif
#ifndef __EMSCRIPTEN__

    for (int i = 0; i < host->topology.count; i++) host->has_game |= host->machines[i].kind == MACHINE_G;

    host->read_only_assets = host->cli.isolated || host->cli.headless;
    const int disc_start = disc_session_start(&host->disc, &host->cfg, host->has_game, host->topology.e_machine >= 0,
                                              host->cli.play_image, host->read_only_assets);
    if (disc_start <= 0) return -disc_start;
    if (*host->disc.image ? setenv("SHIP3OUT_GAME_IMAGE", host->disc.image, 1) : unsetenv("SHIP3OUT_GAME_IMAGE")) {
        log_printf(stderr, LOG_DIFFERENCE, "could not set the game disc image environment\n");
        return 1;
    }
    if (host->has_game && setenv("SHIP3OUT_MUSIC_ASSETS", host->disc.root, 1)) {
        log_printf(stderr, LOG_DIFFERENCE, "could not set the music folder environment\n");
        return 1;
    }
#endif
#ifdef SHIP_PROCESSES
    unsetenv("SHIP3OUT_PSX_DISC");
    if (host->topology.p_machine >= 0) {
        char image[PATH_MAX];
        const char *path = host->cli.psx_disc;
        if (!path) {
            const char *base = SDL_GetBasePath();
            if (!base || snprintf(image, sizeof image, "%spsx/ship3out.cue", base) >= (int)sizeof image) return 1;
            if (access(image, F_OK) && snprintf(image, sizeof image, "%spsx/ship3out.chd", base) >= (int)sizeof image)
                return 1;
            path = image;
        }
        char resolved[PATH_MAX];
        if (!realpath(path, resolved) || access(resolved, R_OK) != 0) {
            log_printf(stderr, LOG_DIFFERENCE,
                       "[P] cannot read %s; run 'make psx' or 'make psx-chd', or pass --psx-disc FILE\n", path);
            return 1;
        }
        if (setenv("SHIP3OUT_PSX_DISC", resolved, 1)) return 1;
        setenv("goosestation_memory_card_1_type", "None", 1);
        setenv("goosestation_memory_card_2_type", "None", 1);
    }
#endif
    if ((host->topology.e_machine >= 0 || host->topology.p_machine >= 0) && !player->played)
        setenv("SHIP3OUT_E_DUALSHOCK", "1", 1);
    /* The two print the same lines, so only the first is let speak. */
    for (int i = 0; i < host->topology.count; i++)
        if (!start_machine(&host->machines[i], host->exe, &host->cfg, i > 0,
                           i == host->topology.p_machine ? "none" : diag->comparison,
                           g_thread && host->machines[i].kind == MACHINE_G))
            return 1;
    display->classic_output->name = machine_name(MACHINE_G);
    display->classic_output->kind = MACHINE_G;
    if (host->topology.mirror_r) {
        /* The primary G has inserted its cards before sending its hello. */
        if (host->card && !player->exact_playback) {
            host_select_mirror_cards(host->card_file[0], host->card_file[1], host->cfg.view.cells[0].r);
        }
        if (!start_machine(display->scene_source, host->exe, &host->cfg, true,
                           host->topology.check_mirror ? "mirror" : "none", false))
            return 1;
    }
    return -1;
}
