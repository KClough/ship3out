#define _GNU_SOURCE
#include "lab.h"
#include "wipe/pal.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lab_close(Lab *l)
{
    if (!l) return;
    free(l->tracks[0].points);
    free(l->tracks[1].points);
    free(l->cases);
    free(l);
}

unsigned lab_elapsed(const Lab *l, uint32_t word)
{
    const LabCase *c = &l->cases[l->index];
    const LabTrack *t = &l->tracks[l->side];
    if (word <= c->fork) return 0;
    const uint64_t ticks = t->points[SDL_min(word - c->fork, t->count - 1)].ticks;
    return SDL_min(c->duration_ms, (ticks * 1000 + PSX_CPU_HZ / 2) / PSX_CPU_HZ);
}

/* Nearest recorded request, not an equal fraction of two unequal tapes. */
unsigned lab_offset(const LabTrack *t, unsigned ms)
{
    const uint64_t ticks = (uint64_t)ms * PSX_CPU_HZ / 1000;
    unsigned lo = 0, hi = t->count;
    while (lo < hi) {
        const unsigned mid = lo + (hi - lo) / 2;
        if (t->points[mid].ticks < ticks) lo = mid + 1;
        else hi = mid;
    }
    if (lo && (lo == t->count || ticks - t->points[lo - 1].ticks <= t->points[lo].ticks - ticks)) --lo;
    return lo;
}

uint32_t lab_word(const Lab *l, unsigned ms)
{
    const LabCase *c = &l->cases[l->index];
    return c->fork + lab_offset(&l->tracks[l->side], SDL_min(ms, c->duration_ms));
}

static bool lab_select(Lab *l, unsigned index, bool recorded, unsigned side)
{
    LabCase *c = &l->cases[index];
    l->index = index;
    l->recorded = recorded && c->pair[1].id[0];
    const char *id = c->pair[l->recorded].id;
    l->side = side;
    l->stale = false;
    l->panel.case_number = 0;
    for (unsigned i = 0; i < 2; ++i) {
        LabTrack *t = &l->tracks[i];
        snprintf(l->path, sizeof l->path, "%s/%s-%c.tsv", l->dir, id, 'a' + i);
        FILE *f = fopen(l->path, "r");
        if (!f) return false;
        char line[256];
        t->count = 0;
        unsigned cap = 0;
        while (fgets(line, sizeof line, f)) {
            LabPoint p;
            unsigned word;
            char extra;
            if (sscanf(line, "%u %" SCNu64 " %" SCNx32 " %d %d %d %d %d %d %d %c", &word, &p.ticks, &p.witness, &p.x,
                       &p.z, &p.vx, &p.vz, &p.speed, &p.shield, &p.contact, &extra) != 10 ||
                word != c->fork + t->count || p.ticks > 3600ull * PSX_CPU_HZ ||
                (t->count ? t->points[t->count - 1].ticks > p.ticks : p.ticks != 0))
                break;
            if (t->count == cap) {
                cap = cap ? 2 * cap : 256;
                LabPoint *points = realloc(t->points, cap * sizeof *points);
                if (!points) break;
                t->points = points;
            }
            t->points[t->count++] = p;
        }
        const bool ok =
            feof(f) && t->count && t->points[t->count - 1].ticks * 1000 >= (uint64_t)c->duration_ms * PSX_CPU_HZ;
        fclose(f);
        if (!ok) return false;
    }
    if (l->tracks[0].points[0].witness != l->tracks[1].points[0].witness) return false;
    snprintf(l->path, sizeof l->path, "%s/%s-%c.dmo", l->dir, id, 'a' + side);
    return true;
}

Lab *lab_open(const char *dir)
{
    Lab *l = calloc(1, sizeof *l);
    if (!l || strlen(dir) > 1024) {
        free(l);
        return NULL;
    }
    l->dir = dir;
    l->loop = true;
    snprintf(l->path, sizeof l->path, "%s/cases.tsv", dir);
    FILE *f = fopen(l->path, "r");
    if (!f) goto bad;
    char line[512];
    unsigned cap = 0;
    while (fgets(line, sizeof line, f)) {
        LabCase c = {0};
        LabPair *h = &c.pair[0], *r = &c.pair[1];
        int used = 0;
        line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "%32[a-zA-Z0-9_-]\t%u\t%u\t%u\t%u\t%u\t%16[^\t]\t%48[^\t]\t%95[^\t]%n", h->id, &c.rate,
                   &c.fork, &h->event_ms, &c.duration_ms, &h->score, h->category, h->title, h->note, &used) != 9 ||
            (c.rate != 2 && c.rate != 4 && c.rate != 8) || !c.fork || !c.duration_ms || h->event_ms > c.duration_ms ||
            c.duration_ms > 3600000)
            goto bad;
        if (line[used]) {
            char end;
            if (line[used] != '\t' ||
                sscanf(line + used + 1, "%32[a-zA-Z0-9_-]\t%u\t%u\t%16[^\t]\t%48[^\t]\t%95[^\t]%c",
                       r->id, &r->score, &r->event_ms, r->category, r->title, r->note, &end) != 6 ||
                r->event_ms > c.duration_ms || !strcmp(h->id, r->id))
                goto bad;
        }
        if (l->count == cap) {
            cap = cap ? cap * 2 : 32;
            LabCase *cases = realloc(l->cases, cap * sizeof *cases);
            if (!cases) goto bad;
            l->cases = cases;
        }
        l->cases[l->count++] = c;
    }
    if (ferror(f) || !l->count) goto bad;
    fclose(f);
    snprintf(l->path, sizeof l->path, "%s/reviews.tsv", dir);
    f = fopen(l->path, "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            char id[33], verdict[12];
            if (sscanf(line, "%32[^\t]\t%11[a-z]", id, verdict) != 2) continue;
            for (unsigned i = 0; i < l->count; ++i) {
                for (unsigned j = 0; j < 2; ++j) {
                    LabPair *p = &l->cases[i].pair[j];
                    if (!strcmp(p->id, id))
                        SDL_strlcpy(p->verdict, strcmp(verdict, "clear") ? "" : verdict, sizeof p->verdict);
                }
            }
        }
        fclose(f);
        f = NULL;
    } else if (errno != ENOENT) goto bad;
    if (lab_select(l, 0, true, 0)) return l;
bad:
    fprintf(stderr, "Cannot read director case pack: %s\n", l->path);
    if (f) fclose(f);
    lab_close(l);
    return NULL;
}

static void lab_review(Lab *l, const char *verdict)
{
    LabPair *c = &l->cases[l->index].pair[l->recorded];
    if (l->stale && !strcmp(verdict, "confirm")) {
        SDL_strlcpy(l->message, "State differs - regenerate this case", sizeof l->message);
        return;
    }
    char path[1100];
    snprintf(path, sizeof path, "%s/reviews.tsv", l->dir);
    FILE *f = fopen(path, "a");
    bool ok = f && fprintf(f, "%s\t%s\t%s\n", c->id, verdict, l->comment) > 0;
    if (f && fclose(f)) ok = false;
    if (!ok) {
        SDL_strlcpy(l->message, "Cannot write reviews.tsv", sizeof l->message);
        return;
    }
    for (unsigned i = 0; i < l->count; ++i) {
        LabPair *p = &l->cases[i].pair[l->recorded];
        if (!strcmp(p->id, c->id)) SDL_strlcpy(p->verdict, strcmp(verdict, "clear") ? verdict : "", sizeof p->verdict);
    }
    l->comment[0] = 0;
    SDL_strlcpy(l->message, "Review saved", sizeof l->message);
}

bool lab_text_event(Lab *l, const SDL_Event *ev)
{
    if (ev->type == SDL_EVENT_TEXT_INPUT) {
        size_t n = strlen(l->comment);
        for (const char *p = ev->text.text; *p && n + 1 < sizeof l->comment; ++p)
            if (*p >= 32 && *p <= 126) l->comment[n++] = *p;
        l->comment[n] = 0;
    } else if (ev->type == SDL_EVENT_KEY_DOWN) {
        const size_t n = strlen(l->comment);
        switch (ev->key.scancode) {
        case SDL_SCANCODE_ESCAPE:
            l->comment[0] = 0;
            l->editing = false;
            break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
            l->editing = false;
            break;
        case SDL_SCANCODE_BACKSPACE:
            if (n) l->comment[n - 1] = 0;
            break;
        default:
            break;
        }
    } else return ev->type == SDL_EVENT_KEY_UP;
    return true;
}

/* Selection changes are committed only between requests, never mid-frame. */
bool lab_action(Lab *l, uint32_t position, uint32_t *request, bool *restart, bool *paused)
{
    const LabCase *c = &l->cases[l->index];
    const LabPair *pair = &c->pair[l->recorded];
    LabAction action = l->action;
    l->action = LAB_NONE;
    l->message[0] = 0;
    if (action == LAB_VERIFY) {
        if (l->side) {
            /* After Recorded B, check Hold at the same fork. After Hold B,
             * open the next case at its default policy. */
            const uint32_t witness = l->tracks[0].points[0].witness;
            const bool next = !l->recorded;
            if (!lab_select(l, l->index + next, next, 0) || (!next && l->tracks[0].points[0].witness != witness))
                return false;
            *request = l->cases[l->index].fork;
            *restart = true;
            return true;
        }
        action = LAB_SWITCH;
    }
    if (action == LAB_FILTER) {
        l->flagged_only = !l->flagged_only;
        if (!l->flagged_only || !strcmp(pair->verdict, "flag")) return true;
        action = LAB_NEXT;
    }
    switch (action) {
    case LAB_BROWSE:
        l->panel.hover = 0;
        l->choice = l->index;
        if (!l->browsing) l->resume = !*paused;
        l->browsing = !l->browsing;
        *paused = l->browsing || !l->resume;
        break;
    case LAB_DRIVE:
        l->driving = !l->driving;
        if (l->driving) l->return_word = position;
        else {
            *restart = true;
            *request = l->return_word;
        }
        *paused = !l->driving;
        break;
    case LAB_PICK:
    case LAB_NEXT:
    case LAB_PREV: {
        unsigned next = l->index;
        if (action == LAB_PICK) {
            next = l->choice;
            l->browsing = l->flagged_only = false;
            *paused = !l->resume;
            if (next == l->index) break;
        } else do {
                next = (next + (action == LAB_NEXT ? 1 : l->count - 1)) % l->count;
                const LabCase *candidate = &l->cases[next];
                if (!l->flagged_only || !strcmp(candidate->pair[l->recorded && candidate->pair[1].id[0]].verdict, "flag")) break;
            } while (next != l->index);
        if (next == l->index) {
            if (strcmp(pair->verdict, "flag")) l->flagged_only = false;
            SDL_strlcpy(l->message, "No other matching cases", sizeof l->message);
            break;
        }
        if (!lab_select(l, next, l->recorded, 0)) return false;
        l->editing = false;
        l->comment[0] = 0;
        *restart = true;
        *request = l->cases[next].fork;
        break;
    }
    case LAB_POLICY:
    case LAB_SWITCH: {
        const unsigned ms = lab_elapsed(l, position);
        if (action == LAB_POLICY) {
            if (!c->pair[1].id[0]) break;
            if (*l->comment) {
                SDL_strlcpy(l->message, "Save or discard the note before changing input", sizeof l->message);
                break;
            }
            const uint32_t witness = l->tracks[0].points[0].witness;
            if (!lab_select(l, l->index, !l->recorded, l->side) || l->tracks[0].points[0].witness != witness)
                return false;
        } else {
            l->side ^= 1;
            snprintf(l->path, sizeof l->path, "%s/%s-%c.dmo", l->dir, pair->id, 'a' + l->side);
        }
        *request = lab_word(l, ms);
        *restart = true;
        break;
    }
    case LAB_SLOW:
        l->slow = !l->slow;
        break;
    case LAB_LOOP:
        l->loop = !l->loop;
        break;
    case LAB_EVENT:
        *request = lab_word(l, pair->event_ms);
        *paused = true;
        break;
    case LAB_START:
        *request = c->fork;
        break;
    case LAB_COMMENT:
        l->editing = !l->editing;
        *paused = true;
        break;
    case LAB_CONFIRM:
        lab_review(l, "confirm");
        break;
    case LAB_REJECT:
        lab_review(l, "reject");
        break;
    case LAB_FLAG:
        lab_review(l, "flag");
        break;
    case LAB_CLEAR:
        lab_review(l, "clear");
        break;
    default:
        break;
    }
    return true;
}

uint32_t lab_branch(const Lab *l, Rewind *r, const Machine *m, const Demo *old, const Demo *next)
{
    if (l->stale) return 0;
    return rewind_branch(r, m, old, next, l->cases[l->index].fork, l->tracks[l->side].points[0].witness,
                         SDL_max(l->tracks[0].count, l->tracks[1].count));
}
