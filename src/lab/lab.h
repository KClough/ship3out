#ifndef SHIP_HOST_LAB_H
#define SHIP_HOST_LAB_H

#include "../host/rewind.h"
#include "panel_state.h"

/* Optional director case pack. A manifest indexes native race tapes, not
 * snapshots of a particular build. Keep only the current pair of traces. */

typedef enum {
    LAB_NONE,
    LAB_PREV,
    LAB_NEXT,
    LAB_SWITCH,
    LAB_POLICY,
    LAB_VERIFY,
    LAB_LOOP,
    LAB_EVENT,
    LAB_CONFIRM,
    LAB_REJECT,
    LAB_FLAG,
    LAB_CLEAR,
    LAB_FILTER,
    LAB_COMMENT,
    LAB_QUIT,
    LAB_START,
    LAB_SLOW,
    LAB_BROWSE,
    LAB_PICK,
    LAB_DRIVE
} LabAction;

typedef struct {
    char id[33], category[17], title[49], note[96], verdict[12];
    unsigned event_ms, score;
} LabPair;

typedef struct {
    unsigned rate, fork, duration_ms;
    LabPair pair[2]; /* Hold, Recorded (absent in old packs). */
} LabCase;

typedef struct {
    uint64_t ticks;
    uint32_t witness;
    int x, z, vx, vz, speed, shield, contact;
} LabPoint;

typedef struct {
    LabPoint *points;
    unsigned count;
} LabTrack;

typedef struct {
    LabPanel panel;
    const char *dir;
    char path[1100], message[96], comment[96];
    LabCase *cases;
    unsigned count, index, side;
    bool loop, flagged_only, stale, slow, editing;
    bool browsing, driving, resume, recorded;
    unsigned sort, choice, return_word;
    SDL_FRect bounds;
    LabAction action;
    LabTrack tracks[2];
} Lab;

void lab_close(Lab *l);
unsigned lab_elapsed(const Lab *l, uint32_t word);
unsigned lab_offset(const LabTrack *t, unsigned ms);
uint32_t lab_word(const Lab *l, unsigned ms);
Lab *lab_open(const char *dir);
bool lab_text_event(Lab *l, const SDL_Event *ev);
bool lab_action(Lab *l, uint32_t position, uint32_t *request, bool *restart, bool *paused);
uint32_t lab_branch(const Lab *l, Rewind *r, const Machine *m, const Demo *old, const Demo *next);

bool lab_event(Lab *l, SDL_Renderer *renderer, SDL_Event *event);
bool lab_panel_event(Lab *l, SDL_Renderer *renderer, SDL_Event *event);
void lab_panel_draw(Lab *l, SDL_Renderer *renderer, SDL_FRect pane, float density, uint32_t word);
bool lab_browser_event(Lab *l, SDL_Renderer *renderer, SDL_Event event);
void lab_browser_draw(Lab *l, SDL_Renderer *renderer, SDL_FRect pane);

#endif
