#ifndef SHIP_HOST_REWIND_H
#define SHIP_HOST_REWIND_H

#include "machine.h"

/* Window half of native race rewind. Points follow consumed G requests, not
 * presents. An uninterrupted live run uses no on-disk state files. */

enum { STATE_SLOTS = 3 };
typedef struct RacePoint RacePoint;

typedef struct {
    RacePoint *points;
    uint32_t slot, saved[STATE_SLOTS], expected, seek;
    uint32_t delay, unplug, actions;
    LinkControllers devices;
    bool loading, from_slot, practice, held, was_paused;
    int rate;
    uint64_t next, start, origin, target, notice_until;
    char notice[96];
} Rewind;

static inline uint64_t rewind_ticks(const LinkFrame *f)
{
    return ((uint64_t)f->instructions_hi << 32) | f->instructions_lo;
}

void rewind_notice(Rewind *r, const char *message);
void rewind_reset(Rewind *r);
void rewind_begin(Rewind *r, Machine *m, const Demo *demo);
bool rewind_contains(const Rewind *r, uint32_t word);
uint32_t rewind_position(const Rewind *r, uint32_t word);
uint32_t rewind_cached(const Rewind *r, const LinkFrame *f, int64_t word);
void rewind_point(Rewind *r, Machine *m, Demo *race, Demo *session, bool viewing);
uint32_t rewind_find(const Rewind *r, const LinkFrame *f, uint64_t target, unsigned samples, bool viewing);
bool rewind_restore(Rewind *r, Machine *m, Demo *race, Demo *session, uint32_t word, bool viewing);
bool rewind_save(Rewind *r, const char *directory, Demo *race, const Machine *m);
Demo *rewind_open(Rewind *r, const char *directory, const char *source);
void rewind_overlay(const Rewind *r, SDL_Renderer *renderer, SDL_FRect pane, const LinkFrame *f);
#ifdef SHIP_LAB
uint32_t rewind_review_word(const Rewind *r, uint32_t word);
uint32_t rewind_review_next(const Rewind *r, uint32_t word, uint32_t origin);
bool rewind_review_restore(const Rewind *r, Machine *m, uint32_t word);
uint32_t rewind_branch(Rewind *r, const Machine *m, const Demo *old, const Demo *next, unsigned fork, uint32_t witness,
                       unsigned span);
#endif

#endif
