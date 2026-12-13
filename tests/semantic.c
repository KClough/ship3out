/* The semantic registry and comparator: registry integrity, the guest
 * layout of the guest extraction, and the comparator's strictness over
 * encoded sample streams. `--catalogue` prints the generated catalogue. */
#include "wipe/semantic.h"
#include "wipe/semantic_guest.h"

#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static unsigned type_bytes(SemType t)
{
    return t == SEM_S32 || t == SEM_U32 ? 4 : t == SEM_S16 || t == SEM_U16 ? 2 : 1;
}

/* Every byte of the owner's record is in exactly one registered field, but
 * the `skip` spans: the identity, pointers whose targets have no canonical
 * identity yet and so are listed in the audit instead, and retired bytes. */
typedef struct { uint32_t offset, length; } Span;
static void tiled(SemOwner o, unsigned bytes, const Span *skip, unsigned skips)
{
    static unsigned owner[SEM_GUEST_RACER_BYTES];
    assert(bytes <= SEM_GUEST_RACER_BYTES);
    memset(owner, 0, sizeof owner);
    for (unsigned i = 0; i < skips; i++)
        for (unsigned b = 0; b < skip[i].length; b++) assert(!owner[skip[i].offset + b]++);
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
        const SemDef *d = &SEM_REGISTRY[obs];
        if (d->guest.owner != o) continue;
        for (unsigned b = 0; b < d->arity * type_bytes(d->type); b++) {
            assert(d->guest.offset + b < bytes);
            assert(!owner[d->guest.offset + b]++);
        }
    }
    for (unsigned b = 0; b < bytes; b++) assert(owner[b] == 1);
}

#define SPANS(s) s, sizeof s / sizeof *s
static void layouts_tiled(void)
{
    static const Span ship[] = {{SEM_GUEST_SHIP_INDEX, 1}};
    tiled(SEM_OWNER_SHIP, SEM_GUEST_SHIP_BYTES, SPANS(ship));
    /* Retired bytes G does not store; ag3-oracle's retired-span table traps
     * any retail access to them. */
    static const Span racer[] = {
        {0x200, 4}, {0x2ec, 4}, {0x338, 4}, {0x340, 4},
        {0x05, 3}, {0x5a, 0x8a}, {0xf4, 4}, {0x104, 4}, {0x2f4, 4}, {0x330, 4}, {0x336, 2}, {0x33d, 1},
        {0x366, 2}, {0x374, 0xc}, {0x382, 2},
    };
    tiled(SEM_OWNER_RACER, SEM_GUEST_RACER_BYTES, SPANS(racer));
    static const Span camera[] = {{0x0e, 6}, {0x1a, 2}, {0x1d, 3}};
    tiled(SEM_OWNER_CAMERA, SEM_GUEST_CAMERA_BYTES, SPANS(camera));
    tiled(SEM_OWNER_CAMERA_OBJECT, SEM_GUEST_OBJECT_BYTES, NULL, 0);
    tiled(SEM_OWNER_CAMERA_MATRIX, SEM_GUEST_OBJECT_BYTES, NULL, 0);
    tiled(SEM_OWNER_WEAPON, SEM_GUEST_WEAPON_BYTES, NULL, 0);
    static const Span voice[] = {{0x20, 4}}, slot[] = {{0x1d, 3}};
    tiled(SEM_OWNER_SOUND_VOICE, SEM_GUEST_VOICE_BYTES, SPANS(voice));
    tiled(SEM_OWNER_SOUND_SLOT, SEM_GUEST_SLOT_BYTES, SPANS(slot));
    static const Span scene_pointer[] = {{0, 4}};
    static const Span roster[] = {
        {0x04, 1}, {0x07, 1}, {0x09, 3}, {0x0d, 3}, {0x13, 1}, {0x1c, 2},
        {0x26, 1}, {0x2b, 1}, {0x54, 0x2b},
    };
#define POOL_TILED(id, access, root, offset, stride, count, ...) \
    if (SEM_OWNER_##id == SEM_OWNER_RACE_SETUP) tiled(SEM_OWNER_##id, stride, SPANS(roster)); \
    else if (SEM_OWNER_##id == SEM_OWNER_SCENE_SLOT) tiled(SEM_OWNER_##id, stride, SPANS(scene_pointer)); \
    else tiled(SEM_OWNER_##id, stride, NULL, 0);
    SEM_POOL_OWNERS(POOL_TILED)
#undef POOL_TILED
}
#undef SPANS

typedef struct {
    uint8_t bytes[16 * SEM_FRAME_BYTES_MAX];
    size_t n, sample_at;
    uint32_t items;
} Stream;

static void w(Stream *s, uint32_t v)
{
    assert(s->n + 4 <= sizeof s->bytes);
    sem_put32(s->bytes + s->n, v);
    s->n += 4;
}

static void begin(Stream *s, SemBoundary b, uint32_t session, uint32_t start, uint32_t update)
{
    s->sample_at = s->n;
    s->items = 0;
    w(s, SEM_MAGIC);
    w(s, b);
    w(s, session);
    w(s, start);
    w(s, update);
    w(s, 0);
    w(s, 0);
}

static void put(Stream *s, SemObs obs, unsigned entity, SemStatus status, const int32_t *v)
{
    unsigned arity = status == SEM_OK ? SEM_REGISTRY[obs].arity : 0;
    w(s, (uint32_t)obs | (uint32_t)entity << 16);
    w(s, (uint32_t)status | arity << 8);
    for (unsigned i = 0; i < arity; i++) w(s, (uint32_t)v[i]);
    s->items++;
}

static void end(Stream *s)
{
    sem_put32(s->bytes + s->sample_at + 20, s->items);
    sem_put32(s->bytes + s->sample_at + 24, (uint32_t)((s->n - s->sample_at) / 4 - SEM_HEADER_WORDS));
}

/* What a variation does to one machine's stream. */
typedef struct {
    int perturb_update;   /* add 1 to ship 2's position.z at this update */
    int perturb_until;    /* ... and every update up to this one */
    int drop_ship;        /* omit this ship's orientation item at update 1 */
    SemStatus ship_status; /* status for ship 5's velocity at update 2 */
    unsigned updates;     /* update samples */
    uint32_t start_field; /* fields from session entry to the start */
    uint32_t update_fields; /* fields per update after the start */
    SemObs clock_field;   /* replace this clock; SEM_OBS_COUNT: none */
    SemBoundary clock_boundary; /* update 1, or the selected start/exit boundary */
    int32_t clock_value;
    SemStatus clock_status;
    bool drop_clock;
    bool all_absent;      /* every ship absent: ship coverage not exercised */
    bool no_values;       /* no observation has a value on either side */
    int lap_entity;       /* corrupt this lap slot at update 1, -1: none */
    SemObs weapon_change; /* change one weapon byte/field at update 1 */
    bool unexpected_weapon_bytes;
    bool ring;            /* model racer 0's reset ring A: one insertion into slot 6 */
    int ring_insert;      /* ... at this update, -1: never */
    int32_t ring_residue; /* payload of the slots not yet written */
    int ring_bump;        /* change the written slot's direction from this update, -1: never */
    bool bird;           /* model bird 0: residue until proximity activates it */
    int bird_activate;   /* ... shown becomes 1 at this update (>= 1), -1: never */
    int32_t bird_residue; /* shown before the first update; depth_class/heading before activation */
    int bird_bump;       /* change the activated bird's depth_class from this update, -1: never */
    bool bird_follower;  /* bird 0 follows group 0 in mode 0 and never writes its heading */
    int32_t particle_kind; /* nonzero: every particle's kind */
    bool backdrop;        /* model backdrop group 1: residue fade until its flag rises */
    int backdrop_live;    /* ... at this update, -1: never; other groups stay down */
    int32_t backdrop_residue; /* group 1's fade before it goes live */
    int backdrop_bump;    /* change group 1's fade from this update, -1: never */
    int backdrop_down;    /* group 1's flag falls again at this update, -1: never */
    bool clocks;          /* model poll/pulse: poll gains 4 an update after update 0 */
    int32_t clock_base;   /* poll at the start and update 0: pre-race history */
    int32_t clock_gap;    /* poll's gain over update 0, which spans start setup */
    int clock_skip;       /* poll gains one more over this update (>= 1), -1: never */
    int32_t pulse_base;   /* pulse stamp inherited at the start */
    int pulse_first;      /* the stamp first moves at this update's sample (>= 1), then every third; -1: never */
    int halt_from;        /* countdown halt (pause menu) set from this update, -1: never */
    int halt_until;       /* ... through this update */
    bool voice;           /* model voice 3 playing on slot 5 until it ends */
    int voice_end;        /* ... freed with its slot at this update, -1: never */
    int32_t slot_flags;   /* slot 5's flags while it plays */
} Variation;

static bool reset_a_payload(unsigned obs)
{
    return obs == SEM_RESET_A_DIRECTION || obs == SEM_RESET_A_AXIS_B || obs == SEM_RESET_A_AXIS_A ||
           obs == SEM_RESET_A_CENTER || obs == SEM_RESET_A_COLOR;
}

/* The modelled poll clock at the sample before update n. */
static int32_t clock_poll(const Variation *v, int n)
{
    uint32_t poll = (uint32_t)v->clock_base;
    if (n > 0) poll += (uint32_t)v->clock_gap + 4u * (uint32_t)(n - 1);
    if (v->clock_skip >= 1 && n > v->clock_skip) poll++;
    return (int32_t)poll;
}

/* One sample with every observation due at `b`; `u` counts the samples
 * since the start (0 at the start, update n at n + 1). */
static void sample(Stream *s, const Variation *v, SemBoundary b, unsigned u, SemMachine machine)
{
    begin(s, b, 0, 0, b == SEM_AT_START ? 0 : b == SEM_AT_UPDATE ? u - 1 : u);
    int at = b == SEM_AT_UPDATE ? (int)u - 1 : -1;
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
        const SemDef *d = &SEM_REGISTRY[obs];
        if (!(d->boundaries & SEM_AT_BIT(b))) continue;
        for (unsigned k = 0; k < d->entities; k++) {
            int32_t value[SEM_ARITY_MAX];
            for (unsigned i = 0; i < d->arity; i++) value[i] = (int32_t)(obs * 7919 + k * 1000 + u * 3 + i);
            if (obs == SEM_LIFECYCLE_FIELD_SESSION)
                value[0] = b == SEM_AT_SESSION_ENTER ? 0 : (int32_t)(v->start_field + v->update_fields * u);
            if (obs == SEM_LIFECYCLE_FIELD_START) value[0] = (int32_t)(v->update_fields * u);
            if (obs == v->clock_field && b == v->clock_boundary && (b != SEM_AT_UPDATE || at == 1)) value[0] = v->clock_value;
            if (obs == SEM_SHIP_PHYSICS_POSITION && k == 2 && v->perturb_update >= 0 && at >= v->perturb_update
                && at <= v->perturb_until)
                value[2]++;
            if (obs == SEM_RACE_COUNTDOWN_FLAGS)
                value[2] = v->halt_from >= 0 && at >= v->halt_from && at <= v->halt_until;
            if (obs == SEM_LAP_SLOT_POINT && (int)k == v->lap_entity && at == 1) value[2]++;
            if (obs == v->weapon_change && k == 29 && at == 1) value[0]++;
            if (v->ring && (obs == SEM_RESET_A_INDEX ? k == 0 : obs == SEM_RESET_A_FLAG || reset_a_payload(obs)) && k < 7) {
                const bool written = v->ring_insert >= 0 && at >= v->ring_insert && k == 6;
                if (obs == SEM_RESET_A_INDEX) value[0] = v->ring_insert >= 0 && at >= v->ring_insert ? 6 : 0;
                else if (obs == SEM_RESET_A_FLAG) value[0] = written;
                else if (!written) for (unsigned i = 0; i < d->arity; i++) value[i] = v->ring_residue + (int32_t)i;
                else if (v->ring_bump >= 0 && at >= v->ring_bump) value[0]++;
            }
            if (v->bird && k == 0 && (obs == SEM_BIRD_SHOWN || obs == SEM_BIRD_DEPTH_CLASS ||
                                       obs == SEM_BIRD_HEADING || obs == SEM_BIRD_FLAGS || obs == SEM_BIRD_FLAGS_04 ||
                                       obs == SEM_BIRD_GROUP || obs == SEM_BIRD_STATE_MODE)) {
                /* A leader (group -1) that steers in mode 0 (+0x06 0) writes its heading. */
                const bool active = v->bird_activate >= 0 && at >= v->bird_activate;
                if (obs == SEM_BIRD_FLAGS) value[2] = 1;
                else if (obs == SEM_BIRD_FLAGS_04) value[0] = value[2] = 0;
                else if (obs == SEM_BIRD_GROUP) value[0] = v->bird_follower ? 0 : -1;
                else if (obs == SEM_BIRD_STATE_MODE) value[0] = 0;
                else if (obs == SEM_BIRD_SHOWN) value[0] = at >= 1 ? active : v->bird_residue;
                else if (!active || (obs == SEM_BIRD_HEADING && v->bird_follower))
                    for (unsigned i = 0; i < d->arity; i++) value[i] = v->bird_residue + (int32_t)i;
                else if (obs == SEM_BIRD_DEPTH_CLASS && v->bird_bump >= 0 && at >= v->bird_bump) value[0]++;
            }
            if (v->particle_kind && obs == SEM_PARTICLE_KIND) value[0] = v->particle_kind;
            if (v->backdrop && (obs == SEM_BACKDROP_FLAGS || (obs == SEM_BACKDROP_OBJECT_FADE && k / 9 == 1))) {
                const bool live = v->backdrop_live >= 0 && at >= v->backdrop_live;
                const bool up = live && (v->backdrop_down < 0 || at < v->backdrop_down);
                if (obs == SEM_BACKDROP_FLAGS) for (unsigned i = 0; i < d->arity; i++) value[i] = i == 1 && up;
                else if (!live) value[0] = v->backdrop_residue;
                else if (v->backdrop_bump >= 0 && at >= v->backdrop_bump) value[0]++;
            }
            if (v->clocks && (obs == SEM_RACE_POLL_TIME || obs == SEM_RACE_PULSE_CLOCK)) {
                const int n = b == SEM_AT_UPDATE ? at : b == SEM_AT_SESSION_EXIT ? (int)v->updates : 0;
                if (obs == SEM_RACE_POLL_TIME) value[0] = clock_poll(v, n);
                else if (v->pulse_first < 0 || n < v->pulse_first) value[0] = v->pulse_base;
                else value[0] = clock_poll(v, v->pulse_first + (n - v->pulse_first) / 3 * 3);
            }
            if (v->voice && b != SEM_AT_SESSION_ENTER && b != SEM_AT_SESSION_EXIT &&
                ((k == 3 && (obs == SEM_VOICE_STATE || obs == SEM_VOICE_OWNER)) ||
                 (k == 5 && (obs == SEM_SLOT_HEADER || obs == SEM_SLOT_IN_USE)))) {
                const bool playing = v->voice_end < 0 || at < v->voice_end;
                if (obs == SEM_VOICE_STATE) value[0] = playing, value[1] = 0;
                else if (obs == SEM_VOICE_OWNER) value[0] = 5;
                else if (obs == SEM_SLOT_IN_USE) value[0] = playing ? v->slot_flags : 0;
                else value[0] = playing ? 900 - (int32_t)u : 0, value[1] = 1024;
            }
            SemStatus st = v->no_values || (v->all_absent && d->scope == SEM_SCOPE_SHIP) ? SEM_ABSENT : SEM_OK;
            if ((obs == SEM_WEAPON_UNKNOWN_48 || obs == SEM_WEAPON_UNKNOWN_55) && machine == SEM_MACHINE_G &&
                !(v->unexpected_weapon_bytes && obs == v->weapon_change && at == 1 && k == 29))
                st = SEM_UNAVAILABLE;
            if (obs == v->clock_field && b == v->clock_boundary && (b != SEM_AT_UPDATE || at == 1)) {
                if (v->drop_clock) continue;
                st = v->clock_status;
            }
            if (obs == SEM_SHIP_PHYSICS_VELOCITY && at == 2 && k == 5 && v->ship_status != SEM_OK)
                st = v->ship_status;
            if (obs == SEM_SHIP_PHYSICS_ORIENTATION && at == 1 && (int)k == v->drop_ship) continue;
            put(s, obs, k, st, value);
        }
    }
    end(s);
}

static void scenario(Stream *s, const Variation *v, SemMachine machine)
{
    s->n = 0;
    sample(s, v, SEM_AT_SESSION_ENTER, 0, machine);
    for (unsigned u = 0; u <= v->updates; u++) sample(s, v, u ? SEM_AT_UPDATE : SEM_AT_START, u, machine);
    sample(s, v, SEM_AT_SESSION_EXIT, v->updates, machine);
}

static const Variation SAME = { .perturb_update = -1, .drop_ship = -1, .ship_status = SEM_OK, .updates = 8,
                                .start_field = 40, .update_fields = 2, .clock_field = SEM_OBS_COUNT,
                                .clock_boundary = SEM_AT_UPDATE, .lap_entity = -1, .weapon_change = SEM_OBS_COUNT,
                                .halt_from = -1 };

/* Two race parts of pictures and sound; the candidate's departures. */
enum { PARTS = 2, PART_FRAMES = 6, PER_FRAME = 882 };

typedef struct {
    bool none;          /* no race part reaches the outputs */
    int picture_frame;  /* a frame whose pictures differ, -1: none */
    long sample_at;     /* a different sample, -1: none */
    long drop_at;       /* a missing sample, -1: none */
    long dup_at;        /* a duplicated sample, -1: none */
    int extra_frames;   /* sound frames after the reference's part ends */
    unsigned chunk;     /* the candidate's sound in calls of this many frames */
} Outputs;

static const Outputs PLAIN = { .picture_frame = -1, .sample_at = -1, .drop_at = -1, .dup_at = -1,
                               .chunk = PER_FRAME };

static int16_t tone(uint32_t part, long i, int ch)
{
    return (int16_t)(i * 37 + part * 1000 + ch * 5);
}

static void outputs(Semantic *s, const Outputs *o, FILE *out)
{
    if (o->none) return;
    static int16_t pcm[(PART_FRAMES + 4) * PER_FRAME * 2 + 4];
    for (uint32_t part = 1; part <= 2 * PARTS; part += 2) {   /* race seams: menus between */
        for (int f = 0; f < PART_FRAMES; f++) {
            semantic_picture(s, part, (uint32_t)f, f != o->picture_frame, out);
            for (int i = 0; i < PER_FRAME; i++)
                for (int ch = 0; ch < 2; ch++) pcm[2 * i + ch] = tone(part, (long)f * PER_FRAME + i, ch);
            semantic_sound(s, 0, SEM_OUT_RENDER, part, pcm, PER_FRAME, out);
            semantic_sound(s, 0, SEM_OUT_MUSIC, part, pcm, PER_FRAME, out);
        }
        size_t n = 0;
        for (long i = 0; i < (long)(PART_FRAMES + o->extra_frames) * PER_FRAME; i++) {
            if (i == o->drop_at) continue;
            for (int ch = 0; ch < 2; ch++) pcm[2 * n + ch] = tone(part, i, ch);
            if (i == o->sample_at) pcm[2 * n] ^= 1;
            n++;
            if (i == o->dup_at) {
                memcpy(pcm + 2 * n, pcm + 2 * (n - 1), 2 * sizeof *pcm);
                n++;
            }
        }
        for (size_t at = 0; at < n; at += o->chunk) {
            uint32_t k = (uint32_t)(n - at < o->chunk ? n - at : o->chunk);
            semantic_sound(s, 1, SEM_OUT_RENDER, part, pcm + 2 * at, k, out);
        }
        /* Music differs freely: it is excluded, only counted. */
        semantic_sound(s, 1, SEM_OUT_MUSIC, part, pcm, 1, out);
    }
}

/* Feeds both streams, the candidate rechunked at `chunk` samples' worth of
 * bytes (0: one frame), then both sides' outputs, and returns whether the
 * profile passed. */
static bool run_outputs(SemProfile profile, const Variation *ref, const Variation *cand, size_t chunk, const Outputs *o)
{
    static Stream a, b;
    scenario(&a, ref, SEM_MACHINE_E);
    scenario(&b, cand, SEM_MACHINE_G);
    const SemMachine machines[2] = { SEM_MACHINE_E, SEM_MACHINE_G };
    const char *const names[2] = { "E", "G" };
    FILE *out = fopen("/dev/null", "w");
    assert(out);
    Semantic *s = semantic_new(profile, machines, names, "test");
    assert(s);
    outputs(s, o, out);
    semantic_feed(s, 0, a.bytes, a.n, out);
    if (!chunk) {
        semantic_feed(s, 1, b.bytes, b.n, out);
    } else {
        /* Split only between samples: a frame carries whole samples. */
        size_t at = 0;
        while (at < b.n) {
            size_t end = at;
            for (size_t i = 0; i < chunk && end < b.n; i++) end += SEM_HEADER_WORDS * 4 + 4 * sem_get32(b.bytes + end + 24);
            semantic_feed(s, 1, b.bytes + at, end - at, out);
            at = end;
        }
    }
    semantic_finish(s, out);
    bool passed = semantic_passed(s);
    semantic_free(s);
    fclose(out);
    return passed;
}

static bool run(SemProfile profile, const Variation *ref, const Variation *cand, size_t chunk)
{
    return run_outputs(profile, ref, cand, chunk, &PLAIN);
}

static bool run_out(const Outputs *o)
{
    return run_outputs(SEM_PROFILE_E_G, &SAME, &SAME, 0, o);
}

static void registry(void)
{
    for (unsigned i = 0; i < SEM_OBS_COUNT; i++) {
        const SemDef *d = &SEM_REGISTRY[i];
        assert(d->name && d->description && d->entity_identity && d->components && d->units);
        assert(d->evidence && d->validity && d->comparator && d->policy_reason && d->scenarios);
        assert(d->layout_sharing);
        assert(d->entities >= 1 && d->entities <= SEM_ENTITY_MAX);
        assert(d->arity >= 1 && d->arity <= SEM_ARITY_MAX && d->boundaries);
        for (unsigned m = 0; m < SEM_MACHINE_COUNT; m++) assert(d->source[m].source);
        /* Field-backed rows match their owner's entities. */
        static const struct { SemScope scope; unsigned entities; } owned[] = {
            [SEM_OWNER_NONE] = { SEM_SCOPE_GLOBAL, 1 },
            [SEM_OWNER_SHIP] = { SEM_SCOPE_SHIP, SEM_GUEST_SHIP_COUNT },
            [SEM_OWNER_RACER] = { SEM_SCOPE_RACER, SEM_GUEST_RACER_MAX },
            [SEM_OWNER_CAMERA] = { SEM_SCOPE_CAMERA, SEM_GUEST_RACER_MAX },
            [SEM_OWNER_CAMERA_OBJECT] = { SEM_SCOPE_CAMERA, SEM_GUEST_RACER_MAX },
            [SEM_OWNER_CAMERA_MATRIX] = { SEM_SCOPE_CAMERA, SEM_GUEST_RACER_MAX },
            [SEM_OWNER_WEAPON] = { SEM_SCOPE_WEAPON, SEM_GUEST_WEAPON_COUNT },
            [SEM_OWNER_SOUND_VOICE] = { SEM_SCOPE_SOUND_VOICE, SEM_GUEST_SOUND_COUNT },
            [SEM_OWNER_SOUND_SLOT] = { SEM_SCOPE_SOUND_SLOT, SEM_GUEST_SOUND_COUNT },
#define POOL_SCOPE(id, access, root, offset, stride, count, ...) [SEM_OWNER_##id] = { SEM_SCOPE_POOL, count },
            SEM_POOL_OWNERS(POOL_SCOPE)
#undef POOL_SCOPE
            [SEM_OWNER_GLOBAL] = { SEM_SCOPE_GLOBAL, 1 },
        };
        if (d->guest.owner != SEM_OWNER_NONE)
            assert(d->scope == owned[d->guest.owner].scope && d->entities == owned[d->guest.owner].entities);
        /* Camera and HUD state is presentation, sound driver state output. */
        if (d->subsystem == SEM_SUB_CAMERA || d->subsystem == SEM_SUB_HUD) assert(d->role == SEM_ROLE_PRESENTATION);
        if (d->guest.owner == SEM_OWNER_SOUND_VOICE || d->guest.owner == SEM_OWNER_SOUND_SLOT)
            assert(d->role == SEM_ROLE_OUTPUT && d->modality == SEM_MODALITY_AUDIO);
        for (unsigned j = 0; j < i; j++) assert(strcmp(d->name, SEM_REGISTRY[j].name));
    }
    /* Approved comparison boundary (registry 34): every row is compared only
     * in the race, at starts and updates; session entry and exit samples carry
     * no rows and only pair sessions. */
    for (unsigned i = 0; i < SEM_OBS_COUNT; i++)
        assert(SEM_REGISTRY[i].boundaries == (SEM_AT_BIT(SEM_AT_START) | SEM_AT_BIT(SEM_AT_UPDATE)));
    for (unsigned i = 0; i < SEM_OUT_COUNT; i++) {
        const SemOutputDef *d = &SEM_OUTPUTS[i];
        assert(d->name && d->description && d->capture && d->comparator && d->evidence && d->coverage);
        assert(d->policy_reason);
    }
    for (size_t i = 0; i < SEM_AUDIT_COUNT; i++) {
        const SemAuditEntry *a = &SEM_AUDIT[i];
        assert(a->owner && a->field && a->where);
        bool named = false;
        for (unsigned j = 0; a->observation && j < SEM_OBS_COUNT; j++) named |= !strcmp(a->observation, SEM_REGISTRY[j].name);
        for (unsigned j = 0; a->observation && j < SEM_OUT_COUNT; j++) named |= !strcmp(a->observation, SEM_OUTPUTS[j].name);
        if (a->disposition == SEM_AUDIT_REGISTERED || a->disposition == SEM_AUDIT_COVERED) assert(named);
        else assert(a->note);
    }
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--catalogue")) {
        sem_catalogue(stdout);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--native64")) {
        for (unsigned obs = 0; obs < SEM_OBS_COUNT; ++obs) {
            const SemDef *d = &SEM_REGISTRY[obs];
            printf("%s\t%s\t%s\n", d->name, sem_native64_name(d->native64.status), d->native64.reason);
        }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--static-layout")) {
        for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
            const SemDef *d = &SEM_REGISTRY[obs];
            if (d->guest.owner == SEM_OWNER_GLOBAL)
                printf("%08x\t0\t1\t0\t%u\t%s\n", d->guest.offset,
                       d->arity * type_bytes(d->type), d->name);
            if (d->guest.owner == SEM_OWNER_RACER)
                printf("%08x\t%u\t%u\t%u\t%u\t%s\n", SEM_GUEST_RACERS, SEM_GUEST_RACER_BYTES,
                       SEM_GUEST_RACER_MAX, d->guest.offset, d->arity * type_bytes(d->type), d->name);
            if (d->guest.owner == SEM_OWNER_SOUND_VOICE || d->guest.owner == SEM_OWNER_SOUND_SLOT)
                printf("%08x\t%u\t%u\t%u\t%u\t%s\n",
                       d->guest.owner == SEM_OWNER_SOUND_VOICE ? SEM_GUEST_VOICES : SEM_GUEST_SLOTS,
                       d->guest.owner == SEM_OWNER_SOUND_VOICE ? SEM_GUEST_VOICE_BYTES : SEM_GUEST_SLOT_BYTES,
                       SEM_GUEST_SOUND_COUNT, d->guest.offset, d->arity * type_bytes(d->type), d->name);
#define STATIC_LAYOUT(id, access, root, first, stride, count, ...) \
            if (d->guest.owner == SEM_OWNER_##id && (!strcmp(#access, "STATIC") || !strcmp(#access, "LAPS") || !strcmp(#access, "BACKDROP_GROUP"))) \
                printf("%08x\t%u\t%u\t%u\t%u\t%s\n", root, stride, count, first + d->guest.offset, \
                       d->arity * type_bytes(d->type), d->name);
            SEM_POOL_OWNERS(STATIC_LAYOUT)
#undef STATIC_LAYOUT
        }
        return 0;
    }
    registry();
    layouts_tiled();
    assert(run(SEM_PROFILE_E_G, &SAME, &SAME, 0));
    /* Identical samples in different frame chunks still agree. */
    assert(run(SEM_PROFILE_E_G, &SAME, &SAME, 1));
    assert(run(SEM_PROFILE_E_G, &SAME, &SAME, 3));

    Variation weapon = SAME;
    for (unsigned i = 0; i < 2; ++i) {
        weapon.weapon_change = i ? SEM_WEAPON_UNKNOWN_55 : SEM_WEAPON_UNKNOWN_48;
        assert(run(SEM_PROFILE_E_G, &weapon, &SAME, 0));
        weapon.unexpected_weapon_bytes = true;
        assert(!run(SEM_PROFILE_E_G, &SAME, &weapon, 0));
        weapon.unexpected_weapon_bytes = false;
    }
    weapon.weapon_change = SEM_WEAPON_LAUNCH_HEADING;
    assert(!run(SEM_PROFILE_E_G, &weapon, &SAME, 0));
    weapon.weapon_change = SEM_WEAPON_TYPE;
    assert(!run(SEM_PROFILE_E_G, &SAME, &weapon, 0));
    weapon.weapon_change = SEM_WEAPON_CALLBACK;
    assert(!run(SEM_PROFILE_E_G, &SAME, &weapon, 0));
    weapon.weapon_change = SEM_WEAPON_NOTIFY;
    assert(!run(SEM_PROFILE_E_G, &SAME, &weapon, 0));

    Variation v = SAME;
    v.perturb_update = v.perturb_until = 4;   /* one value, recovered next update */
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    v = SAME;
    v.perturb_update = 7;                     /* the last update only */
    v.perturb_until = 7;
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    /* User-approved race menu gate: updates where either side's halt byte is
     * set, and the one closing the menu, are not compared. */
    v = SAME;
    v.halt_from = 3;
    v.halt_until = 4;
    v.perturb_update = 3;
    v.perturb_until = 5;                      /* under the menu and its closing update */
    assert(run(SEM_PROFILE_E_G, &SAME, &v, 0));
    Variation halted = SAME;
    halted.halt_from = 3;
    halted.halt_until = 4;
    v = SAME;
    v.perturb_update = v.perturb_until = 4;   /* the reference's menu covers the candidate */
    assert(run(SEM_PROFILE_E_G, &halted, &v, 0));
    v = halted;
    v.perturb_update = v.perturb_until = 2;   /* before the menu */
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    v = halted;
    v.perturb_update = v.perturb_until = 6;   /* after the closing update */
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    v = SAME;
    v.drop_ship = 14;                         /* a missing required item */
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    assert(!run(SEM_PROFILE_E_G, &v, &SAME, 0));
    assert(!run(SEM_PROFILE_E_G, &v, &v, 0));  /* missing on both sides is not valid absence */
    for (SemStatus st = SEM_ABSENT; st < SEM_STATUS_COUNT; st++) {
        v = SAME;
        v.ship_status = st;                   /* absent on one side, unavailable or invalid */
        assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
        assert(st == SEM_ABSENT ? run(SEM_PROFILE_E_G, &v, &v, 0)
                                : !run(SEM_PROFILE_E_G, &v, &v, 0));
    }
    v = SAME;
    v.updates = 9;                            /* one more update: lifecycles part */
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    v = SAME;
    v.start_field = 126;                      /* a loading offset alone does not fail parity */
    assert(run(SEM_PROFILE_E_G, &SAME, &v, 0));
    v.update_fields = 3;                      /* post-start timing must still agree */
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    /* The only clock exception: previous_time's sole reader tests zero.
     * A one-update sentinel disagreement must fail even if it recovers. */
    const int32_t previous_values[] = {0, 1, -1, 424, 222, INT32_MIN, INT32_MAX};
    for (SemProfile profile = 0; profile < SEM_PROFILE_COUNT; profile++) {
        Variation ref = SAME;
        ref.clock_field = SEM_RACE_PREVIOUS_TIME;
        for (unsigned a = 0; a < sizeof previous_values / sizeof *previous_values; a++) {
            ref.clock_value = previous_values[a];
            for (unsigned b = 0; b < sizeof previous_values / sizeof *previous_values; b++) {
                v = ref;
                v.clock_value = previous_values[b];
                assert(run(profile, &ref, &v, 0) == ((ref.clock_value == 0) == (v.clock_value == 0)));
            }
        }
        v = ref;
        v.drop_clock = true;
        assert(!run(profile, &ref, &v, 0));
        assert(!run(profile, &v, &v, 0));
        v.drop_clock = false;
        for (SemStatus st = SEM_ABSENT; st < SEM_STATUS_COUNT; st++) {
            v.clock_status = st;
            assert(!run(profile, &ref, &v, 0));
            assert(run(profile, &v, &v, 0) == (st == SEM_ABSENT));
        }
        /* Poll/pulse (registry 29): a start value is pre-race history; a
         * post-start gain or age mismatch fails even when the next update
         * agrees again. */
        const SemObs strict_clocks[] = {SEM_RACE_POLL_TIME, SEM_RACE_PULSE_CLOCK};
        for (unsigned i = 0; i < sizeof strict_clocks / sizeof *strict_clocks; i++) {
            for (SemBoundary boundary = SEM_AT_START; boundary <= SEM_AT_UPDATE; boundary++) {
                ref = SAME;
                ref.clock_field = strict_clocks[i];
                ref.clock_boundary = boundary;
                ref.clock_value = 424;
                v = ref;
                v.clock_value = 222;
                assert(run(profile, &ref, &v, 0) == (boundary == SEM_AT_START));
                v.drop_clock = true;
                assert(!run(profile, &ref, &v, 0));
                v.drop_clock = false;
                v.clock_status = SEM_INVALID;
                assert(!run(profile, &ref, &v, 0));
            }
        }
        const SemObs required_timing[] = {SEM_RACE_CLOCK, SEM_RACE_UPDATE_DELTA,
                                          SEM_HUD_ENERGY_TARGET, SEM_HUD_ENERGY_DISPLAY};
        for (unsigned i = 0; i < sizeof required_timing / sizeof *required_timing; i++) {
            ref = SAME;
            ref.clock_field = required_timing[i];
            ref.clock_value = 424;
            v = ref;
            v.clock_value = 222;
            assert(!run(profile, &ref, &v, 0));
        }
    }
    /* Native64 has no always-zero legacy category; do not fabricate its
     * storage. Real category counts remain exact in the comparison profile. */
    const SemObs bird_counts[] = {SEM_BIRD_UNUSED_COUNT, SEM_BIRD_GULL_COUNT, SEM_BIRD_BBIRD_COUNT};
    for (unsigned i = 0; i < sizeof bird_counts / sizeof *bird_counts; i++) {
        Variation ref = SAME;
        ref.clock_field = bird_counts[i];
        ref.clock_value = 424;
        v = ref;
        v.clock_value = 222;
        assert(run(SEM_PROFILE_E_G, &ref, &v, 0) == (bird_counts[i] == SEM_BIRD_UNUSED_COUNT));
        v.clock_status = SEM_UNAVAILABLE;
        assert(run(SEM_PROFILE_E_G, &ref, &v, 0) == (bird_counts[i] == SEM_BIRD_UNUSED_COUNT));
    }
    /* The boot roll is capture-only; compared setup fields, including the
     * retained card settings, must still detect mismatches. */
    const SemObs setup_rows[] = {SEM_RACE_SETUP_TRACK, SEM_RACE_SETUP_BOOT_ROLL, SEM_RACE_SETUP_CARD_WORDS};
    for (unsigned i = 0; i < sizeof setup_rows / sizeof *setup_rows; i++) {
        Variation ref = SAME;
        ref.clock_field = setup_rows[i];
        ref.clock_value = 14;
        v = ref;
        v.clock_value = 5;
        assert(run(SEM_PROFILE_E_G, &ref, &v, 0) == (setup_rows[i] == SEM_RACE_SETUP_BOOT_ROLL));
    }
    /* Reset-ring A: only never-written bytes are excluded; the written payload,
     * index and flag stay exact (every slot is written in SAME). */
    for (unsigned obs = SEM_RESET_A_DIRECTION; obs <= SEM_RESET_A_FLAG_TAIL; obs++) {
        Variation ref = SAME;
        ref.clock_field = (SemObs)obs;
        ref.clock_value = 424;
        v = ref;
        v.clock_value = 222;
        const bool residue = obs == SEM_RESET_A_DIRECTION_PAD || obs == SEM_RESET_A_AXIS_B_PAD ||
                             obs == SEM_RESET_A_AXIS_A_PAD || obs == SEM_RESET_A_CENTER_PAD ||
                             obs == SEM_RESET_A_CODE || obs == SEM_RESET_A_FLAG_TAIL;
        assert(run(SEM_PROFILE_E_G, &ref, &v, 0) == residue);
    }
    /* A slot's payload is absent on each side until that side inserts into it. */
    Variation ring = SAME;
    ring.ring = true;
    ring.ring_insert = 2;
    ring.ring_residue = 111;
    ring.ring_bump = -1;
    v = ring;
    v.ring_residue = 222;
    assert(run(SEM_PROFILE_E_G, &ring, &v, 0));   /* different residue, same insertions */
    v.ring_bump = 4;
    assert(!run(SEM_PROFILE_E_G, &ring, &v, 0));  /* the written slot still compares */
    v.ring_bump = -1;
    v.ring_insert = -1;
    assert(!run(SEM_PROFILE_E_G, &ring, &v, 0));  /* one side never inserts */
    v.ring_insert = 3;
    assert(!run(SEM_PROFILE_E_G, &ring, &v, 0));  /* inserted an update later */
    /* Bird, particle, debris and backdrop pads are excluded; written neighbours stay exact. */
    static const SemObs bird_pads[] = {
        SEM_BIRD_PAD_07, SEM_BIRD_PAD_0B, SEM_BIRD_PAD_0E, SEM_BIRD_PAD_2C, SEM_BIRD_PAD_3C,
        SEM_BIRD_PAD_4C, SEM_BIRD_PAD_5C, SEM_BIRD_PAD_6C, SEM_BIRD_PAD_7C, SEM_BIRD_PAD_8C,
        SEM_BIRD_PAD_9C, SEM_BIRD_PAD_B7, SEM_BIRD_STATE_UNTOUCHED, SEM_BIRD_STATE_TAIL,
        SEM_PARTICLE_PAD_00, SEM_PARTICLE_PAD_0C, SEM_PARTICLE_PAD_16, SEM_PARTICLE_PAD_1E,
        SEM_PARTICLE_PAD_35, SEM_PARTICLE_PAD_41, SEM_PARTICLE_PAD_4C, SEM_DEBRIS_PAD_0C,
        SEM_DEBRIS_PAD_1C, SEM_DEBRIS_PAD_23, SEM_DEBRIS_PAD_2F, SEM_BACKDROP_SPRITE_PAD_0C,
        SEM_BACKDROP_SPRITE_PAD_17, SEM_BACKDROP_OBJECT_PAD_0C, SEM_BACKDROP_OBJECT_PAD_1C,
        SEM_BACKDROP_OBJECT_PAD_2C, SEM_BACKDROP_OBJECT_PAD_3C, SEM_BACKDROP_OBJECT_PAD_4C,
    }, bird_written[] = {
        SEM_BIRD_FLAGS, SEM_BIRD_FLAGS_04, SEM_BIRD_STATE_BYTES, SEM_BIRD_VECTOR_30, SEM_BIRD_TARGET,
        SEM_BIRD_COLOR, SEM_BIRD_STATE_MODE, SEM_PARTICLE_KIND, SEM_PARTICLE_ACTIVE,
        SEM_PARTICLE_ACCELERATION, SEM_DEBRIS_COLOR, SEM_DEBRIS_TAIL_COLOR, SEM_DEBRIS_FADE_SPAN,
        SEM_DEBRIS_ACTIVE, SEM_DEBRIS_LIFE, SEM_DEBRIS_KIND, SEM_BACKDROP_SPRITE_POSITION,
        SEM_BACKDROP_SPRITE_LIFE, SEM_BACKDROP_OBJECT_START, SEM_BACKDROP_OBJECT_END,
        SEM_BACKDROP_OBJECT_P0, SEM_BACKDROP_OBJECT_P1, SEM_BACKDROP_OBJECT_VELOCITY,
    };
    for (unsigned i = 0; i < sizeof bird_pads / sizeof *bird_pads + sizeof bird_written / sizeof *bird_written; i++) {
        const bool pad = i < sizeof bird_pads / sizeof *bird_pads;
        Variation ref = SAME;
        ref.clock_field = pad ? bird_pads[i] : bird_written[i - sizeof bird_pads / sizeof *bird_pads];
        ref.clock_value = 424;
        v = ref;
        v.clock_value = 222;
        assert(run(SEM_PROFILE_E_G, &ref, &v, 0) == pad);
    }
    /* shown is absent before the first bird update; depth_class and heading
     * until either side activates the bird, heading only on a writer. */
    Variation bird = SAME;
    bird.bird = true;
    bird.bird_activate = 3;
    bird.bird_residue = 231;
    bird.bird_bump = -1;
    v = bird;
    v.bird_residue = 0;
    assert(run(SEM_PROFILE_E_G, &bird, &v, 0));   /* different residue, same activation */
    v.bird_bump = 5;
    assert(!run(SEM_PROFILE_E_G, &bird, &v, 0));  /* the activated bird still compares */
    v.bird_bump = -1;
    v.bird_activate = -1;
    assert(!run(SEM_PROFILE_E_G, &bird, &v, 0));  /* one side never activates */
    assert(!run(SEM_PROFILE_E_G, &v, &bird, 0));
    v.bird_activate = 4;
    assert(!run(SEM_PROFILE_E_G, &bird, &v, 0));  /* activated an update later */
    bird.bird_follower = true;
    v = bird;
    v.bird_residue = 0;
    assert(run(SEM_PROFILE_E_G, &bird, &v, 0));   /* a follower's heading stays residue */
    v.bird_bump = 5;
    assert(!run(SEM_PROFILE_E_G, &bird, &v, 0));  /* its depth_class still compares */
    /* Particle life compares only while kind is 3 or 4, its only readers. */
    Variation life = SAME;
    life.clock_field = SEM_PARTICLE_LIFE;
    life.clock_value = 7;
    v = life;
    v.clock_value = 15;
    assert(run(SEM_PROFILE_E_G, &life, &v, 0));    /* spawned kinds: residue */
    life.particle_kind = v.particle_kind = 5;
    assert(run(SEM_PROFILE_E_G, &life, &v, 0));    /* undrawn kind */
    life.particle_kind = v.particle_kind = 3;
    assert(!run(SEM_PROFILE_E_G, &life, &v, 0));   /* sequence kinds compare */
    life.particle_kind = v.particle_kind = 4;
    assert(!run(SEM_PROFILE_E_G, &life, &v, 0));
    v.particle_kind = 1;
    assert(!run(SEM_PROFILE_E_G, &life, &v, 0));   /* kind disagreement still fails */
    /* Backdrop fade compares once either side's group flag has risen this session. */
    Variation backdrop = SAME;
    backdrop.backdrop = true;
    backdrop.backdrop_live = 3;
    backdrop.backdrop_residue = 231;
    backdrop.backdrop_bump = -1;
    backdrop.backdrop_down = -1;
    v = backdrop;
    v.backdrop_residue = 0;
    assert(run(SEM_PROFILE_E_G, &backdrop, &v, 0));   /* different residue, same live update */
    v.backdrop_bump = 5;
    assert(!run(SEM_PROFILE_E_G, &backdrop, &v, 0));  /* the live group still compares */
    backdrop.backdrop_down = v.backdrop_down = 4;
    assert(!run(SEM_PROFILE_E_G, &backdrop, &v, 0));  /* ... after its flag falls again */
    v = backdrop;
    v.backdrop_residue = 0;
    v.backdrop_live = -1;
    assert(!run(SEM_PROFILE_E_G, &backdrop, &v, 0));  /* one side never goes live */
    assert(!run(SEM_PROFILE_E_G, &v, &backdrop, 0));
    /* A voice end one update apart passes for that one sample only. */
    Variation voice = SAME;
    voice.voice = true;
    voice.voice_end = 5;
    voice.slot_flags = 1;
    v = voice;
    v.voice_end = 4;
    assert(run(SEM_PROFILE_E_G, &voice, &v, 0));    /* candidate frees an update early */
    assert(run(SEM_PROFILE_E_G, &v, &voice, 0));    /* ... or late */
    v.voice_end = 3;
    assert(!run(SEM_PROFILE_E_G, &voice, &v, 0));   /* two updates apart */
    v.voice_end = -1;
    assert(!run(SEM_PROFILE_E_G, &voice, &v, 0));   /* never freed */
    voice.slot_flags = 3;
    v = voice;
    v.voice_end = 4;
    assert(!run(SEM_PROFILE_E_G, &voice, &v, 0));   /* a completion-callback slot */
    Variation clocks = SAME;
    clocks.clocks = true;
    clocks.clock_base = 804;
    clocks.clock_gap = 6;
    clocks.clock_skip = -1;
    clocks.pulse_first = 1;
    v = clocks;
    v.clock_base = 192;
    v.clock_gap = 2;
    v.pulse_base = 12688;
    assert(run(SEM_PROFILE_E_G, &clocks, &v, 0));    /* front-end, loading, start setup, inherited stamp */
    v.clock_base = INT32_MAX - 8;
    assert(run(SEM_PROFILE_E_G, &clocks, &v, 0));    /* the gain wraps */
    v.clock_skip = 4;
    assert(!run(SEM_PROFILE_E_G, &clocks, &v, 0));   /* one update gains more */
    v = clocks;
    v.pulse_first = 2;
    assert(!run(SEM_PROFILE_E_G, &clocks, &v, 0));   /* the first stamp moves an update later */
    v.pulse_first = -1;
    assert(!run(SEM_PROFILE_E_G, &clocks, &v, 0));   /* one side never stamps */
    assert(!run(SEM_PROFILE_E_G, &v, &clocks, 0));
    clocks.pulse_first = -1;
    v.pulse_base = 12688;
    assert(run(SEM_PROFILE_E_G, &clocks, &v, 0));    /* neither stamps: only gains compare */
    v = SAME;
    v.all_absent = true;                      /* valid absence: coverage only, not a requirement */
    assert(run(SEM_PROFILE_E_G, &v, &v, 0));
    assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0)); /* presence differs even with no paired ship values */
    assert(!run(SEM_PROFILE_E_G, &v, &SAME, 0));

    /* Corruption at/above the old entity mask width, including the last row,
     * must fail even after the next update recovers. */
    const int lap_entities[] = {31, 32, 127, 639};
    for (unsigned i = 0; i < sizeof lap_entities / sizeof *lap_entities; i++) {
        v = SAME;
        v.lap_entity = lap_entities[i];
        assert(!run(SEM_PROFILE_E_G, &SAME, &v, 0));
    }

    /* Outputs: identical sound in any chunking agrees; every actual departure fails. */
    Outputs o = PLAIN;
    for (unsigned chunk = 1; chunk <= 2 * PER_FRAME + 1; chunk += 293) {
        o.chunk = chunk;
        assert(run_out(&o));
    }
    o = PLAIN;
    o.picture_frame = 3;                                /* one differing picture */
    assert(!run_out(&o));
    o = PLAIN;
    o.sample_at = (long)PART_FRAMES * PER_FRAME - 1;   /* the part's last sample */
    assert(!run_out(&o));
    o = PLAIN;
    o.drop_at = 100;
    assert(!run_out(&o));
    o = PLAIN;
    o.dup_at = 100;
    assert(!run_out(&o));
    o = PLAIN;
    o.extra_frames = 1;                                 /* a longer race part, equal where both ran */
    assert(!run_out(&o));
    o = PLAIN;
    o.none = true;                                      /* outputs unexercised; state still compared */
    assert(run_out(&o));
    v = SAME;
    v.no_values = true;
    assert(run_outputs(SEM_PROFILE_E_G, &v, &v, 0, &PLAIN)); /* outputs alone validate comparisons */
    assert(!run_outputs(SEM_PROFILE_E_G, &v, &v, 0, &o));   /* absolutely nothing compared: not a pass */
    o = PLAIN;
    o.extra_frames = -PART_FRAMES;                      /* one side emits no sound: duration mismatch */
    assert(!run_out(&o));

    /* Malformed streams fail, and an unfinished run is not a pass. */
    const SemMachine machines[2] = { SEM_MACHINE_E, SEM_MACHINE_G };
    const char *const names[2] = { "E", "G" };
    FILE *out = fopen("/dev/null", "w");
    static Stream a, b;
    scenario(&a, &SAME, SEM_MACHINE_E);
    scenario(&b, &SAME, SEM_MACHINE_G);
    const uint8_t overflow[4] = { 0x58, 0x4d, 0x45, 0x53 };
    for (int c = 0; c < 4; c++) {
        Semantic *s = semantic_new(SEM_PROFILE_E_G, machines, names, "test");
        outputs(s, &PLAIN, out);
        semantic_feed(s, 0, a.bytes, a.n, out);
        if (c == 0) {
            semantic_feed(s, 1, b.bytes, b.n - 4, out);           /* cut short */
        } else if (c == 1) {
            semantic_feed(s, 1, overflow, sizeof overflow, out);   /* the machine overflowed */
        } else if (c == 2) {
            static uint8_t bad[sizeof b.bytes];
            memcpy(bad, b.bytes, b.n);
            sem_put32(bad + 7 * 4, SEM_OBS_COUNT);                /* unknown observation id */
            semantic_feed(s, 1, bad, b.n, out);
        } else {
            semantic_feed(s, 1, b.bytes, b.n, out);
            assert(!semantic_passed(s));                           /* not finished */
        }
        semantic_finish(s, out);
        assert(c == 3 ? semantic_passed(s) : !semantic_passed(s));
        semantic_free(s);
    }
    fclose(out);
    puts("semantic: registry, guest layout and comparator checks passed");
    return 0;
}
