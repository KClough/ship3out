/* Semantic observations of guest RAM (E's core): see
 * wipe/semantic_guest.h. Values are read at the race session's lifecycle
 * probes and queued until the frame is sent. */
#include "wipe/semantic_guest.h"
#include "wipe/semantic.h"

#include <string.h>

static struct {
    uint8_t buf[SEM_FRAME_BYTES_MAX];
    size_t n;
    bool overflow;
    size_t sample_at;       /* where the sample being written starts */
    uint32_t items;
    uint32_t sessions;      /* sessions entered so far */
    uint32_t session, start, update;
    bool started;           /* the current session has passed its first start */
    bool start_pending;     /* setup armed the next first inner-loop entry */
    uint32_t session_field, start_field;
    uint32_t session_draws; /* BIOS rand draws before the session entry */
} sg;

static SemGuestSource src;

static void word(uint32_t v)
{
    if (sg.overflow) return;
    if (sg.n + 4 > sizeof sg.buf) {
        sg.overflow = true;
        return;
    }
    sem_put32(sg.buf + sg.n, v);
    sg.n += 4;
}

static void begin(SemBoundary boundary)
{
    sg.sample_at = sg.n;
    sg.items = 0;
    word(SEM_MAGIC);
    word(boundary);
    word(sg.session);
    word(sg.start);
    word(sg.update);
    word(0);   /* items, patched by end() */
    word(0);   /* words, patched by end() */
}

static void end(void)
{
    if (sg.overflow) return;
    sem_put32(sg.buf + sg.sample_at + 20, sg.items);
    sem_put32(sg.buf + sg.sample_at + 24, (uint32_t)((sg.n - sg.sample_at) / 4 - SEM_HEADER_WORDS));
}

static void item(SemObs obs, unsigned entity, SemStatus status, unsigned arity, const int32_t *values)
{
    word((uint32_t)obs | (uint32_t)entity << 16);
    word((uint32_t)status | (uint32_t)arity << 8);
    for (unsigned i = 0; i < arity; i++) word((uint32_t)values[i]);
    sg.items++;
}

static void scalar(SemObs obs, uint32_t v)
{
    int32_t value = (int32_t)v;
    item(obs, 0, SEM_OK, 1, &value);
}

/* KSEG0 RAM only: the game's own pointers are all KSEG0. */
static const uint8_t *ram(uint32_t addr, uint32_t length)
{
    if (addr < 0x80000000u) return NULL;
    uint32_t p = addr - 0x80000000u;
    if (p >= src.ram_size || src.ram_size - p < length) return NULL;
    return src.ram + p;
}

static uint32_t le32(const uint8_t *p) { return sem_get32(p); }

static unsigned type_bytes(SemType t)
{
    return t == SEM_S32 || t == SEM_U32 ? 4 : t == SEM_S16 || t == SEM_U16 ? 2 : 1;
}

static int32_t element(SemType t, const uint8_t *p)
{
    switch (t) {
    case SEM_S16: return (int16_t)(uint16_t)(p[0] | p[1] << 8);
    case SEM_U16: return (int32_t)(uint16_t)(p[0] | p[1] << 8);
    case SEM_S8:  return (int8_t)p[0];
    case SEM_U8:  return p[0];
    default:      return (int32_t)le32(p);
    }
}

/* An owner's rows: row(k) is entity k's record, or NULL with status[k]. */
typedef struct {
    const uint8_t *row[SEM_ENTITY_MAX];
    SemStatus status[SEM_ENTITY_MAX];
} Rows;

static Rows owner[SEM_OWNER_GLOBAL];
static const unsigned entities[SEM_OWNER_GLOBAL] = {
    [SEM_OWNER_SHIP] = SEM_GUEST_SHIP_COUNT,          [SEM_OWNER_RACER] = SEM_GUEST_RACER_MAX,
    [SEM_OWNER_CAMERA] = SEM_GUEST_RACER_MAX,         [SEM_OWNER_CAMERA_OBJECT] = SEM_GUEST_RACER_MAX,
    [SEM_OWNER_CAMERA_MATRIX] = SEM_GUEST_RACER_MAX,  [SEM_OWNER_WEAPON] = SEM_GUEST_WEAPON_COUNT,
    [SEM_OWNER_SOUND_VOICE] = SEM_GUEST_SOUND_COUNT,  [SEM_OWNER_SOUND_SLOT] = SEM_GUEST_SOUND_COUNT,
#define POOL_ENTITIES(id, access, root, offset, stride, count, ...) [SEM_OWNER_##id] = count,
    SEM_POOL_OWNERS(POOL_ENTITIES)
#undef POOL_ENTITIES
};

/* Maps a retail reference to its canonical identity, or a status. */
static SemStatus canonical(SemTransform t, uint32_t raw, int32_t *out)
{
    *out = (int32_t)raw;
    if (t == SEM_XFORM_NONE) return SEM_OK;
    if (raw == 0) return SEM_ABSENT;
    if (t == SEM_XFORM_CODE) {
        /* Three original no-op entries share one native function. Their
         * bodies are identical returns (weapon_dispatch.h). */
        if (raw == 0x8015bc98u || raw == 0x8015b444u) *out = (int32_t)0x8015bc90u;
        if (raw == 0x801599c4u) *out = (int32_t)0x8015b188u; /* identical model draw */
        return raw >= 0x80000000u && raw - 0x80000000u < src.ram_size ? SEM_OK : SEM_INVALID;
    }
    if (t == SEM_XFORM_BIRD_MODEL) {
        static const uint32_t roots[] = {0x80188224u, 0x801883a8u};
        static const unsigned counts[] = {17, 16};
        unsigned identity = 1;
        if (!ram(raw, 1)) return SEM_INVALID;
        for (unsigned species = 0; species < 2; ++species) {
            const uint8_t *table = ram(roots[species], counts[species] * 4);
            if (!table) return SEM_INVALID;
            for (unsigned k = 0; k < counts[species]; ++k, ++identity)
                if (le32(table + k * 4) == raw) {
                    *out = (int32_t)identity;
                    return SEM_OK;
                }
        }
        return SEM_INVALID;
    }
    if (t == SEM_XFORM_REFERENCE) {
        const uint8_t *target = ram(raw, 1);
        if (!target) return SEM_INVALID;
        /* Exact owner/row identity, not a numerical address. Aliases use the
         * first registered owner, deterministically on each machine. */
        for (unsigned o = 1; o < SEM_OWNER_GLOBAL; o++)
            for (unsigned k = 0; k < entities[o]; k++)
                if (owner[o].row[k] == target) {
                    *out = (int32_t)(o * SEM_ENTITY_MAX + k);
                    return SEM_OK;
                }
        return SEM_INVALID;
    }
    const uint8_t *at = ram(SEM_GUEST_CIRCUIT, 4);
    const uint8_t *circuit = at ? ram(le32(at), SEM_GUEST_CIRCUIT_BYTES) : NULL;
    if (!circuit) return SEM_INVALID;
    uint32_t base = le32(circuit + (t == SEM_XFORM_FACE ? 0x10 : SEM_GUEST_CIRCUIT_SECTIONS));
    uint32_t count = le32(circuit + (t == SEM_XFORM_FACE ? 0x04 : SEM_GUEST_CIRCUIT_SECTION_COUNT));
    uint32_t stride = t == SEM_XFORM_FACE ? 0x18 : SEM_GUEST_SECTION_BYTES;
    uint32_t offset = raw - base;
    if (!ram(base, 0) || count > src.ram_size / stride || !ram(base, count * stride)
        || raw < base || offset % stride || offset / stride >= count)
        return SEM_INVALID;
    *out = (int32_t)(offset / stride);
    return SEM_OK;
}

/* `at` is the field's first element in guest RAM, or NULL when its owner is
 * missing: `missing` says whether legitimately (absent) or not (invalid). */
static void field(SemObs obs, unsigned entity, const uint8_t *at, SemStatus missing)
{
    const SemDef *d = &SEM_REGISTRY[obs];
    if (!at) {
        item(obs, entity, missing, 0, NULL);
        return;
    }
    /* Init writes only active=0, leaving the section word unconstructed.
     * Spawn constructs section when activating a slot; inactive slots
     * therefore have no section identity, not an invalid pointer. Numeric
     * retained fields remain observed separately, including their differences. */
    if (obs == SEM_PARTICLE_SECTION && at[0x44 - 0x28] == 0) {
        item(obs, entity, SEM_ABSENT, 0, NULL);
        return;
    }
    /* User-approved (2026-11-21): weapons_reset clears only life and type, so
     * a free record (life 0) keeps its section pointer into the previous
     * circuit; spawn reconstructs it and no reader uses it while free. */
    if (obs == SEM_WEAPON_SECTION && at[-0x08] == 0 && at[-0x07] == 0) {
        item(obs, entity, SEM_ABSENT, 0, NULL);
        return;
    }
    unsigned size = type_bytes(d->type);
    int32_t v[SEM_ARITY_MAX];
    SemStatus status = SEM_OK;
    for (unsigned i = 0; i < d->arity && status == SEM_OK; i++)
        status = canonical(d->guest.transform, (uint32_t)element(d->type, at + i * size), &v[i]);
    if (status == SEM_OK) item(obs, entity, SEM_OK, d->arity, v);
    else item(obs, entity, status, 0, NULL);
}


/* Rows `stride` apart from `base`; a NULL base gives every row `missing`. */
static void array(Rows *r, const uint8_t *base, unsigned n, uint32_t stride, SemStatus missing)
{
    for (unsigned k = 0; k < n; k++) {
        r->row[k] = base ? base + k * stride : NULL;
        r->status[k] = missing;
    }
}

/* A record whose gate byte is clear is not an object: the original's consumers skip
 * it before reading any other field, so its allocator residue is not compared. */
static void retire(Rows *r, unsigned n, uint32_t live)
{
    for (unsigned k = 0; k < n; k++) {
        if (!r->row[k] || r->row[k][live]) continue;
        r->row[k] = NULL;
        r->status[k] = SEM_ABSENT;
    }
}

/* Trail update/draw read an aligned pair only while the even record's gate is
 * set. The ring addresses slots 0..61; the final allocated pair is residue. */
static void retire_trail_pairs(Rows *r)
{
    for (unsigned k = 0; k < SEM_POOL_TRAIL_COUNT; k += 2) {
        const uint8_t *gate = k < 62 ? r->row[k] : NULL;
        for (unsigned j = 0; j < 2; ++j) {
            if ((k < 62 && !gate) || (gate && gate[0x2c]) || !r->row[k + j]) continue;
            r->row[k + j] = NULL;
            r->status[k + j] = SEM_ABSENT;
        }
    }
}

/* Follows the pointer at `offset` of each row: null is absent (nothing to
 * point at), outside RAM invalid. Missing rows stay missing. */
static void follow(Rows *to, const Rows *from, unsigned n, uint32_t offset, uint32_t bytes)
{
    for (unsigned k = 0; k < n; k++) {
        to->row[k] = NULL;
        to->status[k] = from->status[k];
        if (!from->row[k]) continue;
        uint32_t p = le32(from->row[k] + offset);
        to->row[k] = p ? ram(p, bytes) : NULL;
        to->status[k] = p ? SEM_INVALID : SEM_ABSENT;
    }
}

/* The record array a global pointer points at, as `follow` resolves it. */
static const uint8_t *pointed(uint32_t global, uint32_t bytes, SemStatus *status)
{
    const uint8_t *at = ram(global, 4);
    uint32_t p = at ? le32(at) : 0;
    *status = at && !p ? SEM_ABSENT : SEM_INVALID;
    return p ? ram(p, bytes) : NULL;
}

typedef enum { POOL_STATIC, POOL_LAPS, POOL_POINTER, POOL_TRAIL, POOL_BACKDROP_GROUP,
               POOL_BACKDROP_SPRITE, POOL_BACKDROP_OBJECT, POOL_BIRD, POOL_BIRD_STATE,
               POOL_RACER_BLOCK, POOL_RACER_BLOCK_HEADER, POOL_RACER_LINK } PoolAccess;
static const struct {
    SemOwner owner;
    PoolAccess access;
    uint32_t root, offset, stride, count;
} pools[] = {
#define POOL_LAYOUT(id, access, root, offset, stride, count, ...) \
    { SEM_OWNER_##id, POOL_##access, root, offset, stride, count },
    SEM_POOL_OWNERS(POOL_LAYOUT)
#undef POOL_LAYOUT
};

static void fields(SemBoundary boundary)
{
    SemStatus missing;

    const uint8_t *ships = pointed(SEM_GUEST_SHIPS, SEM_GUEST_SHIP_COUNT * SEM_GUEST_SHIP_BYTES, &missing);
    array(&owner[SEM_OWNER_SHIP], ships, SEM_GUEST_SHIP_COUNT, SEM_GUEST_SHIP_BYTES, SEM_INVALID);
    for (unsigned k = 0; k < SEM_GUEST_SHIP_COUNT; k++)   /* a row must be the slot it claims */
        if (ships && ships[k * SEM_GUEST_SHIP_BYTES + SEM_GUEST_SHIP_INDEX] != k) owner[SEM_OWNER_SHIP].row[k] = NULL;

    const uint8_t *count = ram(SEM_GUEST_RACER_COUNT, 2);
    unsigned racers = count ? (unsigned)element(SEM_U16, count) : ~0u;
    const uint8_t *racer_rows = racers <= SEM_GUEST_RACER_MAX
                                    ? ram(SEM_GUEST_RACERS, SEM_GUEST_RACER_MAX * SEM_GUEST_RACER_BYTES)
                                    : NULL;
    Rows *r = &owner[SEM_OWNER_RACER];
    array(r, racer_rows, SEM_GUEST_RACER_MAX, SEM_GUEST_RACER_BYTES, SEM_INVALID);
    for (unsigned k = racers; racer_rows && k < SEM_GUEST_RACER_MAX; k++) {   /* rows past the live count */
        r->row[k] = NULL;
        r->status[k] = SEM_ABSENT;
    }
    follow(&owner[SEM_OWNER_CAMERA], r, SEM_GUEST_RACER_MAX, SEM_GUEST_RACER_CAMERA, SEM_GUEST_CAMERA_BYTES);
    follow(&owner[SEM_OWNER_CAMERA_OBJECT], &owner[SEM_OWNER_CAMERA], SEM_GUEST_RACER_MAX,
           SEM_GUEST_CAMERA_OBJECT, SEM_GUEST_OBJECT_BYTES);
    follow(&owner[SEM_OWNER_CAMERA_MATRIX], &owner[SEM_OWNER_CAMERA_OBJECT], SEM_GUEST_RACER_MAX,
           SEM_GUEST_OBJECT_MATRIX, SEM_GUEST_OBJECT_BYTES);

    const uint8_t *weapons =
        pointed(SEM_GUEST_WEAPONS, SEM_GUEST_WEAPON_COUNT * SEM_GUEST_WEAPON_BYTES, &missing);
    array(&owner[SEM_OWNER_WEAPON], weapons, SEM_GUEST_WEAPON_COUNT, SEM_GUEST_WEAPON_BYTES, missing);
    array(&owner[SEM_OWNER_SOUND_VOICE], ram(SEM_GUEST_VOICES, SEM_GUEST_SOUND_COUNT * SEM_GUEST_VOICE_BYTES),
          SEM_GUEST_SOUND_COUNT, SEM_GUEST_VOICE_BYTES, SEM_INVALID);
    array(&owner[SEM_OWNER_SOUND_SLOT], ram(SEM_GUEST_SLOTS, SEM_GUEST_SOUND_COUNT * SEM_GUEST_SLOT_BYTES),
          SEM_GUEST_SOUND_COUNT, SEM_GUEST_SLOT_BYTES, SEM_INVALID);

    for (unsigned i = 0; i < sizeof pools / sizeof *pools; i++) {
        const uint32_t root = pools[i].root, offset = pools[i].offset;
        const uint32_t stride = pools[i].stride, n = pools[i].count;
        Rows *rows = &owner[pools[i].owner];
        array(rows, NULL, n, stride, SEM_INVALID);
        switch (pools[i].access) {
        case POOL_RACER_LINK:
        case POOL_RACER_BLOCK_HEADER:
            follow(rows, r, SEM_GUEST_RACER_MAX, root, stride);
            break;
        case POOL_RACER_BLOCK: {
            for (unsigned k = 0; k < SEM_GUEST_RACER_MAX; k++) {
                const uint8_t *base = NULL;
                SemStatus status = r->status[k];
                if (r->row[k]) {
                    uint32_t ptr = le32(r->row[k] + root);
                    base = ptr ? ram(ptr, offset + 7 * stride) : NULL;
                    status = ptr ? SEM_INVALID : SEM_ABSENT;
                }
                for (unsigned j = 0; j < 7; j++) {
                    rows->row[k * 7 + j] = base ? base + offset + j * stride : NULL;
                    rows->status[k * 7 + j] = status;
                }
            }
            break;
        }
        case POOL_BIRD:
        case POOL_BIRD_STATE: {
            const uint8_t *at = ram(0x80187ce8u, 4);
            uint32_t count = at ? le32(at) : UINT32_MAX;
            if (count > n) break;
            const uint8_t *birds = count ? pointed(root, count * 0xccu, &missing) : NULL;
            for (unsigned k = 0; k < n; k++) {
                if (k >= count) rows->status[k] = SEM_ABSENT;
                else if (!birds) rows->status[k] = missing;
                else if (pools[i].access == POOL_BIRD) rows->row[k] = birds + k * 0xccu;
                else {
                    uint32_t ptr = le32(birds + k * 0xccu + 0xbc);
                    rows->row[k] = ptr ? ram(ptr, stride) : NULL;
                    rows->status[k] = ptr ? SEM_INVALID : SEM_ABSENT;
                }
            }
            break;
        }
        case POOL_LAPS: {
            const uint8_t *at = ram(SEM_GUEST_ROUTE_COUNT, 4);
            uint32_t count = at ? le32(at) : UINT32_MAX;
            if (count > n) break;
            if (count) {
                const uint8_t *circuit = pointed(SEM_GUEST_CIRCUIT, SEM_GUEST_CIRCUIT_BYTES, &missing);
                uint32_t sections = circuit ? le32(circuit + SEM_GUEST_CIRCUIT_SECTION_COUNT) : 0;
                if (!circuit || sections > INT32_MAX || count > sections) break;
            }
            const uint8_t *base = ram(root + offset, count * stride);
            for (unsigned k = 0; k < n; ++k) {
                if (k >= count) rows->status[k] = SEM_ABSENT;
                else if (base) rows->row[k] = base + k * stride;
            }
            break;
        }
        case POOL_STATIC:
            array(rows, ram(root + offset, n * stride), n, stride, SEM_INVALID);
            break;
        case POOL_TRAIL: {
            const uint8_t *enabled = ram(0x80176280u, 1);
            if (!enabled) break;
            if (!*enabled) {
                array(rows, NULL, n, stride, SEM_ABSENT);
                break;
            }
        } /* fall through */
        case POOL_POINTER: {
            const uint8_t *base = pointed(root, offset + n * stride, &missing);
            array(rows, base ? base + offset : NULL, n, stride, missing);
            break;
        }
        case POOL_BACKDROP_GROUP:
        case POOL_BACKDROP_SPRITE:
        case POOL_BACKDROP_OBJECT: {
            const uint8_t *state = ram(root, 0x280);
            if (!state) break;
            uint32_t groups = le32(state + 0x14);
            uint32_t capacity = n / 4;
            uint32_t count = pools[i].access == POOL_BACKDROP_GROUP ? 1
                             : le32(state + (pools[i].access == POOL_BACKDROP_SPRITE ? 0 : 0x0c));
            if (groups > 4 || count > capacity) break;
            for (unsigned g = 0; g < 4; g++) {
                SemStatus status = SEM_ABSENT;
                const uint8_t *base = NULL;
                if (g < groups && count) {
                    if (pools[i].access == POOL_BACKDROP_GROUP) base = state + offset + g * stride;
                    else {
                        uint32_t ptr = le32(state + offset + 4 * g);
                        base = ptr ? ram(ptr, count * stride) : NULL;
                        status = ptr ? SEM_INVALID : SEM_ABSENT;
                    }
                }
                for (unsigned k = 0; k < capacity; k++) {
                    rows->row[g * capacity + k] = base && k < count ? base + k * stride : NULL;
                    rows->status[g * capacity + k] = k < count ? status : SEM_ABSENT;
                }
            }
            break;
        }
        }
        if (pools[i].owner == SEM_OWNER_TRAIL) {
            retire_trail_pairs(rows);
        } else {
            const uint32_t live = sem_pool_live_offset(pools[i].owner);
            if (live != SEM_POOL_ALWAYS_LIVE) retire(rows, n, live);
        }
    }

    for (unsigned obs = 0; obs < SEM_OBS_COUNT; obs++) {
        const SemDef *d = &SEM_REGISTRY[obs];
        SemOwner o = d->guest.owner;
        if (o == SEM_OWNER_NONE || !(d->boundaries & SEM_AT_BIT(boundary))) continue;
        if (o == SEM_OWNER_GLOBAL) {
            field(obs, 0, ram(d->guest.offset, d->arity * type_bytes(d->type)), SEM_INVALID);
            continue;
        }
        for (unsigned k = 0; k < entities[o]; k++) {
            const uint8_t *row = owner[o].row[k];
            field(obs, k, row ? row + d->guest.offset : NULL, owner[o].status[k]);
        }
    }
}

void semantic_guest_probe(uint32_t pc, uint32_t field)
{
    SemBoundary at;
    switch (pc) {
    case SEM_PC_SESSION_ENTER:
        sg.session = sg.sessions++;
        sg.start = sg.update = 0;
        sg.started = false;
        sg.start_pending = false;
        sg.session_field = field;
        sg.session_draws = src.bios_rand_draws(src.context);
        at = SEM_AT_SESSION_ENTER;
        break;
    case SEM_PC_START_SETUP:
        sg.start_pending = true;
        return;
    case SEM_PC_START:
        if (!sg.start_pending) return;
        sg.start_pending = false;
        sg.start = sg.started ? sg.start + 1 : 0;
        sg.started = true;
        sg.update = 0;
        sg.start_field = field;
        at = SEM_AT_START;
        break;
    case SEM_PC_UPDATE:
        at = SEM_AT_UPDATE;
        break;
    case SEM_PC_SESSION_EXIT:
        at = SEM_AT_SESSION_EXIT;
        break;
    default:
        return;
    }
    begin(at);
    if (SEM_REGISTRY[SEM_LIFECYCLE_FIELD_SESSION].boundaries & SEM_AT_BIT(at))
        scalar(SEM_LIFECYCLE_FIELD_SESSION, field - sg.session_field);
    if (SEM_REGISTRY[SEM_LIFECYCLE_FIELD_START].boundaries & SEM_AT_BIT(at))
        scalar(SEM_LIFECYCLE_FIELD_START, field - sg.start_field);
    if (SEM_REGISTRY[SEM_RNG_BIOS_STATE].boundaries & SEM_AT_BIT(at))
        scalar(SEM_RNG_BIOS_STATE, src.bios_rand_state(src.context));
    if (SEM_REGISTRY[SEM_RNG_SESSION_DRAWS].boundaries & SEM_AT_BIT(at)) {
        uint32_t draws = src.bios_rand_draws(src.context) - sg.session_draws;
        int32_t consumed[2] = { (int32_t)draws, draws ? (int32_t)src.bios_rand_state(src.context) : 0 };
        item(SEM_RNG_SESSION_DRAWS, 0, SEM_OK, 2, consumed);
    }
    fields(at);
    end();
    if (at == SEM_AT_UPDATE) sg.update++;
}

void semantic_guest_use(const SemGuestSource *source)
{
    src = *source;
}

size_t semantic_guest_take(uint8_t *out, size_t room)
{
    size_t n = sg.n;
    if (sg.overflow || n > room) {
        if (room < 4) return 0;
        sem_put32(out, SEM_OVERFLOW);
        n = 4;
    } else {
        memcpy(out, sg.buf, n);
    }
    sg.n = 0;
    sg.overflow = false;
    return n;
}
