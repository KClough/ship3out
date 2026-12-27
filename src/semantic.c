/* The semantic comparator: pairs two machines' lifecycle samples by
 * (boundary, session, start, update) and compares every registered
 * observation by name and entity under the profile's policy. Lifecycles are
 * never re-anchored: once the two sample sequences disagree on a key, the
 * remaining samples are unmatched and the run fails. */
#include "wipe/semantic.h"
#include "wipe/log.h"
#include "wipe/pal.h"
#include "wipe/spu.h"

#include <stdlib.h>
#include <string.h>

#define MISSING 0xffu   /* no item for (observation, entity) in the sample */

typedef struct {
    SemKey key;
    uint32_t items, words;
    uint32_t *item;
} Sample;

typedef struct {
    Sample *v;
    size_t head, n, cap;
} Queue;

typedef struct {
    uint8_t status[SEM_OBS_COUNT][SEM_ENTITY_MAX];
    const uint32_t *value[SEM_OBS_COUNT][SEM_ENTITY_MAX];
} Decoded;

typedef struct {
    uint64_t samples;         /* samples where it was due */
    uint64_t compared;        /* entity values present on both sides */
    uint64_t absent;          /* entity absent on both sides */
    uint64_t mismatched;      /* samples with at least one differing entity */
    uint64_t episodes;        /* runs of consecutive mismatching samples */
    uint64_t recoveries;      /* episodes that ended in agreement: still failures */
    uint64_t problem[2];      /* missing, unavailable or invalid per side */
    uint32_t entities[SEM_ENTITY_MAX / 32]; /* entities that ever differed */
    bool failing;
    bool have_first, problem_logged[2];
    SemKey first, last;
} Stats;

/* An output's tally: race frames for pictures, stereo frames for sound. */
typedef struct {
    uint64_t emitted[2];
    uint64_t compared;        /* positions both sides emitted */
    uint64_t mismatched;      /* differing positions */
    uint64_t episodes, recoveries;
    uint64_t lengths;         /* race parts in which one side emitted more */
    bool failing, have_first;
    uint32_t first_part, last_part;
    uint64_t first_at, last_at;
} OutStats;

/* Samples one side has emitted in the open race part beyond the other's. */
typedef struct {
    int16_t *pcm;
    size_t n, cap;            /* stereo frames */
} Pending;

typedef struct {
    bool open;
    uint32_t part;
    uint64_t count[2];        /* stereo frames each side emitted in the part */
    uint64_t at;              /* the part's index of the first pending frame */
    Pending side[2];
} Stream;

/* One side's SPU writes in the open race part, with their race frame. */
typedef struct {
    uint32_t frame, at;
    uint16_t reg, value;
} SpuWrite;

typedef struct {
    SpuWrite *w;
    size_t n, cap;
    uint32_t frames;          /* race frames fed */
    uint32_t rendered;        /* race frames rendered */
    size_t render_at;         /* the first write not rendered */
    uint8_t *state;           /* its canonical SPU between renders */
} SpuSide;

typedef struct {
    bool open;
    uint32_t part;
    uint8_t *base;            /* the reference's SPU state at the line */
    SpuSide side[2];
} SpuPart;

/* sound.effects beyond its OutStats. Offsets are the candidate's frame less
 * the reference's. */
typedef struct {
    uint64_t offset[3];       /* paired events one frame early, on time, one frame late */
    uint64_t moved;           /* key ons paired across different voices */
    uint64_t unpaired[2], fields, far;
    uint64_t unrendered;      /* race frames sound.effects.render could not follow */
} SpuStats;

/* User-approved first-write gate (registry 25) for the reset rings at racer
 * +0x4c/+0x50/+0x54. 80145744 builds them at session entry from FUN_8011686c,
 * which does not clear, and sets only the index and each flag. A slot's payload
 * is front-end heap residue until insertion (8014733c/8014aad4) moves the index
 * onto it and sets its flag. Each side tracks the slots it has written; until
 * then that side's payload is absent, so one side writing a slot the other has
 * not is still asymmetric presence. The index and flag stay exact throughout. */
enum { RING_SLOTS = 7, RING_RACERS = SEM_POOL_RESET_A_HEADER_COUNT, RING_PAYLOAD = 5 };
_Static_assert(SEM_POOL_RESET_A_COUNT == RING_SLOTS * RING_RACERS && SEM_POOL_RESET_B_COUNT == RING_SLOTS * RING_RACERS
               && SEM_POOL_RESET_C_COUNT == RING_SLOTS * RING_RACERS, "reset ring slots per racer");

static const struct {
    SemObs index, flag, payload[RING_PAYLOAD];
} RINGS[] = {
    { SEM_RESET_A_INDEX, SEM_RESET_A_FLAG,
      { SEM_RESET_A_DIRECTION, SEM_RESET_A_AXIS_B, SEM_RESET_A_AXIS_A, SEM_RESET_A_CENTER, SEM_RESET_A_COLOR } },
    { SEM_RESET_B_INDEX, SEM_RESET_B_FLAG,
      { SEM_RESET_B_DIRECTION, SEM_RESET_B_AXIS_B, SEM_RESET_B_AXIS_A, SEM_RESET_B_CENTER, SEM_RESET_B_COLOR } },
    { SEM_RESET_C_INDEX, SEM_RESET_C_FLAG,
      { SEM_RESET_C_DIRECTION, SEM_RESET_C_AXIS_B, SEM_RESET_C_AXIS_A, SEM_RESET_C_CENTER, SEM_RESET_C_COLOR } },
};
enum { RING_COUNT = sizeof RINGS / sizeof *RINGS };

typedef struct {
    bool have_session;
    uint32_t session;
    bool have_index[RING_COUNT][RING_RACERS];
    int32_t index[RING_COUNT][RING_RACERS];
    uint8_t written[RING_COUNT][RING_RACERS]; /* bit j: slot j inserted this session */
} RingSide;

/* User-approved residue gate (registry 26, narrowed in 35) for world.bird[].
 * ship_bird_init allocates the table once per session from FUN_8011686c,
 * which does not clear, and no constructor writes +0x03, +0x0c or
 * +0x80..0x88. shown (+0x03) is allocator residue until the session's first
 * bird update, whose proximity pass signals every bird 0 or 1; a sample
 * follows that update iff an update sample of the session preceded it (update
 * u samples before update u runs). depth_class is written only by projection
 * (+0x02 and +0x03 set). heading is written only by an enabled bird (+0x03
 * or +0x04) that steers (+0x06 0) as a group leader in mode 0 or in mode 1 or
 * 3, or drifts (+0x06 1) as a leader; a sample after an update shows the
 * flags, group and mode that update ran with. Each is absent on both sides
 * until either side shows its bird so written after that update. A bird one
 * side activates and the other does not is still compared. */
enum { BIRD_SLOTS = SEM_POOL_BIRD_COUNT };
typedef struct {
    bool have_session, seen_update;
    uint32_t session;
    bool projected[BIRD_SLOTS], headed[BIRD_SLOTS];
} BirdGate;

/* User-approved group gate (registry 28) for effect.backdrop.object[].fade.
 * Only update 8013dd80 writes it, for every object of each group whose
 * flag it sets in effect.backdrop.flags, and the quad renderer reads it only
 * for those groups. Before a group's first live update it is allocator
 * residue, so it is absent on both sides until either side's sample shows the
 * group's flag set this session. */
enum { BACKDROP_GROUPS = 4, BACKDROP_OBJECTS = SEM_POOL_BACKDROP_OBJECT_COUNT / BACKDROP_GROUPS };
typedef struct {
    bool have_session;
    uint32_t session;
    bool live[BACKDROP_GROUPS];
} BackdropGate;

/* User-approved relative comparator (registry 29) for race.poll_time and
 * race.pulse_clock. ship_controller_install zeroes the poll clock at boot and
 * front-end open, so at a start it counts menu and loading fields, and its
 * step into update 1 also spans start setup, which G runs in one host turn.
 * poll_time compares its gain over each update from update 1 on and is absent
 * before. pulse_clock compares its age, poll_time - pulse_clock, once either
 * side's stamp has moved since the start, and is absent before. The age is 0
 * on the update a stamp is taken, so the updates that ease energy compare too. */
typedef struct {
    bool have_start, fired;
    uint32_t session, start;
    bool armed[2], have_pulse[2];
    uint32_t poll[2], pulse[2];
    uint32_t derived[2][2]; /* per side: poll gain, pulse age */
} ClockGate;

/* User-approved voice-end gate (registry 31) for sound.voice[].state,
 * sound.slot[].header and sound.slot[].in_use. ship_sound_update (8012115c)
 * frees a playing voice and its slot when SpuGetKeyStatus reads the sample's
 * end. Where in the field that read lands is CPU and SPU timing (G does its
 * work in almost no time, E's SPU is frame-locked), so a sample ending near it
 * is freed one update apart. The free writes no SPU register; sound.effects
 * compares every write. At an update sample where one side has just freed
 * voice v (in use at the previous update sample, now flags 0 and unknown_0c 0)
 * and the other still has it in use with unknown_0c 0, both name the same
 * owner slot s, the other side's slot is in use without the completion
 * callback (bit 1), the freeing side's slot is clear (flags 0, unknown_00 0)
 * and unknown_04 agrees, those rows for v and s are absent in that sample
 * only. The next sample compares them exactly, so a later free still fails. */
enum { SOUND_VOICES = 24 };   /* the driver's channels and effect slots */
typedef struct {
    bool have;
    SemKey last;              /* the previous update sample */
    bool used[2][SOUND_VOICES];
} VoiceEndGate;

struct Semantic {
    SemProfile profile;
    SemMachine machine[2];
    char name[2][24];
    char *manifest;
    OutStats out[SEM_OUT_COUNT];
    Stream stream[SEM_OUT_COUNT];
    SpuPart spu;
    SpuStats spu_stats;
    Queue q[2];
    Decoded *d[2];
    RingSide rings[2];
    BirdGate birds;
    BackdropGate backdrop;
    ClockGate clocks;
    VoiceEndGate voices;
    Stats obs[SEM_OBS_COUNT];
    bool malformed[2];
    char why[2][160];
    bool diverged, finished;
    SemKey diverged_at[2];
    uint64_t unmatched[2];
    uint64_t paired[SEM_AT_COUNT];
    uint64_t menu;            /* paired samples under a race menu, not compared */
    bool menu_up, was_halted[2];
    Sample last[2];           /* dev: the last paired samples, which d[] decodes */
    bool have_last;           /* dev: */
};

Semantic *semantic_new(SemProfile profile, const SemMachine machines[2], const char *const names[2],
                       const char *manifest)
{
    Semantic *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->d[0] = malloc(sizeof *s->d[0]);
    s->d[1] = malloc(sizeof *s->d[1]);
    size_t length = strlen(manifest) + 1;
    s->manifest = malloc(length);
    if (!s->d[0] || !s->d[1] || !s->manifest) {
        semantic_free(s);
        return NULL;
    }
    memcpy(s->manifest, manifest, length);
    s->profile = profile;
    for (int i = 0; i < 2; i++) {
        s->machine[i] = machines[i];
        snprintf(s->name[i], sizeof s->name[i], "%s", names[i]);
    }
    return s;
}

static void drop(Queue *q)
{
    for (size_t i = 0; i < q->n; i++) free(q->v[(q->head + i) % q->cap].item);
    free(q->v);
}

void semantic_free(Semantic *s)
{
    if (!s) return;
    drop(&s->q[0]);
    drop(&s->q[1]);
    for (int o = 0; o < SEM_OUT_COUNT; o++)
        for (int side = 0; side < 2; side++) free(s->stream[o].side[side].pcm);
    for (int side = 0; side < 2; side++) {
        free(s->spu.side[side].w);
        free(s->spu.side[side].state);
    }
    free(s->spu.base);
    free(s->d[0]);
    free(s->d[1]);
    free(s->last[0].item); /* dev: */
    free(s->last[1].item); /* dev: */
    free(s->manifest);
    free(s);
}

static bool push(Queue *q, Sample sample)
{
    if (q->n == q->cap) {
        size_t cap = q->cap ? q->cap * 2 : 64;
        Sample *v = malloc(cap * sizeof *v);
        if (!v) return false;
        for (size_t i = 0; i < q->n; i++) v[i] = q->v[(q->head + i) % q->cap];
        free(q->v);
        q->v = v;
        q->cap = cap;
        q->head = 0;
    }
    q->v[(q->head + q->n++) % q->cap] = sample;
    return true;
}

static Sample pop(Queue *q)
{
    Sample s = q->v[q->head];
    q->head = (q->head + 1) % q->cap;
    q->n--;
    return s;
}

static void fail_stream(Semantic *s, int side, FILE *out, const char *why)
{
    if (s->malformed[side]) return;
    s->malformed[side] = true;
    snprintf(s->why[side], sizeof s->why[side], "%s", why);
    log_printf(out, LOG_DIFFERENCE, "semantic: %s's samples are malformed: %s\n", s->name[side], why);
}

static void key_text(const SemKey *k, char *out, size_t size)
{
    snprintf(out, size, "%s of session %u start %u update %u", sem_boundary_name((SemBoundary)k->boundary),
             k->session, k->start, k->update);
}

/* Validates the sample's items against the registry into `d`. */
static bool decode(const Sample *sample, Decoded *d, char *why, size_t size)
{
    memset(d->status, MISSING, sizeof d->status);
    uint32_t at = 0;
    for (uint32_t i = 0; i < sample->items; i++) {
        if (at + 2 > sample->words) {
            snprintf(why, size, "item %u runs past its sample", i);
            return false;
        }
        uint32_t id = sample->item[at], kind = sample->item[at + 1];
        uint32_t obs = id & 0xffffu, entity = id >> 16, status = kind & 0xffu, arity = kind >> 8;
        at += 2;
        if (obs >= SEM_OBS_COUNT) {
            snprintf(why, size, "unknown observation id %u", obs);
            return false;
        }
        const SemDef *def = &SEM_REGISTRY[obs];
        if (entity >= def->entities || status >= SEM_STATUS_COUNT
            || arity != (status == SEM_OK ? def->arity : 0u) || !(def->boundaries & SEM_AT_BIT(sample->key.boundary))
            || at + arity > sample->words || d->status[obs][entity] != MISSING) {
            snprintf(why, size, "%s[%u] status %u arity %u breaks its contract", def->name, entity, status, arity);
            return false;
        }
        d->status[obs][entity] = (uint8_t)status;
        d->value[obs][entity] = sample->item + at;
        at += arity;
    }
    if (at != sample->words) {
        snprintf(why, size, "%u words after the last item", sample->words - at);
        return false;
    }
    return true;
}

/* Marks the slots this sample shows written, then makes the payload of every
 * slot this side has not yet written absent. */
static void ring_gate(RingSide *r, const SemKey *key, Decoded *d)
{
    if (!r->have_session || r->session != key->session) {
        memset(r, 0, sizeof *r);
        r->have_session = true;
        r->session = key->session;
    }
    for (unsigned g = 0; g < RING_COUNT; g++) {
        for (unsigned k = 0; k < RING_RACERS; k++) {
            const uint8_t header = d->status[RINGS[g].index][k];
            if (header == SEM_OK) {
                const int32_t v = (int32_t)d->value[RINGS[g].index][k][0];
                if (r->have_index[g][k] && v != r->index[g][k] && v >= 0 && v < RING_SLOTS)
                    r->written[g][k] |= (uint8_t)(1u << v);
                r->index[g][k] = v;
                r->have_index[g][k] = true;
            } else if (header == SEM_ABSENT) {
                r->have_index[g][k] = false;
                r->written[g][k] = 0;
            }
            for (unsigned j = 0; j < RING_SLOTS; j++) {
                const unsigned e = k * RING_SLOTS + j;
                if (d->status[RINGS[g].flag][e] == SEM_OK && d->value[RINGS[g].flag][e][0])
                    r->written[g][k] |= (uint8_t)(1u << j);
                if (r->written[g][k] & 1u << j) continue;
                for (unsigned p = 0; p < RING_PAYLOAD; p++)
                    if (d->status[RINGS[g].payload[p]][e] == SEM_OK) d->status[RINGS[g].payload[p]][e] = SEM_ABSENT;
            }
        }
    }
}

static void bird_gate(BirdGate *g, const SemKey *key, Decoded *d[2])
{
    if (!g->have_session || g->session != key->session) {
        memset(g, 0, sizeof *g);
        g->have_session = true;
        g->session = key->session;
    }
    const bool updated = g->seen_update && key->boundary != SEM_AT_SESSION_ENTER;
    if (key->boundary == SEM_AT_UPDATE) g->seen_update = true;
    for (unsigned k = 0; k < BIRD_SLOTS; k++) {
        for (unsigned side = 0; updated && side < 2; side++) {
            const Decoded *x = d[side];
            if (x->status[SEM_BIRD_SHOWN][k] != SEM_OK) continue;
            const bool shown = x->value[SEM_BIRD_SHOWN][k][0] != 0;
            if (shown && x->status[SEM_BIRD_FLAGS][k] == SEM_OK && x->value[SEM_BIRD_FLAGS][k][2])
                g->projected[k] = true;
            if (x->status[SEM_BIRD_FLAGS_04][k] != SEM_OK || x->status[SEM_BIRD_GROUP][k] != SEM_OK ||
                x->status[SEM_BIRD_STATE_MODE][k] != SEM_OK)
                continue;
            const uint32_t *flags = x->value[SEM_BIRD_FLAGS_04][k];
            const bool leader = (int32_t)x->value[SEM_BIRD_GROUP][k][0] == -1;
            const uint32_t mode = x->value[SEM_BIRD_STATE_MODE][k][0];
            if ((shown || flags[0]) && (flags[2] == 0 ? mode == 1 || mode == 3 || (mode == 0 && leader)
                                                      : flags[2] == 1 && leader))
                g->headed[k] = true;
        }
        for (unsigned side = 0; side < 2; side++) {
            uint8_t *shown = &d[side]->status[SEM_BIRD_SHOWN][k];
            uint8_t *depth = &d[side]->status[SEM_BIRD_DEPTH_CLASS][k];
            uint8_t *heading = &d[side]->status[SEM_BIRD_HEADING][k];
            if (!updated && *shown == SEM_OK) *shown = SEM_ABSENT;
            if (!g->projected[k] && *depth == SEM_OK) *depth = SEM_ABSENT;
            if (!g->headed[k] && *heading == SEM_OK) *heading = SEM_ABSENT;
        }
    }
}

static void backdrop_gate(BackdropGate *g, const SemKey *key, Decoded *d[2])
{
    if (!g->have_session || g->session != key->session) {
        memset(g, 0, sizeof *g);
        g->have_session = true;
        g->session = key->session;
    }
    for (unsigned side = 0; side < 2; side++) {
        if (d[side]->status[SEM_BACKDROP_FLAGS][0] != SEM_OK) continue;
        for (unsigned group = 0; group < BACKDROP_GROUPS; group++)
            if (d[side]->value[SEM_BACKDROP_FLAGS][0][group]) g->live[group] = true;
    }
    for (unsigned k = 0; k < SEM_POOL_BACKDROP_OBJECT_COUNT; k++) {
        if (g->live[k / BACKDROP_OBJECTS]) continue;
        for (unsigned side = 0; side < 2; side++) {
            uint8_t *fade = &d[side]->status[SEM_BACKDROP_OBJECT_FADE][k];
            if (*fade == SEM_OK) *fade = SEM_ABSENT;
        }
    }
}

static void clock_gate(ClockGate *g, const SemKey *key, Decoded *d[2])
{
    enum { POLL = SEM_RACE_POLL_TIME, PULSE = SEM_RACE_PULSE_CLOCK };
    if (key->boundary == SEM_AT_SESSION_ENTER) return;
    if (key->boundary == SEM_AT_START || !g->have_start || g->session != key->session || g->start != key->start) {
        memset(g, 0, sizeof *g);
        g->have_start = true;
        g->session = key->session;
        g->start = key->start;
    }
    for (unsigned side = 0; side < 2; side++)
        if (d[side]->status[PULSE][0] == SEM_OK && g->have_pulse[side] && d[side]->value[PULSE][0][0] != g->pulse[side])
            g->fired = true;
    for (unsigned side = 0; side < 2; side++) {
        Decoded *x = d[side];
        const bool poll_ok = x->status[POLL][0] == SEM_OK;
        const uint32_t poll = poll_ok ? x->value[POLL][0][0] : 0;
        g->have_pulse[side] = x->status[PULSE][0] == SEM_OK;
        if (g->have_pulse[side]) {
            g->pulse[side] = x->value[PULSE][0][0];
            if (!g->fired) x->status[PULSE][0] = SEM_ABSENT;
            else if (!poll_ok) x->status[PULSE][0] = x->status[POLL][0];
            else {
                g->derived[side][1] = poll - g->pulse[side];
                x->value[PULSE][0] = &g->derived[side][1];
            }
        }
        if (poll_ok) {
            if (g->armed[side]) {
                g->derived[side][0] = poll - g->poll[side];
                x->value[POLL][0] = &g->derived[side][0];
            } else x->status[POLL][0] = SEM_ABSENT;
            g->poll[side] = poll;
        }
        g->armed[side] = poll_ok && key->boundary == SEM_AT_UPDATE && key->update >= 1;
    }
}

/* User-approved kind gate (registry 27): particle life (+0x30) is the sequence
 * countdown. Only sequence 80140c50/80140d28 writes it, and update/render read
 * it only for kinds 3 and 4, so on a side whose kind is anything else it is the
 * previous occupant's or allocator value, and absent. kind stays exact. */
static void particle_gate(Decoded *d)
{
    for (unsigned k = 0; k < SEM_POOL_PARTICLE_COUNT; k++) {
        if (d->status[SEM_PARTICLE_LIFE][k] != SEM_OK) continue;
        const bool sequence = d->status[SEM_PARTICLE_KIND][k] == SEM_OK && d->value[SEM_PARTICLE_KIND][k][0] - 3u < 2u;
        if (!sequence) d->status[SEM_PARTICLE_LIFE][k] = SEM_ABSENT;
    }
}

static void voice_end_gate(VoiceEndGate *g, const SemKey *key, Decoded *d[2])
{
    enum { STATE = SEM_VOICE_STATE, OWNER = SEM_VOICE_OWNER, HEADER = SEM_SLOT_HEADER, IN_USE = SEM_SLOT_IN_USE };
    if (key->boundary != SEM_AT_UPDATE) return;
    const bool follows = g->have && g->last.session == key->session && g->last.start == key->start
                         && g->last.update + 1 == key->update;
    bool used[2][SOUND_VOICES];
    for (unsigned side = 0; side < 2; side++)
        for (unsigned v = 0; v < SOUND_VOICES; v++)
            used[side][v] = d[side]->status[STATE][v] == SEM_OK && (d[side]->value[STATE][v][0] & 1u);
    for (unsigned v = 0; follows && v < SOUND_VOICES; v++) {
        if (used[0][v] == used[1][v]) continue;
        const unsigned freed = used[0][v];   /* the side whose voice is clear */
        const Decoded *x = d[!freed], *y = d[freed];
        if (!g->used[freed][v] || x->status[OWNER][v] != SEM_OK || y->status[OWNER][v] != SEM_OK) continue;
        if (y->value[STATE][v][0] || y->value[STATE][v][1] || x->value[STATE][v][1]) continue;
        const uint32_t s = x->value[OWNER][v][0];
        if (s >= SOUND_VOICES || y->value[OWNER][v][0] != s) continue;
        if (x->status[HEADER][s] != SEM_OK || y->status[HEADER][s] != SEM_OK || x->status[IN_USE][s] != SEM_OK
            || y->status[IN_USE][s] != SEM_OK)
            continue;
        const uint32_t in_use = x->value[IN_USE][s][0];
        if (!(in_use & 1u) || (in_use & 2u) || y->value[IN_USE][s][0] || y->value[HEADER][s][0]
            || x->value[HEADER][s][1] != y->value[HEADER][s][1])
            continue;
        for (unsigned side = 0; side < 2; side++) {
            d[side]->status[STATE][v] = SEM_ABSENT;
            d[side]->status[HEADER][s] = SEM_ABSENT;
            d[side]->status[IN_USE][s] = SEM_ABSENT;
        }
    }
    g->have = true;
    g->last = *key;
    memcpy(g->used, used, sizeof used);
}

/* User-approved (minimar pause menu): a race menu is a menu. While either
 * side's countdown halt byte (801d1b3e) is nonzero (pause, quit, restart,
 * replay, next race), its samples are paired but not compared. */
static bool race_menu(const Decoded *d)
{
    enum { FLAGS = SEM_RACE_COUNTDOWN_FLAGS, HALT = 2 };
    return d->status[FLAGS][0] == SEM_OK && d->value[FLAGS][0][HALT] != 0;
}

static void value_text(const SemDef *def, const Decoded *d, unsigned obs, unsigned entity, char *out,
                       size_t size)
{
    uint8_t status = d->status[obs][entity];
    if (status != SEM_OK) {
        snprintf(out, size, "%s", status == MISSING ? "missing" : sem_status_name((SemStatus)status));
        return;
    }
    size_t n = 0;
    out[0] = 0;
    for (unsigned c = 0; c < def->arity && n < size; c++) {
        int32_t v = (int32_t)d->value[obs][entity][c];
        const char *sep = c ? "," : "(";
        if (def->type == SEM_U32)
            n += (size_t)snprintf(out + n, size - n, "%s%u", sep, (unsigned)v);
        else
            n += (size_t)snprintf(out + n, size - n, "%s%d", sep, v);
    }
    if (n < size) snprintf(out + n, size - n, ")");
}

static uint32_t field_of(const Decoded *d)
{
    return d->status[SEM_LIFECYCLE_FIELD_SESSION][0] == SEM_OK ? (uint32_t)d->value[SEM_LIFECYCLE_FIELD_SESSION][0][0]
                                                               : UINT32_MAX;
}

static void compare(Semantic *s, const SemKey *key, FILE *out)
{
    const Decoded *a = s->d[0], *b = s->d[1];
    char where[96];
    key_text(key, where, sizeof where);
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
        const SemDef *def = &SEM_REGISTRY[obs];
        SemPolicy policy = def->policy[s->profile];
        if (policy == SEM_EXCLUDED || !(def->boundaries & SEM_AT_BIT(key->boundary))) continue;
        LogTone difference_tone = policy == SEM_REQUIRED ? LOG_DIFFERENCE : LOG_WARNING;
        const char *diagnostic = policy == SEM_DIAGNOSTIC ? "diagnostic " : "";
        const bool capture_only = policy == SEM_DIAGNOSTIC &&
            (!def->source[s->machine[0]].implemented || !def->source[s->machine[1]].implemented);
        Stats *st = &s->obs[obs];
        st->samples++;
        uint32_t differs[SEM_ENTITY_MAX / 32] = {0};
        bool any_difference = false;
        bool compared = false;
        for (unsigned e = 0; e < def->entities; e++) {
            uint8_t sa = a->status[obs][e], sb = b->status[obs][e];
            bool bad = false;
            for (int side = 0; side < 2; side++) {
                uint8_t status = side ? sb : sa;
                if (capture_only && !def->source[s->machine[side]].implemented) {
                    if (status == SEM_OK) {
                        char why[160];
                        snprintf(why, sizeof why, "unexpected G value for %s, entity %u at %s",
                                 def->name, e, where);
                        fail_stream(s, side, out, why);
                        return;
                    }
                    if (status == SEM_UNAVAILABLE || status == MISSING) continue;
                }
                if (status != SEM_OK && status != SEM_ABSENT) {
                    bad = true;
                    st->problem[side]++;
                    if (!st->problem_logged[side]) {
                        st->problem_logged[side] = true;
                        log_printf(out, difference_tone, "semantic: %s%s's %s[%u] is %s at %s\n", diagnostic, s->name[side], def->name, e,
                                status == MISSING ? "missing" : sem_status_name((SemStatus)status), where);
                    }
                }
            }
            if (bad || capture_only) continue;
            if (sa == SEM_ABSENT && sb == SEM_ABSENT) {
                st->absent++;
                continue;
            }
            compared = true;
            if (sa == SEM_OK && sb == SEM_OK) {
                st->compared++;
                /* STOP. Do not add, widen, or infer a comparison exception to
                 * make a mismatch pass. A relaxation is allowed only for a
                 * specific exception the user explicitly approved, naming the
                 * exact field, condition/offset, direction and scope. A
                 * plausible explanation or an existing nearby rule is not
                 * approval. If you cannot cite that approval, fix the
                 * discrepancy or leave it failing. Every exception must stay
                 * narrow, be documented in the registry with evidence, and
                 * have tests that accept the approved case while rejecting
                 * nearby wrong cases. Runtime values and raw bytes stay
                 * unchanged. */
                switch (obs) {
                case SEM_RACE_PREVIOUS_TIME:
                    if ((a->value[obs][e][0] == 0) == (b->value[obs][e][0] == 0)) continue;
                    break;
                default:
                    if (!memcmp(a->value[obs][e], b->value[obs][e], def->arity * sizeof(int32_t))) continue;
                    break;
                }
            }
            differs[e / 32] |= 1u << (e % 32);
            any_difference = true;
        }
        if (any_difference) {
            st->mismatched++;
            for (unsigned i = 0; i < SEM_ENTITY_MAX / 32; i++) st->entities[i] |= differs[i];
            st->last = *key;
            if (!st->failing) st->episodes++;
            st->failing = true;
            if (!st->have_first) {
                st->have_first = true;
                st->first = *key;
                log_printf(out, difference_tone, "semantic: %s%s differs at %s (fields %u and %u since the session)\n", diagnostic, def->name, where,
                        field_of(a), field_of(b));
                unsigned shown = 0;
                for (unsigned e = 0; e < def->entities && shown < 4; e++) {
                    if (!(differs[e / 32] & 1u << (e % 32))) continue;
                    char va[160], vb[160];
                    value_text(def, a, obs, e, va, sizeof va);
                    value_text(def, b, obs, e, vb, sizeof vb);
                    log_printf(out, difference_tone, "  entity %u (%s): %s %s, %s %s\n", e, def->components, s->name[0], va,
                            s->name[1], vb);
                    shown++;
                }
            }
        } else if (compared && st->failing) {
            st->failing = false;
            st->recoveries++;
            log_printf(out, policy == SEM_REQUIRED ? LOG_MATCH : LOG_NEUTRAL,
                    "semantic: %s%s agrees again at %s after %llu differing samples (%s)\n",
                    diagnostic, def->name, where, (unsigned long long)st->mismatched,
                    policy == SEM_REQUIRED ? "still a failure" : "diagnostic only");
        }
    }
}

static void pair(Semantic *s, FILE *out)
{
    while (!s->diverged && !s->malformed[0] && !s->malformed[1] && s->q[0].n && s->q[1].n) {
        Sample a = pop(&s->q[0]), b = pop(&s->q[1]);
        if (memcmp(&a.key, &b.key, sizeof a.key)) {
            s->diverged = true;
            s->diverged_at[0] = a.key;
            s->diverged_at[1] = b.key;
            char ka[96], kb[96];
            key_text(&a.key, ka, sizeof ka);
            key_text(&b.key, kb, sizeof kb);
            log_printf(out, LOG_DIFFERENCE, "semantic: the lifecycles part: %s is at %s, %s at %s\n", s->name[0], ka, s->name[1], kb);
            s->unmatched[0]++;
            s->unmatched[1]++;
        } else {
            char why[160];
            bool ok = true;
            s->have_last = false; /* dev: d[] is about to leave the last pair */
            if (!decode(&a, s->d[0], why, sizeof why)) {
                fail_stream(s, 0, out, why);
                ok = false;
            }
            if (!decode(&b, s->d[1], why, sizeof why)) {
                fail_stream(s, 1, out, why);
                ok = false;
            }
            if (ok) {
                ring_gate(&s->rings[0], &a.key, s->d[0]);
                ring_gate(&s->rings[1], &b.key, s->d[1]);
                bird_gate(&s->birds, &a.key, s->d);
                backdrop_gate(&s->backdrop, &a.key, s->d);
                clock_gate(&s->clocks, &a.key, s->d);
                particle_gate(s->d[0]);
                particle_gate(s->d[1]);
                voice_end_gate(&s->voices, &a.key, s->d);
                s->paired[a.key.boundary]++;
                /* The halt byte is read after the frame's menu code, so the
                 * update that closes a menu ran under it: an update sample is
                 * a menu sample while either side is halted now or was at the
                 * previous update sample. */
                bool menu = false;
                for (int side = 0; side < 2; side++) {
                    const bool halted = a.key.boundary == SEM_AT_UPDATE && race_menu(s->d[side]);
                    menu = menu || halted || (a.key.boundary == SEM_AT_UPDATE && s->was_halted[side]);
                    s->was_halted[side] = halted;
                }
                if (menu != s->menu_up) {
                    s->menu_up = menu;
                    char where[96];
                    key_text(&a.key, where, sizeof where);
                    log_printf(out, LOG_NEUTRAL, menu ? "semantic: a race menu is up at %s; samples are not compared\n"
                                                      : "semantic: the race menu closed at %s; comparing again\n", where);
                }
                if (menu) s->menu++;
                else compare(s, &a.key, out);
                /* dev: d[] keeps pointing into the last pair for `peek`. */
                free(s->last[0].item);
                free(s->last[1].item);
                s->last[0] = a;
                s->last[1] = b;
                s->have_last = true;
                continue;
            }
        }
        free(a.item);
        free(b.item);
    }
}

/* --- dev: the harness `peek` (wipe/dev.h) --------------------------------- */
unsigned semantic_peek(const Semantic *s, const char *prefix, int entity, FILE *out)
{
    if (!s->have_last) return 0;
    char where[96];
    key_text(&s->last[0].key, where, sizeof where);
    fprintf(out, "at %s\n", where);
    const size_t length = strlen(prefix);
    unsigned rows = 0;
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
        const SemDef *def = &SEM_REGISTRY[obs];
        if (strncmp(def->name, prefix, length)) continue;
        const char *index = strstr(def->name, "[]");
        for (unsigned e = 0; e < def->entities; e++) {
            if (entity >= 0 && (unsigned)entity != e && def->entities > 1) continue;
            if (s->d[0]->status[obs][e] == MISSING && s->d[1]->status[obs][e] == MISSING) continue;
            char a[160], b[160];
            value_text(def, s->d[0], obs, e, a, sizeof a);
            value_text(def, s->d[1], obs, e, b, sizeof b);
            if (index)
                fprintf(out, "%.*s[%u]%s", (int)(index - def->name), def->name, e, index + 2);
            else
                fputs(def->name, out);
            if (!strcmp(a, b)) fprintf(out, " %s\n", a);
            else fprintf(out, " %s %s, %s %s\n", s->name[0], a, s->name[1], b);
            rows++;
        }
    }
    return rows;
}
/* --- end dev ------------------------------------------------------------- */

static const char *sample_header(Sample *sample, const uint8_t *h, size_t length)
{
    if (length >= 4 && sem_get32(h) == SEM_OVERFLOW) return "a frame's samples overflowed the machine's buffer";
    if (length < SEM_HEADER_WORDS * 4 || sem_get32(h) != SEM_MAGIC) return "a sample header is cut short or lacks its magic";
    sample->key = (SemKey){ sem_get32(h + 4), sem_get32(h + 8), sem_get32(h + 12), sem_get32(h + 16) };
    sample->items = sem_get32(h + 20);
    sample->words = sem_get32(h + 24);
    if (sample->key.boundary >= SEM_AT_COUNT || sample->words > length / 4 - SEM_HEADER_WORDS)
        return "a sample's boundary or length is out of range";
    return NULL;
}

bool semantic_mirror(uint32_t matched[SEM_AT_COUNT], const uint8_t *classic, size_t classic_bytes,
                     const uint8_t *remastered, size_t remastered_bytes, char *error, size_t size)
{
    if (classic_bytes != remastered_bytes) {
        snprintf(error, size, "C vs R semantic length differs: %zu vs %zu bytes", classic_bytes, remastered_bytes);
        return false;
    }
    size_t at = 0;
    while (at < classic_bytes) {
        Sample sample;
        const char *why = sample_header(&sample, classic + at, classic_bytes - at);
        if (why || memcmp(classic + at, remastered + at, SEM_HEADER_WORDS * 4)) {
            snprintf(error, size, "C vs R semantic: %s", why ? why : "sample headers differ");
            return false;
        }
        at += SEM_HEADER_WORDS * 4;
        const size_t end = at + sample.words * 4;
        const bool same = !memcmp(classic + at, remastered + at, end - at);
        /* Both streams are from semantic_native_sample. Check one copy of
         * identical data in place, including presence and extraction errors. */
        uint32_t items = 0;
        bool physics = false;
        for (unsigned obs = 0; obs < SEM_OBS_COUNT; ++obs) {
            const SemDef *def = &SEM_REGISTRY[obs];
            if (!(def->boundaries & SEM_AT_BIT(sample.key.boundary))) continue;
            for (unsigned e = 0; e < def->entities; ++e) {
                const uint32_t kind = end - at >= 8 ? sem_get32(classic + at + 4) : SEM_INVALID;
                const unsigned status = kind & 0xffu, arity = kind >> 8;
                const size_t bytes = 8 + 4 * arity;
                const bool valid = bytes <= end - at && sem_get32(classic + at) == (obs | e << 16) &&
                    (def->source[SEM_MACHINE_G].implemented ? status == SEM_OK || status == SEM_ABSENT
                                                            : status == SEM_UNAVAILABLE) &&
                    arity == (status == SEM_OK ? def->arity : 0);
                if (!valid || (!same && memcmp(classic + at, remastered + at, bytes))) {
                    char where[96];
                    key_text(&sample.key, where, sizeof where);
                    snprintf(error, size, "C vs R semantic: %s entity %u %s at %s", def->name, e,
                             valid ? "differs" : "invalid", where);
                    return false;
                }
                physics |= status == SEM_OK && def->subsystem == SEM_SUB_PHYSICS;
                at += bytes;
                ++items;
            }
        }
        if (at != end || items != sample.items || (sample.key.boundary == SEM_AT_UPDATE && !physics)) {
            snprintf(error, size, "C vs R semantic: invalid item count or missing physics at update %u", sample.key.update);
            return false;
        }
        ++matched[sample.key.boundary];
    }
    return true;
}

void semantic_feed(Semantic *s, int side, const uint8_t *bytes, size_t length, FILE *out)
{
    size_t at = 0;
    while (!s->malformed[side] && at < length) {
        Sample sample;
        const char *why = sample_header(&sample, bytes + at, length - at);
        if (why) {
            fail_stream(s, side, out, why);
            break;
        }
        at += SEM_HEADER_WORDS * 4;
        sample.item = malloc(sample.words ? sample.words * sizeof(uint32_t) : 1);
        if (!sample.item) {
            fail_stream(s, side, out, "out of memory");
            break;
        }
        for (uint32_t i = 0; i < sample.words; i++) sample.item[i] = sem_get32(bytes + at + 4 * i);
        at += sample.words * 4;
        if (!push(&s->q[side], sample)) {
            free(sample.item);
            fail_stream(s, side, out, "out of memory");
        }
    }
    pair(s, out);
}

/* One compared position of an output. Returns whether to describe it: the
 * first position of each of the first eight differing episodes. */
static bool tally(Semantic *s, SemOutput o, bool same, uint32_t part, uint64_t at, FILE *out)
{
    OutStats *st = &s->out[o];
    st->compared++;
    if (same) {
        if (st->failing) {
            st->failing = false;
            if (++st->recoveries <= 8)
                log_printf(out, LOG_MATCH, "semantic: %s agrees again in race part %u at %llu after %llu differing (still a "
                             "failure)\n",
                        SEM_OUTPUTS[o].name, part, (unsigned long long)at, (unsigned long long)st->mismatched);
        }
        return false;
    }
    st->mismatched++;
    st->last_part = part;
    st->last_at = at;
    if (!st->have_first) {
        st->have_first = true;
        st->first_part = part;
        st->first_at = at;
    }
    if (st->failing) return false;
    st->failing = true;
    return ++st->episodes <= 8;
}

/* The open part ended on both sides: whatever one side emitted beyond the
 * other is a duration mismatch, never trimmed. */
static void settle(Semantic *s, SemOutput o, FILE *out)
{
    Stream *st = &s->stream[o];
    if (!st->open) return;
    st->open = false;
    st->side[0].n = st->side[1].n = 0;
    if (st->count[0] == st->count[1]) return;
    int longer = st->count[1] > st->count[0];
    s->out[o].lengths++;
    log_printf(out, LOG_DIFFERENCE, "semantic: %s's race part %u is longer on %s: %llu stereo frames against %llu\n",
            SEM_OUTPUTS[o].name, st->part, s->name[longer], (unsigned long long)st->count[longer],
            (unsigned long long)st->count[!longer]);
}

/* The stream of race part `part`, settling the part before it. */
static Stream *stream_for(Semantic *s, SemOutput o, uint32_t part, FILE *out)
{
    Stream *st = &s->stream[o];
    if (st->open && st->part != part) settle(s, o, out);
    if (!st->open) {
        st->open = true;
        st->part = part;
        st->at = 0;
        st->count[0] = st->count[1] = 0;
    }
    return st;
}

void semantic_picture(Semantic *s, uint32_t part, uint32_t frame, bool same, FILE *out)
{
    OutStats *st = &s->out[SEM_OUT_PICTURE];
    st->emitted[0]++;
    st->emitted[1]++;
    if (tally(s, SEM_OUT_PICTURE, same, part, frame, out))
        log_printf(out, LOG_DIFFERENCE, "semantic: %s differs in race part %u at race frame %u\n", SEM_OUTPUTS[SEM_OUT_PICTURE].name,
                part, frame);
}

void semantic_sound(Semantic *s, int side, SemOutput o, uint32_t part, const int16_t *pcm, uint32_t frames,
                    FILE *out)
{
    s->out[o].emitted[side] += frames;
    if (SEM_OUTPUTS[o].policy[s->profile] == SEM_EXCLUDED) return;
    Stream *st = stream_for(s, o, part, out);
    st->count[side] += frames;
    Pending *mine = &st->side[side], *theirs = &st->side[!side];
    /* Frames the other side already emitted pair with these first. */
    uint32_t matched = 0;
    if (theirs->n) {
        matched = frames < theirs->n ? frames : (uint32_t)theirs->n;
        const int16_t *a = side ? theirs->pcm : pcm, *b = side ? pcm : theirs->pcm;
        for (uint32_t i = 0; i < matched; i++) {
            bool same = a[2 * i] == b[2 * i] && a[2 * i + 1] == b[2 * i + 1];
            if (tally(s, o, same, part, st->at + i, out))
                log_printf(out, LOG_DIFFERENCE, "semantic: %s differs in race part %u at stereo frame %llu: %s (%d, %d), %s (%d, %d)\n",
                        SEM_OUTPUTS[o].name, part, (unsigned long long)(st->at + i), s->name[0], a[2 * i],
                        a[2 * i + 1], s->name[1], b[2 * i], b[2 * i + 1]);
        }
        theirs->n -= matched;
        memmove(theirs->pcm, theirs->pcm + 2 * matched, theirs->n * 2 * sizeof *pcm);
        st->at += matched;
    }
    frames -= matched;
    pcm += 2 * matched;
    if (!frames) return;
    if (mine->n + frames > mine->cap) {
        size_t cap = (mine->n + frames) * 2;
        int16_t *p = realloc(mine->pcm, cap * 2 * sizeof *p);
        if (!p) {
            fail_stream(s, side, out, "no memory to hold its sound");
            return;
        }
        mine->pcm = p;
        mine->cap = cap;
    }
    memcpy(mine->pcm + 2 * mine->n, pcm, (size_t)frames * 2 * sizeof *pcm);
    mine->n += frames;
}

/* ---- SPU writes: sound.effects' events and its canonical render ---------- */

enum { EV_KON, EV_KOFF, EV_VOLL, EV_VOLR, EV_PITCH, EV_GLOBAL };
#define PRE_LINE_NOTES 24u    /* notes 0..23: what each voice was playing at the line */
#define GLOBAL_NOTE UINT32_MAX
#define NO_NOTE (UINT32_MAX - 1)

typedef struct {
    uint32_t frame, seq, note;
    uint8_t kind, voice;
    uint16_t reg, value;
    uint16_t kon[7];          /* start, loop, pitch, left and right volume, ADSR */
    uint32_t place;           /* the candidate's render frame: its partner's once paired */
    bool paired;
} SpuEvent;

typedef struct {
    uint32_t note, seq, index;
    uint16_t kind, reg;
} EventKey;

/* Stereo frames in race frame k: hal.c's PAL rate, a sample every 768 ticks. */
static uint32_t render_frames(uint64_t k)
{
    const uint64_t per = 768 * PSX_FRAME_PAL_DEN;
    return (uint32_t)((k + 1) * PSX_FRAME_PAL_NUM / per - k * PSX_FRAME_PAL_NUM / per);
}

/* Renders a side's race frames up to `until` (at most those fed). */
static void spu_render(Semantic *s, int side, uint32_t until, FILE *out)
{
    SpuPart *p = &s->spu;
    SpuSide *sd = &p->side[side];
    if (until > sd->frames) until = sd->frames;
    if (!p->base || sd->rendered >= until) return;
    if (!sd->state) {
        if (!(sd->state = malloc(spu_state_size()))) {
            fail_stream(s, side, out, "no memory for its canonical render");
            return;
        }
        memcpy(sd->state, p->base, spu_state_size());
    }
    spu_state_load(sd->state);
    int16_t pcm[2 * 1024];
    for (; sd->rendered < until; sd->rendered++) {
        for (; sd->render_at < sd->n && sd->w[sd->render_at].frame == sd->rendered; sd->render_at++)
            spu_write_reg(0x1f801c00u + sd->w[sd->render_at].reg, sd->w[sd->render_at].value);
        uint32_t n = render_frames(sd->rendered);
        spu_run(n);
        semantic_sound(s, side, SEM_OUT_RENDER, p->part, pcm, (uint32_t)spu_take(pcm, n), out);
    }
    spu_state_save(sd->state);
}

static void event_text(const SpuEvent *e, char *text, size_t size)
{
    static const char *const names[] = { [EV_VOLL] = "left volume", [EV_VOLR] = "right volume", [EV_PITCH] = "pitch" };
    if (e->kind == EV_KON)
        snprintf(text, size, "key on of voice %u (start %04x, loop %04x, pitch %04x, volume %04x %04x, ADSR %04x %04x)",
                 e->voice, e->kon[0], e->kon[1], e->kon[2], e->kon[3], e->kon[4], e->kon[5], e->kon[6]);
    else if (e->kind == EV_KOFF)
        snprintf(text, size, "key off of voice %u", e->voice);
    else if (e->kind == EV_GLOBAL)
        snprintf(text, size, "register %03x = %04x", e->reg, e->value);
    else
        snprintf(text, size, "%s of voice %u = %04x", names[e->kind], e->voice, e->value);
}

/* One sound.effects failure at the reference's race frame `frame`; the
 * first eight are described. */
static void spu_fail(Semantic *s, uint32_t frame, FILE *out, const char *what, const SpuEvent *a, const SpuEvent *b)
{
    OutStats *st = &s->out[SEM_OUT_EFFECTS];
    st->mismatched++;
    if (!st->have_first) {
        st->have_first = true;
        st->first_part = s->spu.part;
        st->first_at = frame;
    }
    st->last_part = s->spu.part;
    st->last_at = frame;
    if (++st->episodes > 8) return;
    log_printf(out, LOG_DIFFERENCE, "semantic: sound.effects %s in race part %u\n", what, s->spu.part);
    const SpuEvent *e[2] = { a, b };
    for (int side = 0; side < 2; side++) {
        if (!e[side]) continue;
        char text[160];
        event_text(e[side], text, sizeof text);
        log_printf(out, LOG_NEUTRAL, "  %s race frame %u: %s\n", s->name[side], e[side]->frame, text);
    }
}

/* A side's writes as events, each owned by a note: a key on starts one;
 * pitch and volume writes belong to the note their voice keys later in the
 * same frame (or the next, see below), else to its last; a key off to the
 * note sounding when written. */
static SpuEvent *spu_events(const SpuSide *sd, const uint16_t *line_regs, size_t *count)
{
    size_t cap = sd->n * 2 + 16, n = 0;
    SpuEvent *ev = malloc(cap * sizeof *ev);
    if (!ev) return NULL;
    uint16_t reg[0xc0];
    memcpy(reg, line_regs, sizeof reg);
    uint32_t sounding[PRE_LINE_NOTES];
    for (uint32_t v = 0; v < PRE_LINE_NOTES; v++) sounding[v] = v;
    for (size_t i = 0; i < sd->n; i++) {
        const SpuWrite *w = &sd->w[i];
        SpuEvent e = { .frame = w->frame, .place = w->frame, .seq = (uint32_t)i, .reg = w->reg, .value = w->value };
        if (w->reg < 0x180) {
            static const uint8_t kinds[8] = { EV_VOLL, EV_VOLR, EV_PITCH, 0xff, 0xff, 0xff, 0xff, 0xff };
            reg[w->reg / 2] = w->value;
            e.voice = (uint8_t)(w->reg >> 4);
            e.kind = kinds[(w->reg >> 1) & 7];
            if (e.kind == 0xff) continue;
            e.note = sounding[e.voice];
            e.reg = 0;
        } else if (w->reg >= 0x188 && w->reg <= 0x18e) {
            const bool on = w->reg < 0x18c;
            const unsigned first = w->reg & 2 ? 16 : 0;
            for (unsigned b = 0; b < 16 && first + b < PRE_LINE_NOTES; b++) {
                if (!(w->value >> b & 1)) continue;
                if (n + 1 >= cap) {
                    SpuEvent *p = realloc(ev, (cap *= 2) * sizeof *ev);
                    if (!p) { free(ev); return NULL; }
                    ev = p;
                }
                const uint16_t *v = &reg[(first + b) * 8];
                SpuEvent k = { .frame = w->frame, .place = w->frame, .seq = (uint32_t)i, .voice = (uint8_t)(first + b),
                               .kind = on ? EV_KON : EV_KOFF,
                               .kon = { v[3], v[7], v[2], v[0], v[1], v[4], v[5] } };
                if (on) sounding[k.voice] = (uint32_t)n + PRE_LINE_NOTES;
                k.note = sounding[k.voice];
                ev[n++] = k;
            }
            continue;
        } else if (w->reg == 0x19c || w->reg == 0x19e) {
            continue;   /* ENDX reads back; a write changes nothing */
        } else {
            e.kind = EV_GLOBAL;
            e.note = GLOBAL_NOTE;
        }
        if (n + 1 >= cap) {
            SpuEvent *p = realloc(ev, (cap *= 2) * sizeof *ev);
            if (!p) { free(ev); return NULL; }
            ev = p;
        }
        ev[n++] = e;
    }
    /* Pitch and volume written before a key on in the same frame set it up.
     * User-approved (registry 37): so do those of the frame before, back to
     * the voice's last key on or off, when the key on's frame has none. E's
     * sound commit can straddle a blank, leaving a voice's setup in one field
     * and its key on in the next; G's commit lands whole in one field.
     * Updates are two fields apart in a race, so the frame before holds no
     * write of the previous update. */
    uint32_t kon_frame[PRE_LINE_NOTES], kon_note[PRE_LINE_NOTES];
    bool kon_setup[PRE_LINE_NOTES] = { false };
    memset(kon_frame, 0xff, sizeof kon_frame);
    for (size_t i = n; i-- > 0;) {
        SpuEvent *e = &ev[i];
        if (e->kind == EV_KON) {
            kon_frame[e->voice] = e->frame;
            kon_note[e->voice] = e->note;
            kon_setup[e->voice] = false;
        } else if (e->kind == EV_KOFF) {
            kon_frame[e->voice] = UINT32_MAX;
        } else if (e->kind >= EV_VOLL && e->kind <= EV_PITCH && kon_frame[e->voice] != UINT32_MAX) {
            if (e->frame == kon_frame[e->voice]) {
                e->note = kon_note[e->voice];
                kon_setup[e->voice] = true;
            } else if (e->frame + 1 == kon_frame[e->voice] && !kon_setup[e->voice]) {
                e->note = kon_note[e->voice];
            } else {
                kon_frame[e->voice] = UINT32_MAX;
            }
        }
    }
    *count = n;
    return ev;
}

static int key_order(const void *x, const void *y)
{
    const EventKey *a = x, *b = y;
    if (a->note != b->note) return a->note < b->note ? -1 : 1;
    if (a->kind != b->kind) return a->kind < b->kind ? -1 : 1;
    if (a->reg != b->reg) return a->reg < b->reg ? -1 : 1;
    return a->seq < b->seq ? -1 : a->seq > b->seq;
}

/* A paired event: within a frame, and the same fields. */
static void spu_pair(Semantic *s, SpuEvent *a, SpuEvent *b, bool fields_same, FILE *out)
{
    a->paired = b->paired = true;
    s->out[SEM_OUT_EFFECTS].compared++;
    int64_t offset = (int64_t)b->frame - (int64_t)a->frame;
    if (offset < -1 || offset > 1) {
        s->spu_stats.far++;
        spu_fail(s, a->frame, out, "pairs events more than a frame apart", a, b);
        return;
    }
    s->spu_stats.offset[offset + 1]++;
    b->place = a->frame;
    if (a->kind == EV_KON && a->voice != b->voice) s->spu_stats.moved++;
    if (!fields_same) {
        s->spu_stats.fields++;
        spu_fail(s, a->frame, out, "differs", a, b);
    }
}

/* The candidate's key ons in frames [lo, hi], in order. */
static void kon_span(const SpuEvent *ev, const uint32_t *kons, size_t n, uint32_t lo, uint32_t hi, size_t *from,
                     size_t *to)
{
    size_t a = 0, b = n;
    while (a < b) {
        size_t m = (a + b) / 2;
        if (ev[kons[m]].frame < lo) a = m + 1; else b = m;
    }
    *from = a;
    while (a < n && ev[kons[a]].frame <= hi) a++;
    *to = a;
}

typedef struct {
    SpuWrite w;
    size_t order;             /* its write's index before alignment */
} PlacedWrite;

static int placed_order(const void *x, const void *y)
{
    const PlacedWrite *a = x, *b = y;
    if (a->w.frame != b->w.frame) return a->w.frame < b->w.frame ? -1 : 1;
    return a->order < b->order ? -1 : a->order > b->order;
}

/* User-approved render alignment: the candidate's writes with every event
 * sound.effects paired a frame apart moved onto its partner's frame, so the
 * render checks what was written, not the field it landed in; sound.effects
 * still counts the offsets. A voice's address, ADSR and loop writes go with
 * the key on after them in their frame; a key on or off write splits by the
 * frames its voices pair to. */
static bool spu_align(SpuSide *sd, const SpuEvent *ev, size_t n)
{
    PlacedWrite *p = malloc((sd->n + n + 1) * sizeof *p);
    if (!p) return false;
    uint32_t kon_frame[PRE_LINE_NOTES], kon_place[PRE_LINE_NOTES];
    memset(kon_frame, 0xff, sizeof kon_frame);
    size_t m = 0, j = n;
    for (size_t i = sd->n; i-- > 0;) {
        const SpuWrite *w = &sd->w[i];
        const size_t hi = j;
        while (j > 0 && ev[j - 1].seq == i) j--;
        if (w->reg >= 0x188 && w->reg <= 0x18e && j < hi) {
            uint32_t frame[4];
            uint16_t mask[4], rest = w->value;
            unsigned groups = 0;
            for (size_t e = j; e <= hi; e++) {
                const bool owned = e < hi;
                if (!owned && !rest) break;
                const uint32_t place = owned ? ev[e].place : w->frame;
                const uint16_t bits = owned ? (uint16_t)(1u << (ev[e].voice & 15)) : rest;
                rest &= (uint16_t)~bits;
                unsigned g = 0;
                while (g < groups && frame[g] != place) g++;
                if (g == groups) {
                    frame[groups] = place;
                    mask[groups++] = 0;
                }
                mask[g] |= bits;
                if (owned && ev[e].kind == EV_KON) {
                    kon_frame[ev[e].voice] = w->frame;
                    kon_place[ev[e].voice] = place;
                }
            }
            for (unsigned g = 0; g < groups; g++)
                p[m++] = (PlacedWrite){ { frame[g], w->at, w->reg, mask[g] }, i };
            continue;
        }
        uint32_t frame = w->frame;
        const unsigned voice = w->reg >> 4;
        if (j < hi)
            frame = ev[j].place;
        else if (w->reg < 0x180 && voice < PRE_LINE_NOTES && kon_frame[voice] == w->frame)
            frame = kon_place[voice];
        p[m++] = (PlacedWrite){ { frame, w->at, w->reg, w->value }, i };
    }
    qsort(p, m, sizeof *p, placed_order);
    if (m > sd->cap) {
        SpuWrite *grown = realloc(sd->w, m * sizeof *grown);
        if (!grown) { free(p); return false; }
        sd->w = grown;
        sd->cap = m;
    }
    for (size_t i = 0; i < m; i++) sd->w[i] = p[i].w;
    sd->n = m;
    free(p);
    return true;
}

static void spu_compare(Semantic *s, const uint16_t *line_regs, FILE *out)
{
    size_t n[2] = { 0, 0 };
    SpuEvent *ev[2] = { NULL, NULL };
    uint32_t *kons[2] = { NULL, NULL }, *map = NULL;
    EventKey *keys[2] = { NULL, NULL };
    size_t kon_n[2] = { 0, 0 }, key_n[2] = { 0, 0 };
    for (int side = 0; side < 2; side++) {
        ev[side] = spu_events(&s->spu.side[side], line_regs, &n[side]);
        if (!ev[side]) { fail_stream(s, side, out, "no memory for its SPU events"); goto done; }
        s->out[SEM_OUT_EFFECTS].emitted[side] += n[side];
        kons[side] = malloc((n[side] + 1) * sizeof *kons[side]);
        keys[side] = malloc((n[side] + 1) * sizeof *keys[side]);
        if (!kons[side] || !keys[side]) { fail_stream(s, side, out, "no memory for its SPU events"); goto done; }
        for (size_t i = 0; i < n[side]; i++)
            if (ev[side][i].kind == EV_KON) kons[side][kon_n[side]++] = (uint32_t)i;
    }
    /* Reference notes in the candidate's numbering. */
    map = malloc((n[0] + PRE_LINE_NOTES) * sizeof *map);
    if (!map) { fail_stream(s, 0, out, "no memory for its SPU events"); goto done; }
    for (size_t i = 0; i < n[0] + PRE_LINE_NOTES; i++) map[i] = i < PRE_LINE_NOTES ? (uint32_t)i : NO_NOTE;

    /* Key ons by content: on time first, preferring the same voice; then a
     * frame either way; then, as differing fields, the same sample. */
    for (int pass = 0; pass < 3; pass++) {
        for (size_t i = 0; i < kon_n[0]; i++) {
            SpuEvent *a = &ev[0][kons[0][i]];
            if (a->paired) continue;
            size_t from, to;
            kon_span(ev[1], kons[1], kon_n[1], pass ? (a->frame ? a->frame - 1 : 0) : a->frame,
                     pass ? a->frame + 1 : a->frame, &from, &to);
            SpuEvent *best = NULL;
            for (size_t j = from; j < to; j++) {
                SpuEvent *b = &ev[1][kons[1][j]];
                if (b->paired) continue;
                if (pass < 2 ? memcmp(a->kon, b->kon, sizeof a->kon) : a->kon[0] != b->kon[0]) continue;
                if (!best || (b->voice == a->voice && best->voice != a->voice)) best = b;
            }
            if (!best) continue;
            map[a->note] = best->note;
            spu_pair(s, a, best, !memcmp(a->kon, best->kon, sizeof a->kon), out);
        }
    }
    /* Everything else in order within its note (or register), one to one. */
    for (int side = 0; side < 2; side++) {
        for (size_t i = 0; i < n[side]; i++) {
            const SpuEvent *e = &ev[side][i];
            if (e->kind == EV_KON) continue;
            uint32_t note = side || e->note == GLOBAL_NOTE ? e->note : map[e->note];
            keys[side][key_n[side]++] = (EventKey){ note, e->seq, (uint32_t)i, e->kind, e->reg };
        }
        qsort(keys[side], key_n[side], sizeof *keys[side], key_order);
    }
    for (size_t i = 0, j = 0; i < key_n[0] || j < key_n[1];) {
        int order = i == key_n[0] ? 1 : j == key_n[1] ? -1 : 0;
        if (!order) {
            EventKey a = keys[0][i], b = keys[1][j];
            a.seq = b.seq = 0;
            order = key_order(&a, &b);
        }
        if (order < 0) { i++; continue; }
        if (order > 0) { j++; continue; }
        SpuEvent *a = &ev[0][keys[0][i++].index], *b = &ev[1][keys[1][j++].index];
        spu_pair(s, a, b, a->value == b->value, out);
    }
    for (int side = 0; side < 2; side++)
        for (size_t i = 0; i < n[side]; i++) {
            if (ev[side][i].paired) continue;
            s->spu_stats.unpaired[side]++;
            spu_fail(s, ev[side][i].frame, out, side ? "has an event only the candidate made" : "misses an event",
                     side ? NULL : &ev[0][i], side ? &ev[1][i] : NULL);
        }
    if (!spu_align(&s->spu.side[1], ev[1], n[1])) fail_stream(s, 1, out, "no memory to align its SPU writes");
done:
    for (int side = 0; side < 2; side++) {
        free(ev[side]);
        free(kons[side]);
        free(keys[side]);
    }
    free(map);
}

/* The open part ended: pair its events, then render both sides. */
static void spu_settle(Semantic *s, FILE *out)
{
    SpuPart *p = &s->spu;
    if (!p->open) return;
    p->open = false;
    if (!p->base && (p->side[0].frames || p->side[1].frames)) {
        s->spu_stats.unrendered += p->side[0].frames > p->side[1].frames ? p->side[0].frames : p->side[1].frames;
        log_printf(out, LOG_DIFFERENCE, "semantic: race part %u has no SPU state from %s at the line; "
                   "sound.effects.render cannot start\n", p->part, s->name[0]);
    }
    uint16_t line_regs[0xc0] = { 0 };
    if (p->base) {
        spu_state_load(p->base);
        for (unsigned i = 0; i < 0xc0; i++) line_regs[i] = spu_read_reg(0x1f801c00u + 2 * i);
    }
    spu_compare(s, line_regs, out);
    /* In slices, so neither side's sound waits long for the other's. */
    const uint32_t frames = p->side[0].frames > p->side[1].frames ? p->side[0].frames : p->side[1].frames;
    for (uint32_t k = 0; k < frames; k += 256) {
        spu_render(s, 0, k + 256, out);
        spu_render(s, 1, k + 256, out);
    }
}

static SpuPart *spu_part(Semantic *s, uint32_t part, FILE *out)
{
    SpuPart *p = &s->spu;
    if (p->open && p->part != part) spu_settle(s, out);
    if (!p->open) {
        p->open = true;
        p->part = part;
        free(p->base);
        p->base = NULL;
        for (int side = 0; side < 2; side++) {
            SpuSide *sd = &p->side[side];
            free(sd->state);
            sd->state = NULL;
            sd->n = sd->render_at = 0;
            sd->frames = sd->rendered = 0;
        }
    }
    return p;
}

void semantic_spu(Semantic *s, int side, uint32_t part, const LinkSpuWrite *writes, uint32_t n, uint32_t uploads,
                  FILE *out)
{
    SpuSide *sd = &spu_part(s, part, out)->side[side];
    if (sd->n + n > sd->cap) {
        size_t cap = (sd->n + n) * 2;
        SpuWrite *w = realloc(sd->w, cap * sizeof *w);
        if (!w) {
            fail_stream(s, side, out, "no memory to hold its SPU writes");
            return;
        }
        sd->w = w;
        sd->cap = cap;
    }
    for (uint32_t i = 0; i < n; i++)
        sd->w[sd->n++] = (SpuWrite){ sd->frames, writes[i].at, writes[i].reg, writes[i].value };
    if (uploads && s->spu_stats.unrendered++ < 8)
        log_printf(out, LOG_DIFFERENCE, "semantic: %s uploads to sound RAM in race part %u at race frame %u; "
                   "sound.effects.render cannot follow it\n", s->name[side], part, sd->frames);
    sd->frames++;
}

void semantic_spu_state(Semantic *s, uint32_t part, const uint8_t *state, size_t bytes, FILE *out)
{
    if (bytes != spu_state_size()) {
        fail_stream(s, 0, out, "its SPU state has the wrong size");
        return;
    }
    SpuPart *p = spu_part(s, part, out);
    if (!p->base && !(p->base = malloc(bytes))) {
        fail_stream(s, 0, out, "no memory to hold its SPU state");
        return;
    }
    memcpy(p->base, state, bytes);
}

void semantic_finish(Semantic *s, FILE *out)
{
    pair(s, out);
    spu_settle(s, out);
    for (int o = 0; o < SEM_OUT_COUNT; o++) settle(s, (SemOutput)o, out);
    s->finished = true;
    for (int side = 0; side < 2; side++) {
        s->unmatched[side] += s->q[side].n;
        if (s->q[side].n && !s->diverged) {
            char k[96];
            key_text(&s->q[side].v[s->q[side].head].key, k, sizeof k);
            log_printf(out, LOG_DIFFERENCE, "semantic: %s sampled %zu more boundaries than %s, from %s\n", s->name[side], s->q[side].n,
                    s->name[!side], k);
        }
    }
}

static bool obs_failed(const Semantic *s, unsigned obs)
{
    const Stats *st = &s->obs[obs];
    return st->mismatched || st->problem[0] || st->problem[1];
}

static bool out_failed(const Semantic *s, unsigned o)
{
    const OutStats *st = &s->out[o];
    return st->mismatched || st->lengths || (o == SEM_OUT_RENDER && s->spu_stats.unrendered);
}

bool semantic_passed(const Semantic *s)
{
    if (!s->finished || s->malformed[0] || s->malformed[1] || s->diverged || s->unmatched[0] || s->unmatched[1]
        || !s->paired[SEM_AT_SESSION_ENTER])
        return false;
    bool compared = false;
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
        if (SEM_REGISTRY[obs].policy[s->profile] != SEM_REQUIRED) continue;
        if (obs_failed(s, obs)) return false;
        compared |= s->obs[obs].compared != 0;
    }
    for (unsigned o = 0; o < SEM_OUT_COUNT; o++) {
        if (SEM_OUTPUTS[o].policy[s->profile] != SEM_REQUIRED) continue;
        if (out_failed(s, o)) return false;
        compared |= s->out[o].compared != 0;
    }
    return compared;
}

void semantic_note(const Semantic *s, char *out, size_t size)
{
    unsigned differ = 0;
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++)
        if (SEM_REGISTRY[obs].policy[s->profile] == SEM_REQUIRED && s->obs[obs].mismatched) differ++;
    for (unsigned o = 0; o < SEM_OUT_COUNT; o++)
        if (SEM_OUTPUTS[o].policy[s->profile] == SEM_REQUIRED && out_failed(s, o)) differ++;
    if (s->malformed[0] || s->malformed[1] || s->diverged)
        snprintf(out, size, "SEMANTIC BROKEN");
    else if (differ)
        snprintf(out, size, "SEMANTIC: %u differ", differ);
    else
        snprintf(out, size, "semantic: %llu updates agree", (unsigned long long)s->paired[SEM_AT_UPDATE]);
}

void semantic_report(const Semantic *s, FILE *out, bool verbose)
{
    bool passed = semantic_passed(s);
    log_printf(out, passed ? LOG_MATCH : LOG_DIFFERENCE, "semantic %s (registry %d), %s vs %s: %s\n", sem_profile_name(s->profile), SEM_REGISTRY_VERSION,
            s->name[0], s->name[1],
            passed ? "passed" : "FAILED");
    fprintf(out, "  run: %s\n", s->manifest);
    fprintf(out, "  paired: %llu session entries, %llu starts, %llu updates, %llu session exits\n",
            (unsigned long long)s->paired[SEM_AT_SESSION_ENTER], (unsigned long long)s->paired[SEM_AT_START],
            (unsigned long long)s->paired[SEM_AT_UPDATE], (unsigned long long)s->paired[SEM_AT_SESSION_EXIT]);
    if (s->menu) fprintf(out, "  under a race menu, not compared: %llu samples\n", (unsigned long long)s->menu);
    for (int side = 0; side < 2; side++) {
        if (s->malformed[side]) log_printf(out, LOG_DIFFERENCE, "  %s's stream is malformed: %s\n", s->name[side], s->why[side]);
        if (s->unmatched[side]) log_printf(out, LOG_DIFFERENCE, "  %s: %llu unmatched samples\n", s->name[side],
                                        (unsigned long long)s->unmatched[side]);
    }
    if (!s->finished) log_printf(out, LOG_DIFFERENCE, "  the run did not finish\n");
    unsigned required = 0, failed = 0, unexercised = 0;
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
        const SemDef *def = &SEM_REGISTRY[obs];
        const Stats *st = &s->obs[obs];
        SemPolicy policy = def->policy[s->profile];
        if (policy == SEM_EXCLUDED) {
            /* Approved exclusions are settled; --verbose lists them. */
            if (verbose || strncmp(def->policy_reason, "user-approved exclusion:", 24))
                fprintf(out, "  %-34s excluded: %s\n", def->name, def->policy_reason);
            continue;
        }
        bool bad = obs_failed(s, obs);
        if (policy == SEM_DIAGNOSTIC && !bad &&
            (!def->source[s->machine[0]].implemented || !def->source[s->machine[1]].implemented)) {
            if (verbose) fprintf(out, "  %-34s %s\n", def->name, def->policy_reason);
            continue;
        }
        bool unused = !bad && !st->compared;
        if (policy == SEM_REQUIRED && !unused) required++;
        if (policy == SEM_REQUIRED && bad) failed++;
        if (unused) unexercised++;
        if (!bad && !verbose) continue;
        log_tone(out, bad ? (policy == SEM_REQUIRED ? LOG_DIFFERENCE : LOG_WARNING)
                          : unused ? LOG_WARNING : policy == SEM_DIAGNOSTIC ? LOG_NEUTRAL : LOG_MATCH);
        fprintf(out, "  %-34s %-10s %s: %llu samples, %llu values compared", def->name,
                unused ? "coverage" : sem_policy_name(policy),
                bad ? (st->mismatched ? "DIFFERS" : "INCOMPLETE") : unused ? "NOT EXERCISED" : "agrees",
                (unsigned long long)st->samples, (unsigned long long)st->compared);
        if (st->absent) fprintf(out, ", %llu absent on both", (unsigned long long)st->absent);
        if (st->mismatched) {
            char first[96], last[96];
            key_text(&st->first, first, sizeof first);
            key_text(&st->last, last, sizeof last);
            fprintf(out, "; %llu samples differ in %llu episodes (%llu recovered), entities",
                    (unsigned long long)st->mismatched, (unsigned long long)st->episodes,
                    (unsigned long long)st->recoveries);
            for (unsigned e = 0; e < def->entities; e++)
                if (st->entities[e / 32] & 1u << (e % 32)) fprintf(out, " %u", e);
            fprintf(out, ", first at %s, last at %s", first, last);
        }
        for (int side = 0; side < 2; side++)
            if (st->problem[side])
                fprintf(out, "; %s missing/unavailable/invalid %llu times", s->name[side],
                        (unsigned long long)st->problem[side]);
        fputc('\n', out);
        log_tone(out, LOG_NEUTRAL);
    }
    for (unsigned o = 0; o < SEM_OUT_COUNT; o++) {
        const SemOutputDef *def = &SEM_OUTPUTS[o];
        const OutStats *st = &s->out[o];
        SemPolicy policy = def->policy[s->profile];
        const char *unit = o == SEM_OUT_PICTURE ? "race frames" : o == SEM_OUT_EFFECTS ? "events" : "stereo frames";
        if (policy == SEM_EXCLUDED) {
            fprintf(out, "  %-34s excluded: %s; emitted %llu and %llu %s\n", def->name, def->policy_reason,
                    (unsigned long long)st->emitted[0], (unsigned long long)st->emitted[1], unit);
            continue;
        }
        bool bad = out_failed(s, o);
        bool unused = !bad && !st->compared;
        if (policy == SEM_REQUIRED && !unused) required++;
        if (policy == SEM_REQUIRED && bad) failed++;
        if (unused) unexercised++;
        if (!bad && !verbose && o != SEM_OUT_EFFECTS) continue;
        log_tone(out, bad ? (policy == SEM_REQUIRED ? LOG_DIFFERENCE : LOG_WARNING)
                          : unused ? LOG_WARNING : policy == SEM_DIAGNOSTIC ? LOG_NEUTRAL : LOG_MATCH);
        fprintf(out, "  %-34s %-10s %s: %llu %s compared, emitted %llu and %llu", def->name,
                unused ? "coverage" : sem_policy_name(policy),
                st->mismatched ? "DIFFERS" : st->lengths ? "DURATION DIFFERS" : bad ? "NOT RENDERED"
                : unused ? "NOT EXERCISED" : "agrees",
                (unsigned long long)st->compared, unit, (unsigned long long)st->emitted[0],
                (unsigned long long)st->emitted[1]);
        if (st->mismatched)
            fprintf(out, "; %llu differ in %llu episodes (%llu recovered), first in race part %u at %llu, last in "
                         "race part %u at %llu",
                    (unsigned long long)st->mismatched, (unsigned long long)st->episodes,
                    (unsigned long long)st->recoveries, st->first_part, (unsigned long long)st->first_at,
                    st->last_part, (unsigned long long)st->last_at);
        if (st->lengths) fprintf(out, "; %llu race parts differ in length", (unsigned long long)st->lengths);
        if (o == SEM_OUT_RENDER && s->spu_stats.unrendered)
            fprintf(out, "; %llu race frames not rendered", (unsigned long long)s->spu_stats.unrendered);
        fputc('\n', out);
        if (o == SEM_OUT_EFFECTS) {
            const SpuStats *e = &s->spu_stats;
            fprintf(out, "    %s's frame less %s's: -1 %llu, 0 %llu, +1 %llu; key ons on another voice %llu; "
                         "unpaired %llu and %llu, fields differ %llu, over a frame apart %llu\n",
                    s->name[1], s->name[0], (unsigned long long)e->offset[0], (unsigned long long)e->offset[1],
                    (unsigned long long)e->offset[2], (unsigned long long)e->moved,
                    (unsigned long long)e->unpaired[0], (unsigned long long)e->unpaired[1],
                    (unsigned long long)e->fields, (unsigned long long)e->far);
        }
        log_tone(out, LOG_NEUTRAL);
    }
    size_t unresolved = 0;
    for (size_t i = 0; i < SEM_AUDIT_COUNT; i++) unresolved += SEM_AUDIT[i].disposition == SEM_AUDIT_UNRESOLVED;
    if (!required) log_printf(out, LOG_DIFFERENCE, "  no required values or outputs were compared\n");
    log_printf(out, !passed ? LOG_DIFFERENCE : unexercised || unresolved ? LOG_WARNING : LOG_MATCH,
               "  %u required, %u failed, %u not exercised (coverage only); "
               "audit inventory: %zu of %zu entries unresolved\n",
               required, failed, unexercised, unresolved, SEM_AUDIT_COUNT);
}
