#define _GNU_SOURCE
#include "rewind.h"
#include "wipe/file_replace.h"
#include "wipe/log.h"
#include "wipe/pal.h"
#include "../transport.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { SLOT_TRAILER = 11 + 8 * 9 };

struct RacePoint {
    uint64_t ticks;
    uint32_t word, witness, race_k, delay, unplug;
    LinkControllers devices;
    bool actions, sample;
    int rate;
    /* Active race words never carry a controller settings screen or a
     * pending resume. Don't store a multi-kilobyte empty menu per substep. */
    union {
        unsigned char marks[2][offsetof(DemoMark, input_menu)]; /* race and optional enclosing session */
        DemoCursor cursor; /* read-only replay: resume at the next unconsumed input */
    };
};

void rewind_notice(Rewind *r, const char *message)
{
    snprintf(r->notice, sizeof r->notice, "Slot %u  |  %s", r->slot + 1, message);
    r->notice_until = SDL_GetTicks() + 1800;
    log_printf(stdout, LOG_NEUTRAL, "%s\n", r->notice);
}

void rewind_reset(Rewind *r)
{
    free(r->points);
    r->points = NULL;
    memset(r->saved, 0, sizeof r->saved);
    r->held = false;
    r->rate = -1;
    r->practice = false;
}

/* Grid starts, including cold restores, all start on the same tape boundary. */
void rewind_begin(Rewind *r, Machine *m, const Demo *demo)
{
    rewind_reset(r);
    m->entered = false;
    m->cursor = (DemoCursor){.settings = demo_settings(demo)};
}

bool rewind_contains(const Rewind *r, uint32_t word)
{
    return r->points && r->points[word % LINK_HISTORY_WORDS].word == word;
}

/* A viewer can still recover a tape position after G evicts the checkpoint. */
uint32_t rewind_position(const Rewind *r, uint32_t word)
{
    return r->points[word % LINK_HISTORY_WORDS].cursor.words;
}

uint32_t rewind_cached(const Rewind *r, const LinkFrame *f, int64_t word)
{
    if (!f->history_first || word < f->history_first || word > UINT32_MAX) return 0;
    return rewind_contains(r, (uint32_t)word) ? (uint32_t)word : 0;
}

void rewind_point(Rewind *r, Machine *m, Demo *race, Demo *session, bool viewing)
{
    const LinkFrame *f = &m->last;
    if (!f->history_word || f->halt || f->loading || f->phase != PHASE_RACE ||
        (!viewing && !(f->game_flags & (LINK_GAME_DRIVING_1 | LINK_GAME_DRIVING_2))))
        return;
    if (!r->points) r->points = calloc(LINK_HISTORY_WORDS, sizeof *r->points);
    if (!r->points) return;
    RacePoint *p = &r->points[f->history_word % LINK_HISTORY_WORDS];
    *p = (RacePoint){.word = f->history_word,
                     .ticks = rewind_ticks(f),
                     .witness = f->history_witness,
                     .race_k = m->race_k,
                     .delay = m->input_delay,
                     .unplug = m->unplug_delay,
                     .rate = r->rate,
                     .devices = m->delayed_controllers,
                     .actions = m->delayed_race_actions,
                     .sample = f->race_tick || (!f->next_event_ticks && f->physics_steps)};
    if (viewing) p->cursor = m->cursor;
    else {
        Demo *streams[] = {race, session};
        for (unsigned i = 0; i < SDL_arraysize(streams); ++i) {
            if (!streams[i]) continue;
            DemoMark mark;
            if (!demo_record_mark_fast(streams[i], &mark)) {
                p->word = 0;
                return;
            }
            memcpy(p->marks[i], &mark, sizeof p->marks[i]);
            p->rate = (mark.settings.flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT;
        }
    }
}

uint32_t rewind_find(const Rewind *r, const LinkFrame *f, uint64_t target, unsigned samples, bool viewing)
{
    /* A spectator can also reach samples before the first checkpoint by
     * replaying the tape. A live driver cannot branch there. */
    if (!r->points || (!viewing && !f->history_first)) return 0;
    const uint32_t first = viewing
                               ? (f->history_word >= LINK_HISTORY_WORDS ? f->history_word - LINK_HISTORY_WORDS + 1 : 1)
                               : f->history_first;
    uint32_t found = 0;
    const uint64_t now = rewind_ticks(f);
    bool between = samples && !r->points[f->history_word % LINK_HISTORY_WORDS].sample;
    for (uint32_t i = f->history_word; i > first;) {
        --i;
        const RacePoint *p = &r->points[i % LINK_HISTORY_WORDS];
        if (p->word != i || !p->sample) continue;
        if (now - p->ticks > 30ull * PSX_CPU_HZ || (r->held && r->origin - p->ticks > 30ull * PSX_CPU_HZ)) break;
        if (between) {
            between = false;
            continue;
        }
        found = i;
        if (samples ? !--samples : p->ticks <= target) break;
    }
    return found;
}

static bool restore_point(const Rewind *r, Machine *m, uint32_t word)
{
    const RacePoint *p = &r->points[word % LINK_HISTORY_WORDS];
    if (p->word != word || m->last.history_word != word || p->witness != m->last.history_witness ||
        p->ticks != rewind_ticks(&m->last)) {
        log_printf(stderr, LOG_DIFFERENCE, "Rewind mismatch at request %u: %08x vs %08x (%llu vs %llu)\n", word,
                   p->witness, m->last.history_witness, (unsigned long long)p->ticks,
                   (unsigned long long)rewind_ticks(&m->last));
        return false;
    }
    m->race_k = p->race_k;
    m->tex_display = 0;
    return true;
}

static void restore_delay(const RacePoint *p, Machine *m)
{
    m->input_delay = p->delay;
    m->delayed_controllers = p->devices;
    m->delayed_race_actions = p->actions;
    m->unplug_delay = p->unplug;
}

bool rewind_restore(Rewind *r, Machine *m, Demo *race, Demo *session, uint32_t word, bool viewing)
{
    if (!restore_point(r, m, word)) return false;
    const RacePoint *p = &r->points[word % LINK_HISTORY_WORDS];
    if (viewing) {
        m->cursor = p->cursor;
        return true;
    }
    Demo *streams[] = {race, session};
    for (unsigned i = 0; i < SDL_arraysize(streams); ++i) {
        if (!streams[i]) continue;
        DemoMark mark = {0};
        memcpy(&mark, p->marks[i], sizeof p->marks[i]);
        if (!demo_record_rewind(streams[i], &mark)) return false;
    }
    for (unsigned i = 0; i < STATE_SLOTS; ++i)
        if (r->saved[i] > word) r->saved[i] = 0;
    restore_delay(p, m);
    r->rate = p->rate == 1 ? 0 : p->rate;
    r->practice = true;
    return true;
}

/* A portable slot is a native tape ending at the saved ask. The trailer is
 * a comment to a demo player. Replace only after the entire slot is closed. */
bool rewind_save(Rewind *r, const char *directory, Demo *race, const Machine *m)
{
    char path[1100], tmp[1100];
    snprintf(path, sizeof path, "%s/slot-%u.dmo", directory, r->slot + 1);
    snprintf(tmp, sizeof tmp, "%s/slot-%u.pending", directory, r->slot + 1);
    if (!race || !SDL_CreateDirectory(directory) || !demo_record_copy(race, tmp)) return false;
    FILE *out = fopen(tmp, "ab");
    bool ok = false;
    if (out) {
        const LinkControllers *c = &m->delayed_controllers;
        ok = fprintf(out, "# rewind-1 %08x %08x %08x %08x %08x %08x %08x %08x\n", m->last.history_witness,
                     m->input_delay, m->unplug_delay, (unsigned)m->delayed_race_actions, c->axes[0], c->axes[1],
                     c->rumble, c->airbrakes) == SLOT_TRAILER;
        if (fclose(out)) ok = false;
    }
    if (!ok || !ship_file_replace(tmp, path)) {
        unlink(tmp);
        return false;
    }
    r->saved[r->slot] = m->last.history_word;
    return true;
}

Demo *rewind_open(Rewind *r, const char *directory, const char *source)
{
    char path[1100], error[256];
    r->expected = 0;
    r->from_slot = !source;
    if (!source) {
        snprintf(path, sizeof path, "%s/slot-%u.dmo", directory, r->slot + 1);
        FILE *in = fopen(path, "rb");
        if (!in) return NULL;
        LinkControllers *c = &r->devices;
        const bool valid = !fseek(in, -SLOT_TRAILER, SEEK_END) &&
                           fscanf(in, "# rewind-1 %8x %8x %8x %8x %8x %8x %8x %8x", &r->expected, &r->delay, &r->unplug,
                                  &r->actions, &c->axes[0], &c->axes[1], &c->rumble, &c->airbrakes) == 8;
        fclose(in);
        if (!valid) return NULL;
        source = path;
    }
    Demo *demo = demo_load(source, error, sizeof error);
    if (!demo_race_setup(demo)) {
        if (!demo) log_printf(stderr, LOG_WARNING, "%s\n", error);
        demo_close(demo);
        return NULL;
    }
    return demo;
}

void rewind_overlay(const Rewind *r, SDL_Renderer *renderer, SDL_FRect pane, const LinkFrame *f)
{
    char text[112];
    if (r->held) snprintf(text, sizeof text, "%.2f s  |  Practice", (double)(r->origin - rewind_ticks(f)) / PSX_CPU_HZ);
    else if (r->loading) snprintf(text, sizeof text, "Restoring slot %u ...", r->slot + 1);
    else if (SDL_GetTicks() < r->notice_until) SDL_strlcpy(text, r->notice, sizeof text);
    else if (r->practice && f->phase == PHASE_RACE) SDL_strlcpy(text, "Practice", sizeof text);
    else return;
    transport_notice(renderer, pane, text, r->held);
}

#ifdef SHIP_LAB
uint32_t rewind_review_word(const Rewind *r, uint32_t word)
{
    /* Pauses and the grid can offset the tape relative to the worker ring. */
    const RacePoint *p = &r->points[word % LINK_HISTORY_WORDS];
    uint32_t position;
    memcpy(&position, p->marks[0] + offsetof(DemoMark, words), sizeof position);
    return position;
}

uint32_t rewind_review_next(const Rewind *r, uint32_t word, uint32_t origin)
{
    while (word < origin) {
        ++word;
        const RacePoint *p = &r->points[word % LINK_HISTORY_WORDS];
        if (word == origin || (p->word == word && p->sample)) return word;
    }
    return 0;
}

bool rewind_review_restore(const Rewind *r, Machine *m, uint32_t word)
{
    if (!restore_point(r, m, word)) return false;
    restore_delay(&r->points[word % LINK_HISTORY_WORDS], m);
    return true;
}

/* Fast A/B: restore only after comparing the native inputs up to the fork.
 * Never carry a menu/resume pointer into a different tape. Complex prefixes
 * fall back to playing the new tape from its own grid, as headless audits do. */
uint32_t rewind_branch(Rewind *r, const Machine *m, const Demo *old, const Demo *next, unsigned fork, uint32_t witness,
                       unsigned span)
{
    const uint32_t word = rewind_cached(r, &m->last, (int64_t)m->last.history_word + fork - m->cursor.words);
    if (!word || demo_race_setup(old)->ghost_bytes ||
        memcmp(demo_race_setup(old), demo_race_setup(next), sizeof(LinkRaceSetup)))
        return 0;
    RacePoint *point = &r->points[word % LINK_HISTORY_WORDS];
    if (point->cursor.words != fork || point->witness != witness) return 0;
    DemoCursor a = {.settings = demo_settings(old)}, b = {.settings = demo_settings(next)};
    for (unsigned i = 0; i < fork; ++i) {
        demo_pad(old, &a, PHASE_RACE, UINT32_MAX);
        demo_pad(next, &b, PHASE_RACE, UINT32_MAX);
        if (a.resume || a.input_menu || memcmp(&a, &b, sizeof a)) return 0;
    }
    if (b.words != fork) return 0;
    point->cursor = b;
    /* Only the case window can contain a previously watched future. */
    for (unsigned i = 1; i < SDL_min(span, LINK_HISTORY_WORDS); ++i)
        r->points[(word + i) % LINK_HISTORY_WORDS].word = 0;
    return word;
}
#endif
