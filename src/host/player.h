#ifndef SHIP_HOST_PLAYER_H
#define SHIP_HOST_PLAYER_H

#include "director.h"
#include "rewind.h"

typedef struct {
    char recordings[1024];
    char states[1024];

    Demo *played;
    Demo *recording;
    int card_state;
    bool exact_playback;
    LinkOriginal played_original;
    const LinkRaceSetup *race_setup;
    bool race_demo;
    bool rerecord;
    bool manual_native;
    bool record_legacy;
    uint32_t demo_checks;

    uint32_t music_seed;
    bool capture_native;
    bool capture_races;
    bool indexed_session;
    bool allow_history;
    bool practice_available;
    bool cli_viewer;
    Director director;
    bool profile_history;
    Rewind timeline;
    Demo *watched;
    bool watch_stopping;
    bool post_race;
    unsigned race_view;
    uint16_t watch_held;
    Demo *race_rec;
    Demo *completed_race;
    uint32_t save_status;
    uint32_t race_loads;
    bool race_paused;

    unsigned recording_steps;
} HostPlayback;

#endif
