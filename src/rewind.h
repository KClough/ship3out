/* Window half of native race rewind. Points follow consumed G requests, not
 * presents. An uninterrupted live run uses no on-disk state files. */
#ifndef SHIP_REWIND_H
#define SHIP_REWIND_H
#include <stddef.h>
#include "wipe/file_replace.h"

enum { STATE_SLOTS = 3, SLOT_TRAILER = 11 + 8 * 9 };

typedef struct {
    uint64_t ticks;
    uint32_t word, witness, race_k, delay, unplug;
    LinkControllers devices;
    bool actions, sample;
    int rate;
    /* Active race words never carry a controller settings screen or a
     * pending resume. Don't store a multi-kilobyte empty menu per substep. */
    unsigned char mark[offsetof(DemoMark, input_menu)];
} RacePoint;

typedef struct {
    RacePoint *points;
    uint32_t slot, saved[STATE_SLOTS], expected;
    uint32_t delay, unplug, actions;
    LinkControllers devices;
    bool loading, from_slot, practice, held, was_paused;
    int rate;
    uint64_t next, start, origin, target, notice_until;
    char notice[96];
} Rewind;

static void rewind_notice(Rewind *r, const char *message)
{
    snprintf(r->notice, sizeof r->notice, "Slot %u  |  %s", r->slot + 1, message);
    r->notice_until = SDL_GetTicks() + 1800;
    log_printf(stdout, LOG_NEUTRAL, "%s\n", r->notice);
}

static void rewind_reset(Rewind *r)
{
    free(r->points);
    r->points = NULL;
    memset(r->saved, 0, sizeof r->saved);
    r->held = false;
    r->rate = -1;
    r->practice = false;
}

static uint64_t rewind_ticks(const LinkFrame *f)
{
    return ((uint64_t)f->instructions_hi << 32) | f->instructions_lo;
}

static void rewind_point(Rewind *r, Machine *m, Demo *demo)
{
    const LinkFrame *f = &m->last;
    if (!f->history_word || f->halt || f->loading || f->phase != PHASE_RACE ||
        !(f->game_flags & (LINK_GAME_DRIVING_1 | LINK_GAME_DRIVING_2))) return;
    if (!r->points) r->points = calloc(LINK_HISTORY_WORDS, sizeof *r->points);
    if (!r->points) return;
    RacePoint *p = &r->points[f->history_word % LINK_HISTORY_WORDS];
    *p = (RacePoint){.word = f->history_word, .ticks = rewind_ticks(f), .witness = f->history_witness,
                     .race_k = m->race_k, .delay = m->input_delay, .unplug = m->unplug_delay,
                     .rate = r->rate,
                     .devices = m->delayed_controllers, .actions = m->delayed_race_actions,
                     .sample = f->race_tick || (!f->next_event_ticks && f->physics_steps)};
    if (demo) {
        DemoMark mark;
        if (!demo_record_mark_fast(demo, &mark)) p->word = 0;
        else memcpy(p->mark, &mark, sizeof p->mark);
        if (p->word) p->rate = (mark.settings.flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT;
    }
}

static uint32_t rewind_find(const Rewind *r, const LinkFrame *f, uint64_t target, unsigned samples)
{
    if (!r->points || !f->history_first) return 0;
    uint32_t found = 0;
    const uint64_t now = rewind_ticks(f);
    bool between = samples && !r->points[f->history_word % LINK_HISTORY_WORDS].sample;
    for (uint32_t i = f->history_word; i > f->history_first;) {
        --i;
        const RacePoint *p = &r->points[i % LINK_HISTORY_WORDS];
        if (p->word != i || !p->sample) continue;
        if (now - p->ticks > 30ull * PSX_CPU_HZ || (r->held && r->origin - p->ticks > 30ull * PSX_CPU_HZ)) break;
        if (between) { between = false; continue; }
        found = i;
        if (samples ? !--samples : p->ticks <= target) break;
    }
    return found;
}

static bool rewind_branch(Rewind *r, Machine *m, Demo *demo, uint32_t word)
{
    const RacePoint *p = &r->points[word % LINK_HISTORY_WORDS];
    if (p->word != word || m->last.history_word != word || p->witness != m->last.history_witness ||
        p->ticks != rewind_ticks(&m->last)) {
        log_printf(stderr, LOG_DIFFERENCE, "Rewind mismatch at request %u: %08x vs %08x (%llu vs %llu)\n",
                   word, p->witness, m->last.history_witness, (unsigned long long)p->ticks,
                   (unsigned long long)rewind_ticks(&m->last));
        return false;
    }
    if (demo) {
        DemoMark mark = {0};
        memcpy(&mark, p->mark, sizeof p->mark);
        if (!demo_record_rewind(demo, &mark)) return false;
    }
    for (unsigned i = 0; i < STATE_SLOTS; ++i) if (r->saved[i] > word) r->saved[i] = 0;
    m->input_delay = p->delay;
    m->delayed_controllers = p->devices;
    m->delayed_race_actions = p->actions;
    m->unplug_delay = p->unplug;
    m->race_k = p->race_k;
    m->tex_display = 0;
    r->rate = p->rate == 1 ? 0 : p->rate;
    r->practice = true;
    return true;
}

/* A portable slot is a native tape ending at the saved ask. The trailer is
 * a comment to a demo player. Replace only after the entire slot is closed. */
static bool rewind_save(Rewind *r, const char *directory, Demo *race, const Machine *m)
{
    char path[1100], tmp[1100];
    snprintf(path, sizeof path, "%s/slot-%u.dmo", directory, r->slot + 1);
    snprintf(tmp, sizeof tmp, "%s/slot-%u.pending", directory, r->slot + 1);
    if (!race || !SDL_CreateDirectory(directory) || !demo_record_copy(race, tmp)) return false;
    FILE *out = fopen(tmp, "ab");
    bool ok = false;
    if (out) {
        const LinkControllers *c = &m->delayed_controllers;
        ok = fprintf(out, "# rewind-1 %08x %08x %08x %08x %08x %08x %08x %08x\n",
                     m->last.history_witness, m->input_delay, m->unplug_delay, (unsigned)m->delayed_race_actions,
                     c->axes[0], c->axes[1], c->rumble, c->airbrakes) == SLOT_TRAILER;
        if (fclose(out)) ok = false;
    }
    if (!ok || !ship_file_replace(tmp, path)) { unlink(tmp); return false; }
    r->saved[r->slot] = m->last.history_word;
    return true;
}

static Demo *rewind_open(Rewind *r, const char *directory, const char *source)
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
            fscanf(in, "# rewind-1 %8x %8x %8x %8x %8x %8x %8x %8x", &r->expected, &r->delay,
                   &r->unplug, &r->actions, &c->axes[0], &c->axes[1], &c->rumble, &c->airbrakes) == 8;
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

static void rewind_overlay(const Rewind *r, SDL_Renderer *renderer, SDL_FRect pane, const LinkFrame *f)
{
    char text[112];
    if (r->held) snprintf(text, sizeof text, "<<  %.2f s  |  Practice", (double)(r->origin - rewind_ticks(f)) / PSX_CPU_HZ);
    else if (r->loading) snprintf(text, sizeof text, "Restoring slot %u ...", r->slot + 1);
    else if (SDL_GetTicks() < r->notice_until) SDL_strlcpy(text, r->notice, sizeof text);
    else if (r->practice && f->phase == PHASE_RACE) SDL_strlcpy(text, "Practice", sizeof text);
    else return;
    const float scale = SDL_clamp(pane.h / 420.f, 1.f, 4.f);
    float sx, sy;
    SDL_GetRenderScale(renderer, &sx, &sy);
    SDL_SetRenderScale(renderer, scale, scale);
    SDL_FRect rect = {(pane.x + pane.w * .5f) / scale - 4.f * strlen(text) - 6.f, pane.y / scale + 5, 12.f + 8.f * strlen(text), 18};
    SDL_SetRenderDrawColor(renderer, 12, 20, 34, 255);
    SDL_RenderFillRect(renderer, &rect);
    SDL_SetRenderDrawColor(renderer, 91, 240, 220, 255);
    SDL_RenderDebugText(renderer, rect.x + 6, rect.y + 5, text);
    SDL_SetRenderScale(renderer, sx, sy);
}
#endif
