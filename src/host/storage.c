#define _GNU_SOURCE
#include "stages.h"
#include "storage.h"
#include "wipe/card_image.h"
#include "wipe/log.h"
#ifdef SHIP_LAB
#include "../lab/export.h"
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#endif

static char replay_card[1024];
/* E stages its own cards. Each non-writing G needs independent images too,
 * so a save followed by a load works within that worker's session. */
static char snapshot_dir[1024], snapshot_files[2][2][1070];

static void remove_card_snapshots(void)
{
    for (unsigned worker = 0; worker < 2; ++worker)
        for (unsigned slot = 0; slot < 2; ++slot)
            if (*snapshot_files[worker][slot]) unlink(snapshot_files[worker][slot]);
    rmdir(snapshot_dir);
}

static bool prepare_card_image(const char *path, unsigned slot, bool snapshot_game, bool snapshot_mirror)
{
    uint8_t image[MC_SIZE];
    if (access(path, F_OK) == 0) {
        if (!mc_read(path, image)) return false;
    } else {
        if (errno != ENOENT) return false;
        mc_format(image);
        if (!mc_save(path, image)) return false;
    }
    for (unsigned worker = 0; worker < 2; ++worker) {
        if (!(worker ? snapshot_mirror : snapshot_game)) continue;
        char *copy = snapshot_files[worker][slot];
        snprintf(copy, sizeof snapshot_files[worker][slot], "%s/%u-" SHIP_CARD_FILENAME, snapshot_dir, worker,
                 slot + 1);
        if (!mc_save(copy, image)) return false;
    }
    return true;
}

static char replay_card_file[sizeof replay_card + sizeof CARD_GAME_FILE];

static void remove_replay_card(void)
{
    unlink(replay_card_file);
    rmdir(replay_card);
}

/* An empty directory of its own under the system's temporary directory. */
bool host_temp_directory(char *dir, size_t size)
{
#ifdef _WIN32
    const char *temp = getenv("TEMP");
    if (!temp || snprintf(dir, size, "%s\\ship3out-XXXXXX", temp) >= (int)size) return false;
    return _mktemp(dir) && _mkdir(dir) == 0;
#else
#ifdef __SWITCH__
    /* The Switch has no temporary directory. */
    if (snprintf(dir, size, "sdmc:/switch/ship3out/replay-card-XXXXXX") >= (int)size) return false;
#elif defined(__ANDROID__)
    config_local_directory(dir, size, "replay-card-XXXXXX");
#else
    if (snprintf(dir, size, "/tmp/ship3out-XXXXXX") >= (int)size) return false;
#endif
    return mkdtemp(dir) != NULL;
#endif
}

int host_prepare_storage(Host *host)
{
    HostPlayback *player = &host->player;

    /* Music-off SPU state is reported separately, not part of acceptance.
     * The separate machines inherit the setting; an explicit environment
     * value wins over the config. */
    if (!host->cfg.music) setenv("SHIP3OUT_NO_MUSIC", "1", 0);
    /* The emulator's content lives outside the extracted assets: the core
     * boots the user's disc and BIOS, and the window only names them. */
    if (*host->cfg.disc) setenv("SHIP3OUT_DISC", host->cfg.disc, 1);
    if (*host->cfg.bios) setenv("SHIP3OUT_BIOS", host->cfg.bios, 1);
    if (*host->cfg.exe) setenv("SHIP3OUT_EXE", host->cfg.exe, 1);
    if (*host->cfg.core) setenv("SHIP3OUT_CORE", host->cfg.core, 1);
    setenv("SHIP3OUT_MUSIC", host->cfg.music ? "on" : "off", 1);
    /* Demos use no real cards. Live card ownership follows pane order, not the clock. */
    unsetenv("SHIP3OUT_CARD");
    unsetenv("SHIP3OUT_CARD_2");
    unsetenv("SHIP3OUT_CARD_AUTO");
    unsetenv("SHIP3OUT_MEMCARDS");
    unsetenv("SHIP3OUT_E_CARD_WRITE");
    if (player->exact_playback && !host->topology.game_only) {
        log_printf(stderr, LOG_DIFFERENCE, "game recordings cannot play alongside the emulator\n");
        return 2;
    }

    unsetenv("SHIP3OUT_TRIALS");
    if (host->topology.game_only && !host->cli.replay && !host->cli.record) {
        char directory[1024];
        config_local_directory(directory, sizeof directory, "timetrials");
        if (!host->cli.isolated && !host->cli.data_dir &&
            (!SDL_CreateDirectory(directory) || access(directory, W_OK) != 0)) {
            const char *base = SDL_GetBasePath();
            snprintf(directory, sizeof directory, "%stimetrials", base ? base : "");
        }
        if (SDL_CreateDirectory(directory)) setenv("SHIP3OUT_TRIALS", directory, 1);
        else log_printf(stderr, LOG_WARNING, "%s: %s\n", directory, SDL_GetError());
    }
    if (!host->cli.replay && !host->cli.record && host->topology.p_machine < 0) {
        config_local_directory(host->card_dir, sizeof host->card_dir, "memcard");
        const bool e_writes = host->cfg.view.machines[host->cfg.view.cells[0].machine] == MACHINE_E;
        const bool mirror_writes = host->topology.mirror_r && host->cfg.view.cells[0].r;
        const bool snapshot_game = (e_writes || mirror_writes) && host->topology.sim_machine >= 0;
        bool available = SDL_CreateDirectory(host->card_dir);
        if (available && (snapshot_game || host->topology.mirror_r)) {
            available = host_temp_directory(snapshot_dir, sizeof snapshot_dir);
            if (available && atexit(remove_card_snapshots)) {
                remove_card_snapshots();
                available = false;
            }
        }
        for (unsigned slot = 0; available && slot < 2; ++slot) {
            snprintf(host->card_file[slot], sizeof host->card_file[slot], "%s/" SHIP_CARD_FILENAME, host->card_dir,
                     slot + 1);
            available = prepare_card_image(host->card_file[slot], slot, snapshot_game,
                                           host->topology.mirror_r && !mirror_writes);
        }
        if (available) {
            if (host->topology.sim_machine >= 0) {
                host->card = snapshot_game ? snapshot_files[0][0] : host->card_file[0];
                setenv("SHIP3OUT_CARD_2", snapshot_game ? snapshot_files[0][1] : host->card_file[1], 1);
            }
            if (e_writes) setenv("SHIP3OUT_E_CARD_WRITE", "1", 1);
            setenv("SHIP3OUT_MEMCARDS", host->card_dir, 1);
        } else log_printf(stderr, LOG_WARNING, "%s: could not prepare the memory cards\n", host->card_dir);
    } else if (player->exact_playback && (player->card_state & DEMO_CARD_MASK)) {
        if (!host_temp_directory(replay_card, sizeof replay_card)) {
            perror("native replay card");
            return 1;
        }
        host->card = replay_card;
        snprintf(replay_card_file, sizeof replay_card_file, "%s/%s", host->card, CARD_GAME_FILE);
        if (atexit(remove_replay_card)) {
            remove_replay_card();
            return 1;
        }
        if ((player->card_state & DEMO_CARD_MASK) == 2 && !demo_restore_card(player->played, replay_card_file)) {
            perror("restoring native replay card");
            return 1;
        }
    }
    if (host->card) setenv("SHIP3OUT_CARD", host->card, 1);
    player->music_seed = player->exact_playback ? demo_music_seed(player->played) : 0;
    player->capture_native = host->topology.game_only && !host->cli.replay && !player->record_legacy;
    /* Preserve the recorded shuffle sequence. Unchecked saved races
     * without a playlist seed can still shuffle on each viewing. */
    if (player->capture_native ||
        (player->race_demo && !player->music_seed && !player->rerecord && !demo_check_count(player->played))) {
        SDL_Time now = 0;
        SDL_GetCurrentTime(&now);
        uint64_t rng = (uint64_t)now ^ SDL_GetPerformanceCounter();
        player->music_seed = 0x12345678u ^ (SDL_rand_bits_r(&rng) & UINT16_MAX);
    }
    /* Native recordings reproduce the boot card policy as well as the input. */
    if (player->capture_native || (host->topology.pair && host->card) ||
        (player->exact_playback && (player->card_state & DEMO_CARD_AUTO)))
        setenv("SHIP3OUT_CARD_AUTO", "1", 1);
    if (player->rerecord) {
        player->recording = demo_rerecord(player->played);
        if (!player->recording) {
            log_printf(stderr, LOG_DIFFERENCE, "cannot initialize native rerecording\n");
            return 1;
        }
    }
    player->capture_races = player->capture_native && host->topology.solo_game;
    player->indexed_session = player->played && demo_indexed(player->played);
    player->allow_history = host->topology.solo_game &&
                            (!host->cli.headless || HOST_DEV(host, on) || HOST_LAB_ACTIVE(player)) &&
                            !getenv("SHIP3OUT_NO_REWIND");
    player->practice_available = player->allow_history && player->capture_native;
    /* Only race tapes have an independent grid to seek from. Never replay a
     * checkpoint twice during verification or write duplicate input on copy. */
    player->cli_viewer = player->allow_history && player->race_demo && !player->demo_checks && !player->rerecord;

    player->profile_history = host->topology.solo_game && host->cli.replay && player->race_demo &&
                              getenv("SHIP3OUT_HISTORY_STATS") && !getenv("SHIP3OUT_NO_REWIND");

    player->timeline.rate = -1;
#ifdef SHIP_LAB
    if (player->lab) player->timeline.seek = player->lab->cases[0].fork;
    else if (player->cli_viewer && !host->cli.replay_race) {
        const uint32_t word = event_marker(host->cli.replay);
        if (word && word <= demo_words(player->played))
            player->bookmarks.words[player->bookmarks.count++] = word;
    }
#endif
    unsetenv("SHIP3OUT_RECORDINGS");
    if (player->capture_races && !player->manual_native) setenv("SHIP3OUT_RECORDINGS", player->recordings, 1);

    player->race_view = host->cli.race_view;

    if (player->race_demo)
        for (int i = 0; i < host->topology.count; i++)
            host->machines[i].cursor.settings = demo_settings(player->played);
    return -1;
}

void host_select_mirror_cards(const char *first, const char *second, bool writes)
{
    setenv("SHIP3OUT_CARD", writes ? first : snapshot_files[1][0], 1);
    setenv("SHIP3OUT_CARD_2", writes ? second : snapshot_files[1][1], 1);
}
