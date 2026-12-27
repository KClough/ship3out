/* Original EXE execution versus real native pool owners. Reference calls do
 * not register native replacements or HAL hooks. Pointer identities are
 * semantic Section indices; padding introduced by host alignment is not RAM. */
#include "effects.h"
#include "heap.h"
#include "callback.h"
#include "race_rules.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void *temp, *main_heap;
static ShipParticleStorage storage;
static uint32_t random_state;
enum { SECTION_COUNT = 64 };
static ShipEventStorage *ring;
static ParticlePoolRecord *pool;
static Section *sections;
static unsigned captures, operations;
static void word(FILE *out, uint32_t value)
{
    uint8_t bytes[4] = {value, value >> 8, value >> 16, value >> 24};
    assert(fwrite(bytes, sizeof bytes, 1, out) == 1);
}
static unsigned section_index(const Section *section)
{
    if (!section) return 0;
    for (unsigned i = 0; i < SECTION_COUNT; ++i) {
        if (section == &sections[i]) return i + 1;
    }
    fprintf(stderr, "capture %u operation %u: unknown Section %p\n", captures, operations, (const void *)section);
    assert(!"unrecognized Section identity");
    return 0;
}
static void emit_pool(FILE *out)
{
    word(out, storage.free_count);
    for (unsigned i = 0; i < 31; ++i) word(out, storage.free_indices[i]);
    word(out, random_state);
    for (unsigned i = 0; i < 32; ++i) {
        const ParticleRecord *record = &pool[i].body;
        word(out, pool[i].slot_prefix);
        /* All original scalar bytes, including the two-byte velocity gap.
         * The sole guest address is represented by its actual owner identity. */
        assert(fwrite(record, offsetof(ParticleRecord, src_word) + 4, 1, out) == 1);
        word(out, section_index(record->section));
        const uint8_t *tail = (const uint8_t *)record + offsetof(ParticleRecord, progress);
        size_t length = offsetof(ParticleRecord, tail_pad_2) + 4
                      - offsetof(ParticleRecord, progress);
        assert(fwrite(tail, length, 1, out) == 1);
    }
    ++captures;
}
static void emit_ring(FILE *out)
{
    word(out, ring->index);
    assert(fwrite(ring->records, sizeof *ring->records * 256, 1, out) == 1);
    ++captures;
}
static void reset_heap(unsigned pattern)
{
    memset(temp, pattern, 0x20000);
    memset(main_heap, pattern, 0x20000);
    ship_heap_init(temp, 0x20000, main_heap, 0x20000);
}
static void ring_cases(FILE *out)
{
    static const unsigned patterns[] = {0, 0x5b, 0xff};
    for (unsigned p = 0; p < sizeof patterns / sizeof *patterns; ++p) {
        reset_heap(patterns[p]);
        ring = ship_effect_event_init(ship_temp_heap);
#if UINTPTR_MAX > UINT32_MAX
        assert((uintptr_t)ring > UINT32_MAX);
#endif
        assert(ring && ring->index == 0);
        for (unsigned i = 0; i < 255; ++i) assert(!ring->records[i].active);
        assert(ring->records[255].active == patterns[p]);
        emit_ring(out);
        ++operations;
        for (unsigned i = 0; i < 514; ++i) {
            VECTOR vectors[3] = {
                {(int32_t)(0x80000000u + i), (int32_t)(0x7fffffffu - i), -1, 0x6b6b},
                {(int32_t)(0xffff8000u + i), (int32_t)(0x1234ffffu - i), 0x56780001, 0x7777},
                {0x12348000, (int32_t)(0xffff7fffu + i), (int32_t)(0xffff0000u + i), 0x5555}
            };
            uint32_t color = 0xa5123456u ^ i;
            ship_effect_event_spawn(ring, i, &vectors[0], &vectors[1], &vectors[2],
                                     color, 0x80000000u + i, (uint8_t)i);
            assert(ring->index == ((i + 1) & 255));
            emit_ring(out);
            ++operations;
        }
        /* Noncanonical initial indices still use wrapped uint32 addition. */
        ring->index = UINT32_MAX;
        /* Match the last retained input above; the wrap case changes only the index. */
        VECTOR position = {(int32_t)(0x80000000u + 513), (int32_t)(0x7fffffffu - 513), -1, 0};
        VECTOR velocity = {(int32_t)(0xffff8000u + 513), (int32_t)(0x1234ffffu - 513), 0x56780001, 0};
        VECTOR acceleration = {0x12348000, (int32_t)(0xffff7fffu + 513), (int32_t)(0xffff0000u + 513), 0};
        ship_effect_event_spawn(ring, UINT32_MAX, &position, &velocity, &acceleration,
                                 0xa5123456u ^ 513, 0, 255);
        assert(ring->index == 0);
        emit_ring(out);
        ++operations;
    }
}
static unsigned free_count(void)
{
    return storage.free_count;
}
static void rebuild(void)
{
    ship_effect_particle_rebuild(&storage);
    ++operations;
}
static void clear_active(void)
{
    ship_effect_particle_reset(&storage);
    ++operations;
}
static void spawn(unsigned id, unsigned owner)
{
    const VECTOR vectors[3] = {
        {INT32_MIN, INT32_MAX, -65537, 0x12345678},
        {0x12348000, -1, 0x56787fff, 0x77777777},
        {0x56780001, -65536, (int32_t)0xffff8000u, 0x55555555}
    };
    ship_effect_particle_spawn(&storage, &random_state, (uint8_t)id,
                                &vectors[0], &vectors[1], &vectors[2], 0xa57f30ff,
                                UINT32_MAX, 0x80000001, 0xffff7fff, 0xffff8001,
                                owner ? &sections[owner - 1] : NULL);
    ++operations;
}
static void particle_cases(FILE *out)
{
    static const uint32_t seeds[] = {0, 1, 0x80000000, 0x12345678, UINT32_MAX};
    for (unsigned pattern = 0; pattern < 66; ++pattern)
        for (unsigned seed = 0; seed < sizeof seeds / sizeof *seeds; ++seed) {
            memset(pool, 0x6b, 32 * sizeof *pool);
            for (unsigned i = 0; i < 32; ++i) {
                pool[i].body.section = NULL;
                if (i == 31) continue; /* sentinel is outside every retail scan */
                uint8_t active = pattern == 0 ? 0 : pattern == 1 ? 1
                    : pattern == 2 ? (i & 1) : pattern == 3 ? 255 * (i & 1)
                    : pattern < 35 ? (i == pattern - 4 ? 0 : 2)
                    : (i == pattern - 35 ? 255 : 0);
                pool[i].body.active = active;
            }
            storage.records = pool;
            storage.free_count = 17;
            for (unsigned i = 0; i < 31; ++i) storage.free_indices[i] = 0x12340000 + i;
            random_state = seeds[seed];
            rebuild();
            emit_pool(out);
            unsigned available = free_count();
            for (unsigned n = 0; n < available + 2; ++n) {
                spawn(n == 0 ? 255 : n % 5, n % 4);
                emit_pool(out);
            }
            /* Reset must not rebuild the exhausted list or alter RNG/owners. */
            clear_active();
            emit_pool(out);
            spawn(1, 2);
            emit_pool(out);
            rebuild();
            emit_pool(out);
            assert(free_count() == 31);
            spawn(2, 3);
            assert(free_count() == 30 && pool[30].body.active == 1);
            emit_pool(out);
            /* Reset with a nonempty list preserves its count and stale entries. */
            clear_active();
            emit_pool(out);
        }
}
static void update_particles(void)
{
    ship_effect_particle_update(&storage);
    ++operations;
}
static void sequence_cases(FILE *out)
{
    static const uint8_t ids[] = {0, 3, 4, 255};
    VECTOR position = {INT32_MIN, INT32_MAX, -65537, 0x55555555};
    for (unsigned long_sequence = 0; long_sequence < 2; ++long_sequence)
        for (unsigned kind = 0; kind < sizeof ids / sizeof *ids; ++kind)
            for (unsigned pattern = 0; pattern < 33; ++pattern) {
                memset(pool, 0x5b, 32 * sizeof *pool);
                for (unsigned i = 0; i < 32; ++i) {
                    pool[i].body.section = NULL;
                    pool[i].body.active = pattern == 0 || (pattern >= 2 && i == pattern - 2)
                                          ? 0 : 255;
                }
                storage.records = pool;
                random_state = 0x9432abcd;
                storage.free_count = 0;
                for (unsigned i = 0; i < 31; ++i) storage.free_indices[i] = 0xa5120000 + i;
                rebuild();
                emit_pool(out);
                unsigned available = free_count();
                for (unsigned n = 0; n < available + 1; ++n) {
                    ship_effect_particle_sequence(&storage, ids[kind], &position,
                                                   0xa57f30ff, 0x80000001, 0xffff7fff,
                                                   n % 4 ? &sections[n % 4 - 1] : NULL,
                                                   long_sequence);
                    ++operations;
                    emit_pool(out);
                }
                if ((ids[kind] == 3 || ids[kind] == 4) && (pattern == 2 || pattern == 32))
                    for (unsigned tick = 0; tick < 17; ++tick) {
                        update_particles();
                        emit_pool(out);
                    }
            }
}
static void particle_update_cases(FILE *out)
{
    static const uint16_t halves[] = {0, 1, 0x7fff, 0x8000, 0xffff};
    static const uint32_t progress[] = {0, 4095, 4096, 0x7fffffff, 0x80000000, 0xffffffff};
    static const uint32_t rates[] = {0, 1, 4096, 0x80000000, 0xffffffff};
    static const uint32_t counts[] = {0, 1, 2, 7, 15, 0xffffffff};
    for (unsigned variant = 0; variant < 16; ++variant) {
        memset(pool, 0x6b, 32 * sizeof *pool);
        for (unsigned i = 0; i < 32; ++i) {
            ParticleRecord *r = &pool[i].body;
            r->section = NULL;
            r->active = (uint8_t[]){0, 1, 2, 255}[(i + variant) % 4];
            r->id = (uint8_t[]){0, 1, 2, 3, 4, 5, 255}[(i + variant) % 7];
            r->kind = counts[(i + variant) % 6];
            r->progress = progress[(i + variant * 3) % 6];
            r->progress_rate = rates[(i + variant) % 5];
            r->data0 = 0x80000000u + i;
            r->data1 = 0x7fffffffu - i;
            r->data2 = 0xffffffffu - i;
            r->velocity_x = halves[(i + variant) % 5];
            r->velocity_y = halves[(i + variant + 1) % 5];
            r->velocity_z = halves[(i + variant + 2) % 5];
            r->acceleration_x = halves[(i + variant * 2) % 5];
            r->acceleration_y = halves[(i + variant * 2 + 1) % 5];
            r->acceleration_z = halves[(i + variant * 2 + 2) % 5];
            r->stack_arg0 = 0x80000001;
            r->stack_arg1 = 0xffffffff;
        }
        storage.records = pool;
        storage.free_count = 17;
        random_state = 0x9432abcd;
        for (unsigned i = 0; i < 31; ++i) storage.free_indices[i] = 0x6b6b0000 + i;
        for (unsigned tick = 0; tick < 4; ++tick) {
            update_particles();
            emit_pool(out);
        }
    }
}
static void event_update_cases(FILE *out)
{
    static const uint16_t halves[] = {0, 1, 0x7fff, 0x8000, 0xffff};
    static const uint32_t progress[] = {0, 4095, 4096, 0x7fffffff, 0x80000000, 0xffffffff};
    static const uint32_t rates[] = {0, 1, 4096, 0x80000000, 0xffffffff};
    static const uint32_t seeds[] = {0, 1, 0x80000000, 0x12345678, 0xffffffff};
    for (unsigned variant = 0; variant < 16; ++variant)
        for (unsigned seed = 0; seed < sizeof seeds / sizeof *seeds; ++seed) {
            ring->index = 0x12345678;
            for (unsigned i = 0; i < 256; ++i) {
                EventRec48 *r = &ring->records[i];
                memset(r, 0x5b, sizeof *r);
                r->active = (uint8_t[]){0, 1, 2, 255}[(i / 8 + variant) % 4];
                r->id = (uint8_t[]){0, 1, 2, 3, 4, 5, 6, 255}[(i + variant) % 8];
                r->pad_2c = (uint8_t[]){0, 2, 255}[(i + variant) % 3];
                r->word_24 = progress[(i + variant * 3) % 6];
                r->stack_arg1 = rates[(i + variant) % 5];
                for (unsigned axis = 0; axis < 3; ++axis) {
                    r->data[axis] = (axis == 0 ? 0x80000000u : axis == 1 ? 0x7fffffffu : 0xffffffffu) + i;
                    r->h_a[axis] = halves[(i + variant + axis) % 5];
                    r->h_b[axis] = halves[(i + variant * 2 + axis) % 5];
                }
            }
            ship_effect_event_reindex(ring);
            random_state = seeds[seed];
            for (unsigned tick = 0; tick < 4; ++tick) {
                ship_effect_event_update(ring, &random_state);
                word(out, random_state);
                ++operations;
                emit_ring(out);
            }
        }
}
static Section *section_link(unsigned i)
{
    return &sections[i];
}
static void section_cases(FILE *out)
{
    static const int32_t modes[] = {0, 1, 2};
    static const VECTOR positions[] = {
        {0, 0, 0, 0}, {1024, -512, 4096, 1}, {-8192, 12345, -1024, -1},
        {INT32_MIN, INT32_MAX, -1, 0x55555555}, {INT32_MAX, INT32_MIN, 1, 0},
        {0x40000000, -0x40000000, 0x12345678, 0}, {31, -17, 15, 0}, {0, 0, 16384, 0}
    };
    static const unsigned starts[] = {0, 7, 16, 31};
    for (unsigned variant = 0; variant < 16; ++variant) {
        memset(sections, 0, SECTION_COUNT * sizeof *sections);
        for (unsigned i = 0; i < SECTION_COUNT; ++i) {
            unsigned base = i & ~31u, offset = i & 31;
            sections[i].next = section_link(base + ((offset + 1) & 31));
            sections[i].prev = section_link(base + ((offset + 31) & 31));
            sections[i].flags = i < 32 ? (variant & 1 ? 16 : 0)
                                      : (variant & 2 ? 4 : 0) | (variant & 4 ? 8 : 0);
            if (variant != 0) {
                sections[i].pos[0] = (int32_t)((uint32_t)i * 997 - 8000);
                sections[i].pos[1] = (int32_t)((uint32_t)i * 191 - 4096);
                sections[i].pos[2] = (int32_t)((uint32_t)i * 2048 - 32768);
                if (variant & 8) {
                    sections[i].pos[0] = (int32_t)(0x80000000u + i * 1000003u);
                    sections[i].pos[1] = (int32_t)(0x7fffffffu - i * 999983u);
                    sections[i].pos[2] = (int32_t)(i * 0x01020304u);
                }
            }
        }
        if (variant) {
            sections[2].branch = section_link(32);
            sections[10].branch = section_link(40);
            sections[28].branch = section_link(55);
        }
        Section before[SECTION_COUNT];
        memcpy(before, sections, sizeof before);
        for (unsigned mode = 0; mode < sizeof modes / sizeof *modes; ++mode)
            for (unsigned start = 0; start < sizeof starts / sizeof *starts; ++start)
                for (unsigned query = 0; query < sizeof positions / sizeof *positions; ++query) {
                    Section *result = ship_effect_walk_section(&sections[starts[start]],
                                                                positions[query], modes[mode]);
                    word(out, section_index(result));
                    assert(memcmp(before, sections, sizeof before) == 0);
                    ++operations;
                    ++captures;
                }
    }
}
/* Particle burst 80140e70: free lists of every size including exhausted,
 * five RNG seeds and all Section owners. Retail's fourth colour byte is an
 * unwritten stack byte that every particle consumer discards (the fade's
 * code byte is overwritten by setcode); captures clear it on both sides. */
static void burst_cases(FILE *out)
{
    static const uint32_t seeds[] = {1, 0x80000000, 0x12345678, UINT32_MAX, 0x9432abcd};
    for (unsigned seed = 0; seed < sizeof seeds / sizeof *seeds; ++seed)
        for (unsigned pattern = 0; pattern < 6; ++pattern) {
            memset(pool, 0x3c, 32 * sizeof *pool);
            for (unsigned i = 0; i < 32; ++i) {
                pool[i].body.section = NULL;
                pool[i].body.active = pattern == 0 ? 0 : pattern == 1 ? 255
                    : pattern == 2 ? (i == 7 ? 0 : 1) : pattern == 3 ? (i == 4 || i == 20 ? 0 : 2)
                    : pattern == 4 ? (i < 28 ? 1 : 0) : (i % 3 ? 1 : 0);
            }
            storage.records = pool;
            storage.free_count = 0;
            random_state = seeds[seed];
            rebuild();
            emit_pool(out);
            for (unsigned n = 0; n < 6; ++n) {
                VECTOR position = {(int32_t)(0x7ffffff0u + n * 977u), (int32_t)(0x80000010u - n * 31u),
                                   -(int32_t)n, 0x5a5a5a5a};
                const unsigned owner = (n + pattern) % 4;
                ship_effect_particle_burst(&storage, &random_state, &position,
                                           owner ? &sections[owner - 1] : NULL);
                ++operations;
                for (unsigned i = 0; i < 32; ++i) pool[i].body.src_word &= 0x00ffffffu;
                emit_pool(out);
            }
        }
}
/* 800f8278: records in states -1/-2 burst at their position and go idle. */
static void record_burst_cases(FILE *out)
{
    static CallbackRecord records[15];
    static const int16_t states[] = {-1, -2, 0, 1, -3, 2};
    for (unsigned n = 0; n < 24; ++n) {
        memset(pool, 0x3c, 32 * sizeof *pool);
        for (unsigned i = 0; i < 32; ++i) {
            pool[i].body.section = NULL;
            pool[i].body.active = (i + n) % 5 ? 1 : 0;
        }
        storage.records = pool;
        storage.free_count = 0;
        random_state = 0x12345678u * (n + 1);
        rebuild();
        memset(records, 0x5a, 15 * sizeof *records);
        for (unsigned i = 0; i < 15; ++i) {
            CallbackRecord *record = &records[i];
            const unsigned owner = (i + n) % 4;
            record->active = states[(i * 7 + n) % 6];
            record->section = owner ? &sections[owner - 1] : NULL;
            record->x = (int32_t)(0x7ffffff0u + i * 977u + n);
            record->y = (int32_t)(0x80000010u - i * 31u);
            record->z = -(int32_t)(i * n);
            record->pos_pad = 0x5a5a5a5a;
        }
        ship_weapon_record_bursts(records, &storage, &random_state, NULL);
        ++operations;
        for (unsigned i = 0; i < 32; ++i) pool[i].body.src_word &= 0x00ffffffu;
        emit_pool(out);
        for (unsigned i = 0; i < 15; ++i) {
            word(out, (uint16_t)records[i].active);
            word(out, section_index(records[i].section));
        }
    }
}
/* Both widths insert at the mask but skip that slot during updates.
 * Exercise sparse words across wrap, expiry, overwrite and both resizes. */
static void sparse_events(void)
{
    const VECTOR position = {0}, velocity = {.vx = 7};
    uint32_t random = 1;
    reset_heap(0x5b);
    ShipEventStorage *events = ship_effect_event_init(ship_temp_heap);
    for (unsigned width = 0; width < 2; ++width) {
        ship_effect_event_widen(events, width != 0);
        const unsigned mask = events->mask;
        events->index = mask - 2;
        for (unsigned n = 0; n < 3; ++n)
            ship_effect_event_spawn(events, 0, &position, &velocity, &position, 0, 2048, 1);
        ship_effect_event_update(events, &random);
        assert(events->records[mask - 1].data[0] == 7 && events->records[0].data[0] == 7);
        assert(events->records[mask].data[0] == 0 && events->records[mask].active);
        ship_effect_event_update(events, &random);
        assert(!events->records[mask - 1].active && !events->records[0].active);
        assert(ship_effect_event_next(events, 0) == mask);
    }
    events->index = 254;
    for (unsigned n = 0; n < 2; ++n)
        ship_effect_event_spawn(events, 0, &position, &velocity, &position, 0, 1, 1);
    ship_effect_event_widen(events, false);
    ship_effect_event_widen(events, true);
    ship_effect_event_update(events, &random);
    assert(!events->records[255].active && !events->records[256].active);
    assert(!events->records[255].data[0] && !events->records[256].data[0]);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    temp = malloc(0x20000);
    main_heap = malloc(0x20000);
    pool = calloc(32, sizeof *pool);
    sections = calloc(SECTION_COUNT, sizeof *sections);
    assert(temp && main_heap && pool && sections);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)pool > UINT32_MAX && (uintptr_t)sections > UINT32_MAX);
#endif
    ring_cases(out);
    particle_cases(out);
    sequence_cases(out);
    particle_update_cases(out);
    event_update_cases(out);
    section_cases(out);
    burst_cases(out);
    record_burst_cases(out);
    sparse_events();
    assert(fclose(out) == 0);
    free(sections);
    free(pool);
    free(main_heap);
    free(temp);
    printf("effect lifecycle: %u retail/native operations, %u canonical captures; full pool/ring owners, expiry/RNG ordering and read-only Section results\n",
           operations, captures);
    return 0;
}
