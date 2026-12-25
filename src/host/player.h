#ifndef SHIP_HOST_PLAYER_H
#define SHIP_HOST_PLAYER_H

#include "director.h"
#include "rewind.h"
#ifdef SHIP_LAB
#include "../lab/bookmarks.h"
#include "../lab/lab.h"
#endif

typedef struct {
    char recordings[1024];
    char states[1024];
#ifdef SHIP_LAB
    Lab *lab;
    Bookmarks bookmarks;
    bool review, review_toggle;
    uint32_t review_origin; /* history request, retained through the return seek */
    uint32_t review_word, review_end; /* native race tape positions */
#endif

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

static inline uint32_t host_viewer_end(const HostPlayback *player)
{
#ifdef SHIP_LAB
    if (player->lab) return lab_word(player->lab, UINT32_MAX);
#endif
    return player->director.total;
}

#endif
