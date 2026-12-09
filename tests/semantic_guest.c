/* Consumer-visible extractor invariants: relocation preserves identity,
 * retained high slots are read, invalid extents fail rather than clamp, and
 * probing does not modify guest RAM or RNG. Runs on a fixed 2 MB RAM image. */
#include "wipe/semantic.h"
#include "wipe/semantic_guest.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t sample[SEM_FRAME_BYTES_MAX];
static size_t sample_size;

typedef struct {
    SemStatus status;
    unsigned arity;
    const uint8_t *values;
} Value;

typedef struct {
    uint8_t *ram;
    uint32_t ram_size;
    uint32_t field;
    uint32_t rand_state, rand_draws;
} Guest;

static uint32_t rand_state(void *context) { return ((const Guest *)context)->rand_state; }
static uint32_t rand_draws(void *context) { return ((const Guest *)context)->rand_draws; }

static Guest *guest_new(void)
{
    Guest *g = calloc(1, sizeof *g);
    assert(g);
    g->ram_size = 2u << 20;
    g->ram = calloc(1, g->ram_size);
    assert(g->ram);
    semantic_guest_use(&(SemGuestSource){
        .ram = g->ram, .ram_size = g->ram_size,
        .bios_rand_state = rand_state, .bios_rand_draws = rand_draws, .context = g,
    });
    return g;
}

static void guest_free(Guest *g)
{
    free(g->ram);
    free(g);
}

static void store(Guest *g, uint32_t address, uint32_t value)
{
    assert(address >= 0x80000000u && address - 0x80000000u <= g->ram_size - 4);
    sem_put32(g->ram + address - 0x80000000u, value);
}

static Value value(SemObs obs, unsigned entity)
{
    assert(sample_size >= SEM_HEADER_WORDS * 4 && sem_get32(sample) == SEM_MAGIC);
    size_t at = SEM_HEADER_WORDS * 4;
    unsigned items = sem_get32(sample + 20);
    for (unsigned i = 0; i < items; i++) {
        assert(at + 8 <= sample_size);
        uint32_t id = sem_get32(sample + at), kind = sem_get32(sample + at + 4);
        unsigned arity = kind >> 8;
        at += 8;
        assert(at + arity * 4 <= sample_size);
        if (id == ((uint32_t)obs | entity << 16))
            return (Value){ kind & 0xff, arity, sample + at };
        at += arity * 4;
    }
    assert(!"required item missing from extracted sample");
    abort();
}

static void equals(SemObs obs, unsigned entity, unsigned component, uint32_t expected)
{
    Value v = value(obs, entity);
    assert(v.status == SEM_OK && component < v.arity);
    assert(sem_get32(v.values + component * 4) == expected);
}

static void capture(Guest *g, uint32_t pc)
{
    uint8_t *before = malloc(g->ram_size);
    assert(before);
    memcpy(before, g->ram, g->ram_size);
    const uint32_t state = g->rand_state, draws = g->rand_draws;
    semantic_guest_probe(pc, g->field);
    sample_size = semantic_guest_take(sample, sizeof sample);
    assert(!sample_size || (sample_size > 4 && sem_get32(sample) != SEM_OVERFLOW));
    assert(!memcmp(before, g->ram, g->ram_size));
    assert(g->rand_state == state && g->rand_draws == draws);
    free(before);
}

static void relocated(uint32_t base)
{
    Guest *g = guest_new();
    store(g, SEM_GUEST_RACER_COUNT, 1);
    uint32_t racer = SEM_GUEST_RACERS;
    store(g, racer + 0x368, base);
    store(g, base, base + 0x100);
    store(g, base + 0x100 + 0x44, base + 0x200);
    store(g, racer + 0x36c, base + 0x200);
    store(g, base + 0x100 + 0x4c, 0x654321);
    store(g, base + 0x200 + 0x4c, 0xabcdef);
    store(g, racer + 0x4c, base + 0x300);
    store(g, base + 0x300, 6);
    store(g, base + 0x304 + 6 * 72 + 0x30, 0x123456);
    store(g, racer + 0xe4, base + 0x600);
    store(g, base + 0x600, 10u | 20u << 16);

    store(g, 0x80187ce8u, 17);
    store(g, 0x8018811cu, base + 0x1000);
    store(g, base + 0x1000 + 16 * 0xcc + 0xbc, base + 0x2000);
    store(g, base + 0x2000, base + 0xa000);
    store(g, 0x80188224u + 2 * 4, base + 0xa000);
    store(g, 0x80188224u + 5 * 4, base + 0xa000); /* Model aliases keep the first slot. */
    store(g, base + 0x1000 + 16 * 0xcc + 0x18, base + 0x3000 + 2 * 0x40);
    store(g, base + 0x1000 + 16 * 0xcc + 0x1c, base + 0x4000 + 3 * 0x18);
    store(g, SEM_GUEST_CIRCUIT, base + 0x5000);
    store(g, base + 0x5004, 4);
    store(g, base + 0x5008, 3);
    store(g, base + 0x5010, base + 0x4000);
    store(g, base + 0x5014, base + 0x3000);
    store(g, 0x80194b98u + 639 * 16 + 12, 0x76543210);
    store(g, SEM_GUEST_ROUTE_COUNT, 3);
    store(g, 0x80194b98u + 2 * 16 + 12, 0x10203040);
    store(g, 0x801e1b1cu, base + 0x6000);
    store(g, base + 0x6000 + 127 * 48 + 0x14, 0xabcdef12);
    store(g, base + 0x6000 + 127 * 48 + 0x2c, 1); /* the record's own live gate */
    store(g, 0x801e21f4u, 64);
    store(g, 0x801e21f4u + 0x14, 4);
    store(g, 0x801e21f4u + 0x1c + 3 * 4, base + 0x8000);
    store(g, base + 0x8000 + 63 * 24, 0x5678);
    store(g, 0x801e1b20u, base + 0x9000);
    store(g, base + 0x9000 + 0x28, 0xdeadbeef); /* unconstructed inactive pointer */
    store(g, 0x80176280u, 1);
    store(g, 0x801e1f10u, base + 0xc000);
    store(g, base + 0xc000 + 2 * 48 + 0x2c, 1); /* pair gate */
    store(g, base + 0xc000 + 3 * 48, 0x12345678); /* read despite its clear gate */
    store(g, base + 0xc000 + 62 * 48 + 0x2c, 1); /* unreachable allocated pair */
    store(g, SEM_GUEST_WEAPONS, base + 0xb000);
    store(g, base + 0xb000 + 29 * SEM_GUEST_WEAPON_BYTES + 0x44, (uint32_t)-177);
    store(g, base + 0xb000 + 29 * SEM_GUEST_WEAPON_BYTES + 0x48, 0x87654321u);
    store(g, base + 0xb000 + 29 * SEM_GUEST_WEAPON_BYTES + 0x54, 0xe57a310du);
    store(g, base + 0xb000 + 29 * SEM_GUEST_WEAPON_BYTES + 0x58, 0x8015bc98u);
    store(g, base + 0xb000 + 29 * SEM_GUEST_WEAPON_BYTES + 0x5c, 0x801599c4u);
    store(g, 0x80175e68u, 0xd4c3b2a1u);
    store(g, 0x80175e6cu, 0x6655e544u);
    store(g, 0x80175e70u, 0x992817f6u);
    store(g, 0x80175e78u, 0xccbbaa13u);
    store(g, 0x80188114u, 0x12345678u); /* The retail layout includes the omitted category. */
    store(g, 0x80188118u, 7);
    store(g, 0x801883a4u, 9);

    capture(g, SEM_PC_SESSION_ENTER);
    /* Session entry and exit only pair sessions; every row is in the race (registry 34). */
    assert(sem_get32(sample + 20) == 0);
    capture(g, SEM_PC_START_SETUP);
    assert(sample_size == 0);
    capture(g, SEM_PC_START);
    equals(SEM_PROFILE_RECORD_TIME, 351, 0, 0);
    equals(SEM_RACER_CAMERA_REF, 0, 0, SEM_OWNER_CAMERA * SEM_ENTITY_MAX);
    equals(SEM_RACER_TRANSFORM_REF, 0, 0, SEM_OWNER_CAMERA_MATRIX * SEM_ENTITY_MAX);
    equals(SEM_CAMERA_OBJECT_TAIL, 0, 1, 0x654321);
    equals(SEM_CAMERA_TRANSFORM_TAIL, 0, 1, 0xabcdef);
    equals(SEM_RESET_A_INDEX, 0, 0, 6);
    equals(SEM_RESET_A_CENTER, 6, 0, 0x123456);
    equals(SEM_DRAWENV_A_CLIP, 0, 0, 10);
    equals(SEM_DRAWENV_A_CLIP, 0, 1, 20);
    equals(SEM_BIRD_STATE_REF, 16, 0, SEM_OWNER_BIRD_STATE * SEM_ENTITY_MAX + 16);
    equals(SEM_BIRD_STATE_VALUE, 16, 0, 3);
    equals(SEM_BIRD_SECTION, 16, 0, 2);
    equals(SEM_BIRD_FACE, 16, 0, 3);
    equals(SEM_WEAPON_LAUNCH_HEADING, 29, 2, (uint32_t)-177);
    equals(SEM_WEAPON_UNKNOWN_48, 29, 0, 0x87654321u);
    equals(SEM_WEAPON_TYPE, 29, 0, 13);
    equals(SEM_WEAPON_UNKNOWN_55, 29, 0, 0x31);
    equals(SEM_WEAPON_UNKNOWN_55, 29, 1, 0x7a);
    equals(SEM_WEAPON_UNKNOWN_55, 29, 2, 0xe5);
    equals(SEM_WEAPON_CALLBACK, 29, 0, 0x8015bc90u);
    equals(SEM_WEAPON_NOTIFY, 29, 0, 0x8015b188u);
    equals(SEM_RACE_ROUTE_COUNT, 0, 0, 3);
    equals(SEM_LAP_SLOT_POINT, 2, 2, 0x10203040);
    assert(value(SEM_LAP_SLOT_POINT, 3).status == SEM_ABSENT);
    assert(value(SEM_LAP_SLOT_POINT, 639).status == SEM_ABSENT);
    equals(SEM_DEBRIS_VELOCITY, 127, 1, 0xabcdef12);
    /* A clear gate byte means the original never reads the record: absent, not residue. */
    assert(value(SEM_DEBRIS_VELOCITY, 126).status == SEM_ABSENT);
    equals(SEM_BACKDROP_SPRITE_POSITION, 255, 0, 0x5678);
    equals(SEM_SOUND_ENABLED, 0, 0, 0xa1);
    equals(SEM_SOUND_REVERB_RESERVED, 0, 0, 0xb2);
    equals(SEM_SOUND_REVERB_ACTIVE, 0, 0, 0xc3);
    equals(SEM_SOUND_VOICE_CALLBACKS, 0, 0, 0xd4);
    equals(SEM_SOUND_READY, 0, 0, 0xe5);
    equals(SEM_SOUND_CD_VOLUME, 0, 0, 0xf6);
    equals(SEM_SOUND_MASTER_VOLUME, 0, 0, 0x17);
    equals(SEM_SOUND_MASTER_VOLUME, 0, 1, 0x28);
    equals(SEM_SOUND_VOICE_CURSOR, 0, 0, 0x13);
    equals(SEM_SOUND_RETAINED_6C, 0, 0, 0x44);
    equals(SEM_SOUND_RETAINED_6E, 0, 0, 0x55);
    equals(SEM_SOUND_RETAINED_6E, 0, 1, 0x66);
    equals(SEM_SOUND_RETAINED_73, 0, 0, 0x99);
    equals(SEM_SOUND_CURSOR_RETAINED, 0, 0, 0xaa);
    equals(SEM_SOUND_CURSOR_RETAINED, 0, 1, 0xbb);
    equals(SEM_SOUND_CURSOR_RETAINED, 0, 2, 0xcc);
    equals(SEM_BIRD_UNUSED_COUNT, 0, 0, 0x12345678);
    equals(SEM_BIRD_GULL_COUNT, 0, 0, 7);
    equals(SEM_BIRD_BBIRD_COUNT, 0, 0, 9);
    assert(value(SEM_TRAIL_POSITION, 0).status == SEM_ABSENT);
    assert(value(SEM_TRAIL_POSITION, 1).status == SEM_ABSENT);
    equals(SEM_TRAIL_POSITION, 3, 0, 0x12345678);
    assert(value(SEM_TRAIL_POSITION, 62).status == SEM_ABSENT);
    assert(value(SEM_TRAIL_POSITION, 63).status == SEM_ABSENT);
    assert(value(SEM_RESET_A_CENTER, 7).status == SEM_ABSENT);
    assert(value(SEM_PARTICLE_SECTION, 0).status == SEM_ABSENT);
    store(g, base + 0x9000 + 0x44, 1);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_PARTICLE_SECTION, 0).status == SEM_INVALID);
    store(g, base + 0x9000 + 0x28, base + 0x3000 + 2 * 0x40);
    capture(g, SEM_PC_UPDATE);
    equals(SEM_PARTICLE_SECTION, 0, 0, 2);

    /* A small track hides no live entry; the largest track still exposes 639.
     * Bad/negative counts and a missing circuit fail closed, never clamp. */
    store(g, base + 0x5008, 640);
    store(g, SEM_GUEST_ROUTE_COUNT, 640);
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LAP_SLOT_POINT, 639, 2, 0x76543210);
    store(g, SEM_GUEST_ROUTE_COUNT, 641);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    assert(value(SEM_LAP_SLOT_POINT, 639).status == SEM_INVALID);
    store(g, SEM_GUEST_ROUTE_COUNT, UINT32_MAX);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    store(g, base + 0x5008, 3);
    store(g, SEM_GUEST_ROUTE_COUNT, 4);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    store(g, base + 0x5008, UINT32_MAX);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    store(g, base + 0x5008, 3);
    store(g, SEM_GUEST_ROUTE_COUNT, 3);
    store(g, SEM_GUEST_CIRCUIT, 0);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    store(g, SEM_GUEST_CIRCUIT, base + 0x5000);
    store(g, SEM_GUEST_ROUTE_COUNT, 0);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_LAP_SLOT_POINT, 0).status == SEM_ABSENT);
    store(g, SEM_GUEST_ROUTE_COUNT, 3);
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LAP_SLOT_POINT, 2, 2, 0x10203040);
    assert(value(SEM_LAP_SLOT_POINT, 639).status == SEM_ABSENT);

    /* Aligned but one-past array references and malformed extents are invalid. */
    store(g, base + 0x1000 + 16 * 0xcc + 0x18, base + 0x3000 + 3 * 0x40);
    store(g, base + 0x1000 + 16 * 0xcc + 0x1c, base + 0x4000 + 1);
    store(g, 0x801e21f4u + 0x14, 5);
    store(g, 0x801e1b20u, 0x801ffff0u);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_BIRD_SECTION, 16).status == SEM_INVALID);
    assert(value(SEM_BIRD_FACE, 16).status == SEM_INVALID);
    assert(value(SEM_BACKDROP_SPRITE_POSITION, 255).status == SEM_INVALID);
    assert(value(SEM_PARTICLE_POSITION, 30).status == SEM_INVALID);

    /* Null, present and invalid remain distinct; shrinking the live count must
     * not leak stale rows resolved by the previous probe. */
    store(g, 0x80187ce8u, 0);
    store(g, SEM_GUEST_RACER_COUNT, 0);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_BIRD_STATE_VALUE, 16).status == SEM_ABSENT);
    assert(value(SEM_RESET_A_CENTER, 6).status == SEM_ABSENT);
    store(g, 0x80187ce8u, 18);
    capture(g, SEM_PC_UPDATE);
    assert(value(SEM_BIRD_POSITION, 16).status == SEM_INVALID);
    store(g, 0x80188a10u + 351 * 20 + 12, 98765);
    capture(g, SEM_PC_UPDATE);
    equals(SEM_PROFILE_RECORD_TIME, 351, 0, 98765);
    capture(g, SEM_PC_SESSION_EXIT);
    assert(sem_get32(sample + 20) == 0);
    guest_free(g);
}

static void race_origin(void)
{
    Guest *g = guest_new();
    g->field = 100;
    g->rand_state = 123;
    g->rand_draws = 10;
    capture(g, SEM_PC_SESSION_ENTER);
    g->field = 140;
    capture(g, SEM_PC_START_SETUP); /* per-start setup, not racing */
    assert(sample_size == 0);
    g->field = 275;
    capture(g, SEM_PC_START);
    assert(sem_get32(sample + 4) == SEM_AT_START);
    assert(sem_get32(sample + 12) == 0);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 0);
    equals(SEM_LIFECYCLE_FIELD_SESSION, 0, 0, 175);
    equals(SEM_RNG_BIOS_STATE, 0, 0, 123);
    equals(SEM_RNG_SESSION_DRAWS, 0, 0, 0);
    equals(SEM_RNG_SESSION_DRAWS, 0, 1, 0);
    g->rand_state = 456;
    g->rand_draws = 12;
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 0);
    equals(SEM_RNG_BIOS_STATE, 0, 0, 456);
    equals(SEM_RNG_SESSION_DRAWS, 0, 0, 2);
    equals(SEM_RNG_SESSION_DRAWS, 0, 1, 456);
    g->field = 277;
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 2);
    g->field = 279;
    capture(g, SEM_PC_START); /* the inner loop can revisit this PC */
    assert(sample_size == 0);
    g->field = 281;
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 6);
    assert(sem_get32(sample + 12) == 0 && sem_get32(sample + 16) == 2);

    /* A restart's setup may take arbitrarily long. Its first update gets a
     * new zero once, without hiding elapsed fields in the preceding race. */
    g->field = 400;
    capture(g, SEM_PC_START_SETUP);
    assert(sample_size == 0);
    g->field = 430;
    capture(g, SEM_PC_START);
    assert(sem_get32(sample + 12) == 1);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 0);
    g->field = 432;
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 2);
    assert(sem_get32(sample + 16) == 0);

    g->field = UINT32_MAX - 2;
    capture(g, SEM_PC_START_SETUP);
    g->field = UINT32_MAX - 1;
    capture(g, SEM_PC_START);
    g->field = 1;
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 3);
    g->field = 10;
    capture(g, SEM_PC_SESSION_ENTER);
    g->field = 20;
    capture(g, SEM_PC_START_SETUP);
    assert(sample_size == 0);
    capture(g, SEM_PC_START);
    assert(sem_get32(sample + 12) == 0);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 0);
    g->field = 23;
    capture(g, SEM_PC_UPDATE);
    equals(SEM_LIFECYCLE_FIELD_START, 0, 0, 3);
    guest_free(g);
}

int main(void)
{
    race_origin();
    relocated(0x80020000u);
    relocated(0x80040000u);
    puts("semantic guest: canonical relocation, pool boundaries, malformed extents, absence transitions and read-only probes passed");
    return 0;
}
