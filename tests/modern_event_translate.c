#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "event_translate.h"
#include "object_header.h"
typedef struct {
    EventScript script;
    ObjectHeader object;
    TransformObject transform;
    uint32_t record[4];
} Fixture;

static void word(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

static int32_t signed_word(uint32_t value)
{
    return value <= INT32_MAX ? (int32_t)value : -1 - (int32_t)(UINT32_MAX - value);
}

static void scenario(Fixture *fixture, FILE *output, const uint32_t record[4],
                     int32_t elapsed, uint8_t mirrored, const int32_t base[3],
                     unsigned alias)
{
    uint8_t packed[0x4c]; /* Retail transform, excluding the pointer at 0x44. */
    uint32_t result;
    EventScript *script = &fixture->script;
    ObjectHeader *object = &fixture->object;
    TransformObject *transform = &fixture->transform;
    uint8_t script_before[sizeof *script], object_before[sizeof *object];
    uint8_t transform_before[sizeof *transform];
    memset(script, 0xa5, sizeof *script);
    memset(object, 0x3c, sizeof *object);
    memset(transform, 0x5a, sizeof *transform);
    script->obj = object;
    object->transform = transform;
    for (unsigned i = 0; i < 3; ++i) script->base.t[i] = base[i];
    for (unsigned i = 0; i < 4; ++i) {
        fixture->record[i] = record[i];
        script->last[i] = signed_word(record[i]);
    }
    /* Corresponding signed/unsigned integer arrays may alias in C. This
     * shares input storage with script state without inventing object overlays. */
    const uint32_t *words = alias ? (const uint32_t *)script->last : fixture->record;
    memcpy(script_before, script, sizeof *script);
    memcpy(object_before, object, sizeof *object);
    memcpy(transform_before, transform, sizeof *transform);
    const ShipEventTranslateResult status = ship_event_translate(script, words, elapsed, mirrored);
    assert(status == (record[0] == 0 ? SHIP_EVENT_TRANSLATE_DIVISOR_ZERO : SHIP_EVENT_TRANSLATE_OK));
    result = status == SHIP_EVENT_TRANSLATE_OK ? 0 : 1;
    if (record[0] == 0) assert(memcmp(transform_before, transform, sizeof *transform) == 0);
    assert(memcmp(script_before, script, sizeof *script) == 0);
    assert(memcmp(object_before, object, sizeof *object) == 0);
    assert(memcmp(transform_before, transform, 0x14) == 0);
    assert(memcmp(transform_before + 0x20, (uint8_t *)transform + 0x20, sizeof *transform - 0x20) == 0);
    for (unsigned i = 0; i < 4; ++i) assert(words[i] == record[i]);
    memcpy(packed, transform, 0x44);
    word(packed + 0x14, (uint32_t)transform->local_tx);
    word(packed + 0x18, (uint32_t)transform->local_ty);
    word(packed + 0x1c, (uint32_t)transform->local_tz);
    word(packed + 0x44, (uint32_t)transform->unknown_48);
    word(packed + 0x48, (uint32_t)transform->unknown_4c);
    uint8_t status_bytes[4];
    word(status_bytes, result);
    assert(fwrite(status_bytes, sizeof status_bytes, 1, output) == 1);
    assert(fwrite(packed, sizeof packed, 1, output) == 1);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);
    Fixture *fixture = calloc(1, sizeof *fixture);
    assert(fixture);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)&fixture->script > UINT32_MAX);
    assert((uintptr_t)&fixture->object > UINT32_MAX);
    assert((uintptr_t)&fixture->transform > UINT32_MAX);
#endif
    /* Zero divisor must not even dereference the object chain. */
    uint32_t invalid_record[4] = {0, UINT32_MAX, 1, UINT32_C(0x80000000)};
    fixture->script.obj = NULL;
    assert(ship_event_translate(&fixture->script, invalid_record, INT32_MIN, 255)
           == SHIP_EVENT_TRANSLATE_DIVISOR_ZERO);
    static const uint32_t divisors[] = {0, 1, 2, 3, 0xffff, 0x10000, 0x7fffffff, 0x80000000u, 0xffffffffu};
    static const int32_t times[] = {INT32_MIN, -65537, -1, 0, 1, 2, 65537, INT32_MAX};
    static const uint8_t mirrors[] = {0, 1, 2, 255};
    static const int32_t bases[][3] = {
        {0, 0, 0}, {INT32_MIN, INT32_MAX, -1}, {INT32_MAX, INT32_MIN, 123456789}
    };
    static const uint32_t signs[] = {0, 1, UINT32_MAX};
    static const uint32_t edges[] = {
        0x80000000u, 0x7fffffffu, 0x40000000u, 0x80000001u,
        0xffff0001u, 0x00010001u, 0x55555555u, 0xaaaaaaaau, 0xffffffffu
    };
    unsigned scenarios = 0;
    for (unsigned vector = 0; vector < 27 + sizeof edges / sizeof *edges; ++vector)
        for (unsigned d = 0; d < sizeof divisors / sizeof *divisors; ++d)
            for (unsigned t = 0; t < sizeof times / sizeof *times; ++t)
                for (unsigned m = 0; m < sizeof mirrors / sizeof *mirrors; ++m)
                    for (unsigned b = 0; b < sizeof bases / sizeof *bases; ++b)
                        for (unsigned alias = 0; alias < 2; ++alias) {
                            uint32_t record[4] = {divisors[d], 0, 0, 0};
                            for (unsigned axis = 0, index = vector; axis < 3; ++axis) {
                                record[axis + 1] = vector < 27 ? signs[index % 3]
                                    : edges[(vector - 27 + axis * 3) % (sizeof edges / sizeof *edges)];
                                index /= 3;
                            }
                            scenario(fixture, output, record, times[t], mirrors[m], bases[b], alias);
                            ++scenarios;
                        }
    assert(fclose(output) == 0);
    free(fixture);
    printf("event translation: %u scenarios; sign/wrap/division, mirrored X, untouched state and zero-divisor failure captured\n", scenarios);
    return 0;
}
