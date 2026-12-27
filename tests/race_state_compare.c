/* Compare two native race audits, with and without presentation. This is not
 * an E/G profile: both writers emit the complete registry in entity order. */
#include "wipe/semantic.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    FILE *file;
    const char *path;
    uint8_t block[LINK_MAX_SEMANTIC];
    size_t at, size;
} Stream;

typedef struct {
    SemKey key;
    uint32_t items;
    const uint8_t *at, *end;
} Sample;

static void location(SemKey key)
{
    fprintf(stderr, "%s session=%" PRIu32 " start=%" PRIu32 " update=%" PRIu32,
            sem_boundary_name(key.boundary), key.session, key.start, key.update);
}

/* The native-length prefix delimits a link delivery, not a sample. The host
 * may batch several boundaries that the standalone sends individually. */
static int next_sample(Stream *s, Sample *sample)
{
    if (s->at == s->size) {
        uint32_t n;
        size_t got = fread(&n, 1, sizeof n, s->file);
        if (!got && feof(s->file) && !ferror(s->file)) return 0;
        if (got != sizeof n || !n || n > sizeof s->block || fread(s->block, 1, n, s->file) != n) {
            fprintf(stderr, "%s: invalid or truncated audit block\n", s->path);
            return -1;
        }
        s->at = 0;
        s->size = n;
    }
    const uint8_t *h = s->block + s->at;
    const size_t remaining = s->size - s->at;
    if (remaining < 4 * SEM_HEADER_WORDS || sem_get32(h) != SEM_MAGIC ||
        sem_get32(h + 4) >= SEM_AT_COUNT || sem_get32(h + 24) > remaining / 4 - SEM_HEADER_WORDS) {
        fprintf(stderr, "%s: invalid or truncated semantic sample at block byte %zu\n", s->path, s->at);
        return -1;
    }
    sample->key = (SemKey){sem_get32(h + 4), sem_get32(h + 8), sem_get32(h + 12), sem_get32(h + 16)};
    sample->items = sem_get32(h + 20);
    sample->at = h + 4 * SEM_HEADER_WORDS;
    s->at += 4 * (SEM_HEADER_WORDS + sem_get32(h + 24));
    sample->end = s->block + s->at;
    return 1;
}

static bool follows(SemKey prev, SemKey key)
{
    if (key.boundary == SEM_AT_SESSION_ENTER)
        return (prev.boundary == SEM_AT_COUNT || prev.boundary == SEM_AT_SESSION_EXIT) &&
               key.session == (prev.boundary == SEM_AT_COUNT ? 0 : prev.session + 1) && !key.start && !key.update;
    if (key.session != prev.session) return false;
    if (key.boundary == SEM_AT_START)
        return !key.update && ((prev.boundary == SEM_AT_SESSION_ENTER && !key.start) ||
                               (prev.boundary == SEM_AT_UPDATE && key.start == prev.start + 1));
    if (key.start != prev.start) return false;
    if (prev.boundary == SEM_AT_START) return key.boundary == SEM_AT_UPDATE && !key.update;
    return prev.boundary == SEM_AT_UPDATE && key.update == prev.update + 1;
}

static bool gameplay(SemObs obs)
{
    const SemDef *d = &SEM_REGISTRY[obs];
    switch (d->subsystem) {
    case SEM_SUB_LIFECYCLE:
        /* Race configuration, not host VBlanks or the unused boot-time roll. */
        return d->guest.owner == SEM_OWNER_RACE_SETUP && obs != SEM_RACE_SETUP_BOOT_ROLL;
    case SEM_SUB_RACE:         /* Clocks, RNG, flags, race order, lap routes and rescue. */
    case SEM_SUB_PHYSICS:      /* All ships, including contact and integrator state. */
    case SEM_SUB_AI:
    case SEM_SUB_WEAPONS:      /* Pickups, reservations, projectiles and callbacks. */
    case SEM_SUB_PROGRESSION:  /* Records, awards and unlocks. */
        return true;
    case SEM_SUB_CONTROL:
        /* Compare handlers, actions, edges and recording state, not the raw
         * device packet (also retained on unpolled pads) or vibration output. */
        return obs != SEM_RACER_UNKNOWN_20 && obs != SEM_RACER_FEEDBACK;
    case SEM_SUB_SOUND:
        /* Listener changes drive debris. SPU key status and voice allocation
         * belong to the device, not to collision feedback or the engine. */
        return d->guest.owner == SEM_OWNER_SOUND_TRACKING || obs == SEM_ENGINE_PULSE ||
               obs == SEM_ENGINE_ACTIVE || obs == SEM_ENGINE_REVERB || obs == SEM_ENGINE_REVERB_GATE;
    case SEM_SUB_ANIMATION:
        /* Compare allocation, lifecycle, motion and RNG. Free entries and
         * padding retain the previous occupant of each machine's heap. */
        return d->guest.owner == SEM_OWNER_GLOBAL || obs == SEM_SHIP_MODEL_ORIGIN ||
               obs == SEM_SHIP_MODEL_BOUNDS || obs == SEM_RACER_TRAIL_PAIR ||
               obs == SEM_RESET_A_FLAG || obs == SEM_RESET_B_FLAG || obs == SEM_RESET_C_FLAG ||
               obs == SEM_BIRD_FLAGS || obs == SEM_BIRD_POSITION || obs == SEM_BIRD_TARGET ||
               obs == SEM_BIRD_STATE_VALUE || obs == SEM_BIRD_STATE_SEED || obs == SEM_BIRD_STATE_MODE ||
               obs == SEM_DEBRIS_ACTIVE || obs == SEM_DEBRIS_LIFE || obs == SEM_DEBRIS_POSITION ||
               obs == SEM_DEBRIS_VELOCITY || obs == SEM_PARTICLE_ACTIVE || obs == SEM_PARTICLE_POSITION ||
               obs == SEM_PARTICLE_VELOCITY || obs == SEM_TRAIL_STATE || obs == SEM_TRAIL_POSITION ||
               obs == SEM_TRAIL_VELOCITY;
    case SEM_SUB_HUD:
        /* Include warning timers, blink state and energy easing. DRAWENV
         * and the display dither flag describe the raster, not the HUD. */
        return obs != SEM_HUD_SHADE && d->guest.owner != SEM_OWNER_DRAWENV_A &&
               d->guest.owner != SEM_OWNER_DRAWENV_B;
    case SEM_SUB_CAMERA:
        /* Driving camera, including its authored route-marker cache. */
        return obs == SEM_CAMERA_SECTION || obs == SEM_CAMERA_ROTATION || obs == SEM_CAMERA_LAG ||
               obs == SEM_CAMERA_POSITION || obs == SEM_CAMERA_MATRIX || obs == SEM_CAMERA_TRANSLATION ||
               obs == SEM_CAMERA_OBJECT_CACHE || obs == SEM_CAMERA_OBJECT_UNKNOWN_40 ||
               obs == SEM_RACER_CAMERA_HANDLER || obs == SEM_RACER_CAMERA_SAVED_HANDLER;
    default:
        return false;
    }
}

static unsigned control_words(SemObs obs, SemKey key, const uint8_t *values)
{
    const unsigned arity = SEM_REGISTRY[obs].arity;
    switch (obs) {
    case SEM_RACER_CONTROL_DECODED:
        /* Samples precede input. Initially flags/edges are from loading;
         * ship_control_latch carries those flags into the previous word for
         * one tick. In-place restarts already have race input history. */
        if (!key.start && !key.update) return 0;
        if (!key.start && key.update == 1) return arity - 1;
        break;
    case SEM_RACER_CONTROL_KIND:
        /* ship_control_decode_sample leaves the axes untouched for no pad
         * and digital pads. Always compare kind, including at the line. */
        if (sem_get32(values) <= 1) return 1;
        break;
    case SEM_RACER_UNKNOWN_2A:
        /* Held, previous and newly pressed buttons, not held_pad_kind (the
         * raw device seen by ship_control_hold, distinct from control.kind). */
        return arity - 1;
    default:
        break;
    }
    return arity;
}

/* Validate every item, including presentation rows. Iterating the registry
 * rejects missing, duplicated or reordered keys even in two identical files. */
static const uint8_t *take_item(Sample *s, SemObs obs, unsigned entity)
{
    const SemDef *d = &SEM_REGISTRY[obs];
    const uint8_t *item = s->at;
    const size_t left = (size_t)(s->end - item);
    if (!s->items || left < 8 || sem_get32(item) != (obs | entity << 16)) return NULL;
    const uint32_t kind = sem_get32(item + 4);
    const unsigned status = kind & 255, arity = kind >> 8;
    if (d->source[SEM_MACHINE_G].implemented) {
        if (status != SEM_OK && status != SEM_ABSENT) return NULL;
        if (status == SEM_ABSENT && d->guest.transform == SEM_XFORM_NONE &&
            (d->scope == SEM_SCOPE_GLOBAL || d->scope == SEM_SCOPE_SHIP || d->scope == SEM_SCOPE_WEAPON))
            return NULL;
    } else if (status != SEM_UNAVAILABLE) return NULL;
    if (arity != (status == SEM_OK ? d->arity : 0) || arity > (left - 8) / 4) return NULL;
    s->at += 8 + 4 * arity;
    --s->items;
    return item;
}

static bool compare(Sample *host, Sample *sim)
{
    const SemKey key = host->key;
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; ++obs) {
        const SemDef *d = &SEM_REGISTRY[obs];
        if (!(d->boundaries & SEM_AT_BIT(key.boundary))) continue;
        const bool check = gameplay(obs);
        for (unsigned e = 0; e < d->entities; ++e) {
            const uint8_t *a = take_item(host, obs, e), *b = take_item(sim, obs, e);
            if (!a || !b) {
                location(key);
                fprintf(stderr, ": %s missing or invalid %s entity %u\n", !a ? "host" : "sim", d->name, e);
                return false;
            }
            if (!check) continue;
            if (a[4] != b[4]) {
                location(key);
                fprintf(stderr, ": %s entity %u host=%s sim=%s\n", d->name, e,
                        sem_status_name(a[4]), sem_status_name(b[4]));
                return false;
            }
            if (a[4] != SEM_OK) continue;
            a += 8;
            b += 8;
            unsigned words = d->subsystem == SEM_SUB_CONTROL ? control_words(obs, key, a) : d->arity;
            if (!memcmp(a, b, words * 4)) continue;
            location(key);
            fprintf(stderr, ": %s entity %u (%s)", d->name, e, d->components);
            for (unsigned i = 0; i < words; ++i) {
                uint32_t x = sem_get32(a + 4 * i), y = sem_get32(b + 4 * i);
                if (x != y) fprintf(stderr, " [%u] host=0x%08" PRIx32 " sim=0x%08" PRIx32, i, x, y);
            }
            fputc('\n', stderr);
            return false;
        }
    }
    if (host->items || sim->items || host->at != host->end || sim->at != sim->end) {
        location(key);
        fprintf(stderr, ": invalid item count or trailing sample data\n");
        return false;
    }
    return true;
}

int main(int argc, char **argv)
{
    const bool first_session = argc == 4 && !strcmp(argv[3], "--first-session");
    if (argc != 3 && !first_session) {
        fprintf(stderr, "usage: race-state-compare HOST.bin SIM.bin [--first-session]\n");
        return 2;
    }
    static Stream host, sim;
    host.path = argv[1];
    sim.path = argv[2];
    if (!(host.file = fopen(host.path, "rb"))) { perror(host.path); return 2; }
    if (!(sim.file = fopen(sim.path, "rb"))) { perror(sim.path); return 2; }
    SemKey prev = {.boundary = SEM_AT_COUNT};
    uint64_t counts[SEM_AT_COUNT] = {0};
    for (;;) {
        Sample a, b;
        int x = next_sample(&host, &a), y = next_sample(&sim, &b);
        if (x < 0 || y < 0) return 2;
        if (!x && !y) break;
        /* A race-only simulator cannot drive the frontend. Require the
         * matched exit AND a well-formed next entry, never a prefix match. */
        if (first_session && x && !y && prev.boundary == SEM_AT_SESSION_EXIT &&
            a.key.boundary == SEM_AT_SESSION_ENTER && follows(prev, a.key)) {
            printf("Additional host session %" PRIu32 " not simulated\n", a.key.session);
            break;
        }
        if (!x || !y || a.key.boundary != b.key.boundary || a.key.session != b.key.session ||
            a.key.start != b.key.start || a.key.update != b.key.update) {
            fputs("host: ", stderr);
            if (x) location(a.key); else fputs("EOF", stderr);
            fputs(", sim: ", stderr);
            if (y) location(b.key); else fputs("EOF", stderr);
            fputc('\n', stderr);
            return 1;
        }
        if (!follows(prev, a.key)) {
            location(a.key);
            fprintf(stderr, ": invalid boundary sequence\n");
            return 2;
        }
        if (!compare(&a, &b)) return 1;
        prev = a.key;
        ++counts[prev.boundary];
    }
    /* A tape can end mid-race, without an exit boundary. */
    if (!counts[SEM_AT_UPDATE] || (prev.boundary != SEM_AT_UPDATE && prev.boundary != SEM_AT_SESSION_EXIT)) {
        fprintf(stderr, "race-state-compare: missing race updates\n");
        return 1;
    }
    printf("race state agrees: sessions=%" PRIu64 " starts=%" PRIu64 " updates=%" PRIu64 "\n",
           counts[SEM_AT_SESSION_ENTER], counts[SEM_AT_START], counts[SEM_AT_UPDATE]);
    return 0;
}
