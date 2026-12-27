#include "playback.h"
#include "../host/audio.h"
#include <stdio.h>

static bool switch_tape(Host *host, HostTurn *turn, bool switching)
{
    HostPlayback *player = &host->player;
    PlaybackTurn *replay = &turn->replay;
    Lab *lab = player->lab;
    char error[256];
    Demo *next = demo_load(lab->path, error, sizeof error);
    const uint32_t end = host_viewer_end(player);
    if (!next || !demo_race_setup(next) || demo_words(next) < end || demo_pads(next) != host->topology.pad_count) {
        fprintf(stderr, "Cannot switch to %s: %s\n", lab->path, next ? "incompatible race tape" : error);
        demo_close(next);
        return false;
    }

    /* Audits must reproduce each tape from its own grid, never a cached fork. */
    if (switching && replay->viewing && !host->cli.headless)
        replay->rewind_word = lab_branch(lab, &player->timeline, turn->ref, player->played, next);
    replay->branch = replay->rewind_word != 0;
    if (replay->branch) replay->restart_viewer = false;
    else rewind_begin(&player->timeline, turn->ref, next);
    demo_close(player->played);
    replay->viewer = player->played = next;
    player->played_original = demo_original(next);
    player->race_setup = demo_race_setup(next);
    player->music_seed = demo_music_seed(next);
    replay->viewing = replay->branch;
    player->timeline.seek = host->cli.headless ? end : player->director.request;
    player->director = (Director){0};
    return true;
}

bool lab_playback_controls(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    PlaybackTurn *replay = &turn->replay;
    Lab *lab = player->lab;
    const uint32_t position = turn->ref->cursor.words;
    if (turn->escape_pressed || lab->action == LAB_QUIT) return false;
    if (player->timeline.seek) lab->panel.down = 0;
    if (player->director.request) player->director.request = lab_word(lab, player->director.request - 1);
    if (replay->viewing && !player->timeline.seek && !player->director.request && !lab->action &&
        position >= host_viewer_end(player)) {
        if (host->cli.headless) {
            if (!lab_next_verification(lab, position)) return false;
        } else if (!host->paused && lab->loop) lab->action = LAB_START;
        else host->paused = true;
    }
    if (!lab->action) return true;

    const bool switching = lab->action == LAB_SWITCH || lab->action == LAB_POLICY;
    if (!lab_action(lab, position, &player->director.request, &replay->restart_viewer, &host->paused)) {
        fprintf(stderr, "Cannot load case: %s\n", lab->path);
        host->failed = true;
        return false;
    }
    if (lab->driving) {
        player->timeline.practice = true;
        player->timeline.rate = lab->side ? (int)lab->cases[lab->index].rate : 0;
        turn->ref->input_delay = turn->ref->sent;
        turn->ref->delayed_controllers = turn->ref->controllers;
        turn->ref->delayed_race_actions = turn->ref->sent_race_actions;
        replay->viewer = NULL;
        replay->viewing = false;
        player->director = (Director){0};
    }
    if (replay->restart_viewer && !switch_tape(host, turn, switching)) {
        host->failed = true;
        return false;
    }
    clear_sound(host->machines, host->topology.count);
    host->timing.next_frame_ns = SDL_GetTicksNS();
    host->timing.event_ns = 0;
    return true;
}

void lab_limit_rewind(HostPlayback *player, PlaybackTurn *replay)
{
    const Lab *lab = player->lab;
    const uint32_t fork = lab->cases[lab->index].fork;
    if (rewind_position(&player->timeline, replay->rewind_word) < fork) {
        replay->rewind_word = 0;
        player->director.request = fork;
    }
}
