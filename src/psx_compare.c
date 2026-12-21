#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "psx_compare.h"
#include "wipe/log.h"
#include "wipe/pal.h"

static void measure(PsxStream *s, const LinkFrame *frame)
{
    const LinkPsxStats *now = &frame->psx_stats;
    if (frame->phase != PHASE_RACE || frame->halt || frame->loading) {
        s->racing = false;
        return;
    }
    if (now->ram > s->peak_ram) s->peak_ram = now->ram;
    if (now->vram > s->peak_vram) s->peak_vram = now->vram;
    if (s->racing) {
        s->words += now->gpu_words - s->last.gpu_words;
        if (now->flips != s->last.flips) {
            const uint64_t t = ((uint64_t)now->cycles_hi << 32) | now->cycles_lo;
            const uint64_t previous = ((uint64_t)s->last.cycles_hi << 32) | s->last.cycles_lo;
            const unsigned flips = now->flips - s->last.flips;
            s->intervals += flips;
            s->cycles += t - previous;
            /* Half a field of tolerance separates PAL pairs from a missed blank. */
            if (t - previous > (uint64_t)flips * PSX_CPU_HZ / 25 + PSX_CPU_HZ / 100) s->late++;
        }
    }
    s->last = *now;
    s->racing = true;
}

static int order(const LinkPsxTick *a, const LinkPsxTick *b)
{
    if (a->session != b->session) return a->session < b->session ? -1 : 1;
    if (a->restart != b->restart) return a->restart < b->restart ? -1 : 1;
    return (a->tick > b->tick) - (a->tick < b->tick);
}

static void compare(PsxComparison *c, const LinkPsxTick *e, const LinkPsxTick *p)
{
    c->matched++;
    if (e->count == p->count && e->random == p->random &&
        !memcmp(e->ship, p->ship, e->count * sizeof *e->ship)) return;
    if (c->different++) return;
    log_printf(stdout, LOG_DIFFERENCE, "E vs P: first gameplay difference at session %u restart %u tick %u\n",
               e->session, e->restart, e->tick);
    if (e->count != p->count) printf("  ship count: E=%u P=%u\n", e->count, p->count);
    if (e->random != p->random) printf("  pickup RNG: E=%08x P=%08x\n", e->random, p->random);
    for (unsigned i = 0; i < e->count && i < p->count; i++) {
        const LinkPsxShip *a = &e->ship[i], *b = &p->ship[i];
        if (!memcmp(a, b, sizeof *a)) continue;
        if (a->buttons != b->buttons) printf("  ship %u held buttons: E=%04x P=%04x\n", i, a->buttons, b->buttons);
        if (a->controls != b->controls) printf("  ship %u controls: E=%08x P=%08x\n", i, a->controls, b->controls);
        const char *axis[] = {"x", "y", "z"};
        for (unsigned j = 0; j < 3; j++) {
            if (a->position[j] != b->position[j]) printf("  ship %u position.%s: E=%d P=%d\n", i, axis[j], a->position[j], b->position[j]);
            if (a->velocity[j] != b->velocity[j]) printf("  ship %u velocity.%s: E=%d P=%d\n", i, axis[j], a->velocity[j], b->velocity[j]);
            if (a->rotation[j] != b->rotation[j]) printf("  ship %u rotation.%s: E=%d P=%d\n", i, axis[j], a->rotation[j], b->rotation[j]);
        }
        if (a->speed != b->speed) printf("  ship %u speed: E=%d P=%d\n", i, a->speed, b->speed);
        if (a->progress != b->progress) printf("  ship %u progress: E=%d P=%d\n", i, a->progress, b->progress);
        if (a->lap != b->lap) printf("  ship %u lap: E=%d P=%d\n", i, a->lap, b->lap);
        break;
    }
}

static void missing(PsxComparison *c, unsigned side, const LinkPsxTick *t)
{
    if (!c->unpaired++)
        log_printf(stdout, LOG_DIFFERENCE, "E vs P: unmatched %c session %u restart %u tick %u\n",
                   side ? 'P' : 'E', t->session, t->restart, t->tick);
}

void psx_compare_feed(PsxComparison *c, unsigned side, const LinkFrame *frame, const LinkPsxTick *ticks)
{
    PsxStream *s = &c->side[side], *peer = &c->side[!side];
    const unsigned capacity = sizeof s->pending / sizeof *s->pending;
    measure(s, frame);
    for (unsigned i = 0; i < frame->psx_count; i++) {
        const LinkPsxTick *t = &ticks[i];
        while (peer->size && order(&peer->pending[peer->first], t) < 0) {
            missing(c, !side, &peer->pending[peer->first]);
            peer->first = (peer->first + 1) % capacity;
            peer->size--;
        }
        if (peer->size) {
            const LinkPsxTick *other = &peer->pending[peer->first];
            if (order(t, other) < 0) {
                missing(c, side, t);
                continue;
            }
            compare(c, side ? other : t, side ? t : other);
            peer->first = (peer->first + 1) % capacity;
            peer->size--;
        } else {
            if (s->size == capacity) {
                missing(c, side, &s->pending[s->first]);
                s->first = (s->first + 1) % capacity;
                s->size--;
            }
            s->pending[(s->first + s->size++) % capacity] = *t;
        }
    }
}

bool psx_compare_report(const PsxComparison *c, bool require_race)
{
    const unsigned missing_ticks = c->unpaired + c->side[0].size + c->side[1].size;
    const bool ok = (!require_race || c->matched) && !c->different && !missing_ticks;
    log_printf(stdout, ok ? LOG_MATCH : LOG_DIFFERENCE,
               "E vs P: %u gameplay ticks compared, %u different, %u unpaired (ships, controls and pickup RNG)\n",
               c->matched, c->different, missing_ticks);
    for (unsigned i = 0; i < 2; i++) {
        const PsxStream *s = &c->side[i];
        if (!s->cycles) continue;
        printf("[%c] race: %u flip intervals, %.3f FPS, %.3f ms mean, %.0f cycles/flip, %u over 50 ms, "
               "%llu GP0 words, sampled peak nonzero RAM %u B, VRAM ",
               i ? 'P' : 'E', s->intervals, (double)PSX_CPU_HZ * s->intervals / s->cycles,
               1000.0 * s->cycles / PSX_CPU_HZ / s->intervals, (double)s->cycles / s->intervals, s->late,
               (unsigned long long)s->words, s->peak_ram);
        if (s->peak_vram == UINT32_MAX) puts("unavailable");
        else printf("%u B\n", s->peak_vram);
    }
    return ok;
}
