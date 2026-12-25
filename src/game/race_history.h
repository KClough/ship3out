/* In-process only. Never serialize a pointer, worker stack or graphics handle.
 * Save before a race update, where the continuation is just its ordinal.
 * The game can then resume on a fresh stack on every supported platform. */
#ifndef SHIP_RACE_HISTORY_H
#define SHIP_RACE_HISTORY_H
#include "race_memory.h"
#include "psyz_memory.h"
#include <stdlib.h>
#include <string.h>

enum { HISTORY_PAGE = 1024, HISTORY_PERIOD = 8, HISTORY_COUNT = 100 };
static size_t history_pages;
static uint64_t checkpoint_ns, checkpoint_peak;
static unsigned checkpoint_count;

typedef struct {
    unsigned refs;
    unsigned char bytes[HISTORY_PAGE];
} HistoryPage;

typedef struct {
    HistoryPage **pages;
    size_t count, capacity;
    uint32_t update, word;
} RaceImage;

typedef struct {
    RaceImage *image, *previous;
    size_t page;
    bool loading;
} ImageVisit;

static void image_release(RaceImage *image)
{
    while (image->count) {
        HistoryPage *p = image->pages[--image->count];
        if (!--p->refs) {
            free(p);
            --history_pages;
        }
    }
    image->word = 0;
}

static bool image_visit(void *context, void *data, size_t bytes)
{
    ImageVisit *v = context;
    RaceImage *image = v->image;
    unsigned char *at = data;
    while (bytes) {
        const size_t n = bytes < HISTORY_PAGE ? bytes : HISTORY_PAGE;
        if (v->loading) {
            if (v->page >= image->count) return false;
            memcpy(at, image->pages[v->page]->bytes, n);
        } else {
            if (image->count == image->capacity) {
                const size_t size = image->capacity ? image->capacity * 2 : 4096;
                HistoryPage **pages = realloc(image->pages, sizeof *pages * size);
                if (!pages) return false;
                image->pages = pages;
                image->capacity = size;
            }
            HistoryPage *page = v->previous && v->page < v->previous->count ? v->previous->pages[v->page] : NULL;
            if (page && !memcmp(page->bytes, at, n)) ++page->refs;
            else {
                page = malloc(sizeof *page);
                if (!page) return false;
                ++history_pages;
                page->refs = 1;
                memcpy(page->bytes, at, n);
                if (n < HISTORY_PAGE) memset(page->bytes + n, 0, HISTORY_PAGE - n);
            }
            image->pages[image->count++] = page;
        }
        ++v->page;
        at += n;
        bytes -= n;
    }
    return true;
}

/* Keep only worker inputs, not the window's adapter lists, menu glyphs etc.
 * An SDK field can split a tick, so the tape includes non-physics asks too. */
typedef struct {
    LinkSettings settings;
    LinkControllers controllers;
    uint32_t pad, dev, view, steps, flags;
    LinkRaceResume resume;
} RaceWord;

static struct {
    RaceImage images[HISTORY_COUNT];
    unsigned first, count;
    uint32_t word, latest, target, update;
    bool entering, disabled;
    RaceWord *words;
} history;

static RaceImage *history_at(unsigned i)
{
    return &history.images[(history.first + i) % HISTORY_COUNT];
}

static void history_clear(void)
{
    if (history.count && getenv("SHIP3OUT_HISTORY_STATS")) {
        size_t bytes = history_pages * sizeof(HistoryPage) + LINK_HISTORY_WORDS * sizeof(RaceWord);
        for (unsigned i = 0; i < HISTORY_COUNT; ++i)
            bytes += history_at(i)->capacity * sizeof(HistoryPage *);
        fprintf(stderr, "rewind: %u checkpoints, %zu bytes, %u captures, mean %llu us, max %llu us\n",
                history.count, bytes, checkpoint_count, (unsigned long long)(checkpoint_ns / checkpoint_count / 1000),
                (unsigned long long)(checkpoint_peak / 1000));
        const ShipRaceReplay *replay = &game.race.replay;
        fprintf(stderr, "post-race: %zu frames %zu samples, %zu used, %zu reserved\n",
                replay->count, replay->sample_count,
                replay->count * sizeof *replay->frames + replay->sample_count * sizeof *replay->samples,
                replay->capacity * sizeof *replay->frames + replay->sample_capacity * sizeof *replay->samples);
    }
    checkpoint_ns = checkpoint_peak = checkpoint_count = 0;
    for (unsigned i = 0; i < HISTORY_COUNT; ++i) {
        RaceImage *image = history_at(i);
        image_release(image);
        free(image->pages);
    }
    free(history.words);
    memset(&history, 0, sizeof history);
}

static bool history_visit(ImageVisit *v)
{
    return race_memory(&game, image_visit, v) && ship_psyz_memory(image_visit, v) &&
           image_visit(v, &schedule, sizeof schedule) && image_visit(v, &race_anchor, sizeof race_anchor) &&
           image_visit(v, &race_motion, sizeof race_motion) && image_visit(v, &race_sample, sizeof race_sample) &&
           image_visit(v, &race_tick_busy, sizeof race_tick_busy) && ship_scene_memory(image_visit, v);
}

/* These two continuations outlive the rolling window but not the course.
 * A spectator can return to results even after seeking back to the grid. */
static RaceImage grid_image, results_image;

static void results_clear(void)
{
    image_release(&grid_image);
    free(grid_image.pages);
    grid_image = (RaceImage){0};
    image_release(&results_image);
    free(results_image.pages);
    results_image = (RaceImage){0};
}

static bool image_restore(RaceImage *image)
{
    ImageVisit visit = {.image = image, .loading = true};
    return image->count && history_visit(&visit) && visit.page == image->count;
}

static void history_checkpoint(uint32_t update)
{
    if (!history.word || history.target || update % HISTORY_PERIOD || race_countdown_state.halt) return;
    if (history.count && history.word <= history_at(history.count - 1)->word) return;
    const uint64_t start = ship_cpu_now();
    if (history.count == HISTORY_COUNT) {
        image_release(history_at(0));
        history.first = (history.first + 1) % HISTORY_COUNT;
        --history.count;
    }
    RaceImage *image = history_at(history.count);
    ImageVisit v = {.image = image, .previous = history.count ? history_at(history.count - 1) : NULL};
    if (!history_visit(&v)) {
        history_clear();
        history.disabled = true;
        log_printf(stderr, LOG_WARNING, "Cannot allocate rewind history\n");
        return;
    }
    image->word = history.word;
    image->update = update;
    ++history.count;
    const uint64_t elapsed = ship_cpu_now() - start;
    ++checkpoint_count;
    checkpoint_ns += elapsed;
    if (elapsed > checkpoint_peak) checkpoint_peak = elapsed;
}

/* Leave a complete checkpoint interval to regenerate display pages and
 * renderers' scene queues. A seek never revives stale scene allocations. */
static uint32_t history_first(void)
{
    return history.count > 1 ? history_at(1)->word : 0;
}

static bool history_seek(uint32_t word, uint32_t race_demo)
{
    if (!history_first() || word < history_first() || word > history.latest) return false;
    unsigned end = history.count;
    while (history_at(end - 1)->word > word) --end;
    bool keep_future = (race_demo & LINK_RACE_BLIND) != 0;
#ifdef SHIP_LAB
    if (race_demo & LINK_RACE_BRANCH) keep_future = false;
#endif
    if (!keep_future) {
        /* A driver or an explicit lab fork replaces the subsequent inputs. */
        while (history.count > end) image_release(history_at(--history.count));
        history.latest = word;
    }
    RaceImage *image = history_at(end - 2);
    if (!image_restore(image)) return false;
    history.word = image->word;
    history.update = image->update;
    history.entering = true;
    history.target = word;
    return true;
}

static void history_input(LinkAsk *ask)
{
    RaceWord *word = &history.words[history.word % LINK_HISTORY_WORDS];
    if (!history.target) {
        *word = (RaceWord){ask->settings, ask->controllers, ask->pad, ask->dev, ask->race_demo,
                           ask->race_steps, ask->scene_flags, ask->resume};
    } else {
        ask->settings = word->settings;
        ask->controllers = word->controllers;
        ask->pad = word->pad;
        ask->dev = word->dev;
        /* Camera and HUD belong to the viewer, not the recorded inputs. */
        const unsigned view = LINK_RACE_DIRECTOR | LINK_RACE_HIDE_HUD | LINK_RACE_DIRECTOR_CLEARANCE;
        ask->race_demo = (word->view & ~view) | (ask->race_demo & view);
        ask->race_steps = word->steps;
        ask->scene_flags = word->flags & ~(LINK_SCENE_DEFER | LINK_SCENE_SEEK);
        if (history.word != history.target) ask->scene_flags |= LINK_SCENE_DEFER;
        ask->resume = word->resume;
    }
}
#endif
