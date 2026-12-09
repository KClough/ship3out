/* Compare native orientation output to the recorded retail capture.
 * Native capture calls the real converted archive. Output contains only
 * fixed-width scalar bytes, canonical matrix/transform fields, and the full
 * GTE register file. No dispatcher, scheduling, asset loader, pointer-width or
 * malformed-input claim is made. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "event_orient.h"
#include "object_header.h"

enum {
    MATRIX_ROTATION_BYTES = 18,
    GUEST_SCRIPT = 0x80050000,
    GUEST_OBJECT = 0x80050400,
    GUEST_TRANSFORM = 0x80050600,
    GUEST_RECORD = 0x80050800,
    GUEST_EVENT_SCRIPT_FLAGS = 0x801732b0
};

_Static_assert(sizeof(MATRIX) == 32, "scalar matrix layout");
_Static_assert(offsetof(MATRIX, m) == 0, "rotation halfwords precede translation");
_Static_assert(sizeof(((MATRIX *)0)->m) == MATRIX_ROTATION_BYTES,
               "three-by-three rotation halfwords");
_Static_assert(offsetof(ObjectHeader, transform) == sizeof(VariableRecordList),
               "object transform follows record list");

typedef struct {
    uint32_t span;
    uint32_t delta[3];
    int32_t elapsed;
    uint8_t mirrored;
    uint8_t base_pattern;
} Row;

typedef struct {
    EventScript script;
    ObjectHeader object;
    TransformObject transform;
    uint32_t record[4];
} Snapshot;

static const int16_t base_rotation[3][9] = {
    {0x1000, 0, 0, 0, 0x1000, 0, 0, 0, 0x1000},
    {0x0700, -0x0300, 0x0010, 0x0200, 0x0a00, -0x0040, -0x0010, 0x0030, 0x0d00},
    {INT16_MIN, INT16_MAX, -0x1000, 0x0800, -0x0800, 0x0001,
     0x0fff, -0x0fff, 0x1000}
};

static const int32_t base_translation[3][3] = {
    {0, 0, 0},
    {12345, -23456, 34567},
    {INT32_MIN, INT32_MAX, -1}
};

static void set_base(MATRIX *matrix, unsigned pattern)
{
    assert(pattern < 3);
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned column = 0; column < 3; ++column)
            matrix->m[row][column] = base_rotation[pattern][row * 3 + column];
    for (unsigned axis = 0; axis < 3; ++axis)
        matrix->t[axis] = base_translation[pattern][axis];
}

static void init_script(EventScript *script, void *object, unsigned base_pattern)
{
    memset(script, 0xa5, sizeof *script);
    script->flags = 0x6d;
    script->obj = object;
    set_base(&script->base, base_pattern);
}

static void init_object(ObjectHeader *object, TransformObject *transform)
{
    memset(object, 0x5b, sizeof *object);
    object->transform = transform;
    object->next = NULL;
}

static void init_transform(TransformObject *transform)
{
    memset(transform, 0x3c, sizeof *transform);
    transform->parent = NULL;
}

static void set_record(uint32_t record[4], const Row *row)
{
    record[0] = row->span;
    record[1] = row->delta[0];
    record[2] = row->delta[1];
    record[3] = row->delta[2];
}

static void snapshot_take(Snapshot *snapshot, const EventScript *script,
                          const ObjectHeader *object,
                          const TransformObject *transform,
                          const uint32_t record[4])
{
    memcpy(&snapshot->script, script, sizeof snapshot->script);
    memcpy(&snapshot->object, object, sizeof snapshot->object);
    memcpy(&snapshot->transform, transform, sizeof snapshot->transform);
    memcpy(snapshot->record, record, sizeof snapshot->record);
}

static void assert_outside(const void *before, const void *after, size_t total,
                           size_t begin, size_t end)
{
    const uint8_t *old = before;
    const uint8_t *now = after;
    for (size_t i = 0; i < begin && i < total; ++i)
        assert(now[i] == old[i]);
    for (size_t i = end; i < total; ++i)
        assert(now[i] == old[i]);
}

static void check_untouched(const Snapshot *before, const EventScript *script,
                            const ObjectHeader *object,
                            const TransformObject *transform,
                            const uint32_t record[4])
{
    const size_t rotation = offsetof(EventScript, matrix) + sizeof(MATRIX);
    assert_outside(&before->script, script, sizeof(EventScript),
                   rotation, rotation + MATRIX_ROTATION_BYTES);
    assert_outside(&before->transform, transform, sizeof(TransformObject),
                   0, MATRIX_ROTATION_BYTES);
    assert(memcmp(&before->object, object, sizeof(ObjectHeader)) == 0);
    assert(memcmp(before->record, record, sizeof before->record) == 0);
}

static void emit_u8(FILE *output, uint8_t value)
{
    assert(fwrite(&value, sizeof value, 1, output) == 1);
}

static void emit_u16(FILE *output, uint16_t value)
{
    uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
    assert(fwrite(bytes, sizeof bytes, 1, output) == 1);
}

static void emit_u32(FILE *output, uint32_t value)
{
    uint8_t bytes[4] = {
        (uint8_t)value, (uint8_t)(value >> 8),
        (uint8_t)(value >> 16), (uint8_t)(value >> 24)
    };
    assert(fwrite(bytes, sizeof bytes, 1, output) == 1);
}

static void emit_matrix(FILE *output, const MATRIX *matrix)
{
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned column = 0; column < 3; ++column)
            emit_u16(output, (uint16_t)matrix->m[row][column]);
    for (unsigned axis = 0; axis < 3; ++axis)
        emit_u32(output, (uint32_t)matrix->t[axis]);
}

static void emit_script_tail(FILE *output, const EventScript *script)
{
    emit_u8(output, script->flags);
    assert(fwrite(script->flags_pad, sizeof script->flags_pad, 1, output) == 1);
    /* Retail +0x68..+0x6f, retired in M: the 0xa5 init_script prepared. */
    for (unsigned i = 0; i < 8; ++i) emit_u8(output, 0xa5);
    emit_u32(output, (uint32_t)script->unknown_70);
    for (unsigned i = 0; i < 6; ++i) emit_u16(output, (uint16_t)script->active[i]);
    for (unsigned i = 0; i < 6; ++i) emit_u16(output, (uint16_t)script->pos[i]);
    assert(fwrite(script->counter, sizeof script->counter, 1, output) == 1);
    assert(fwrite(script->counter_pad, sizeof script->counter_pad, 1, output) == 1);
    for (unsigned i = 0; i < 6; ++i) emit_u32(output, (uint32_t)script->last[i]);
    assert(fwrite(script->pending, sizeof script->pending, 1, output) == 1);
    assert(fwrite(script->pending_pad, sizeof script->pending_pad, 1, output) == 1);
}

static void emit_transform(FILE *output, const TransformObject *transform)
{
    const int16_t rotation[9] = {
        transform->local_m00, transform->local_m01, transform->local_m02,
        transform->local_m10, transform->local_m11, transform->local_m12,
        transform->local_m20, transform->local_m21, transform->local_m22
    };
    for (unsigned i = 0; i < 9; ++i) emit_u16(output, (uint16_t)rotation[i]);
    assert(fwrite(transform->local_basis_pad, sizeof transform->local_basis_pad, 1,
                  output) == 1);
    emit_u32(output, (uint32_t)transform->local_tx);
    emit_u32(output, (uint32_t)transform->local_ty);
    emit_u32(output, (uint32_t)transform->local_tz);
    assert(fwrite(transform->cached_transform, sizeof transform->cached_transform, 1,
                  output) == 1);
    emit_u16(output, (uint16_t)transform->transform_dirty);
    assert(fwrite(transform->dirty_pad, sizeof transform->dirty_pad, 1,
                  output) == 1);
    emit_u32(output, (uint32_t)transform->unknown_48);
    emit_u32(output, (uint32_t)transform->unknown_4c);
}

static void init_gte(Gte *gte)
{
    gte_reset(gte);
    for (unsigned i = 0; i < 32; ++i) {
        gte_write_data(gte, i, UINT32_C(0x13579bdf) ^ (i * UINT32_C(0x01020304)));
        gte_write_ctrl(gte, i, UINT32_C(0x2468ace0) ^ (i * UINT32_C(0x04030201)));
    }
}

static void emit_gte(FILE *output, const Gte *gte)
{
    for (unsigned i = 0; i < 32; ++i) emit_u32(output, gte_read_data(gte, i));
    for (unsigned i = 0; i < 32; ++i) emit_u32(output, gte_read_ctrl(gte, i));
}


typedef struct {
    EventScript script;
    ObjectHeader object;
    TransformObject transform;
    uint32_t record[4];
    Gte gte;
} NativeFixture;

static NativeFixture *fixture;

static void scenario(FILE *output, unsigned index, const Row *row,
                     const int16_t angles[3])
{
    init_script(&fixture->script, &fixture->object, row->base_pattern);
    init_object(&fixture->object, &fixture->transform);
    init_transform(&fixture->transform);
    set_record(fixture->record, row);

    Snapshot before;
    snapshot_take(&before, &fixture->script, &fixture->object,
                  &fixture->transform, fixture->record);
    init_gte(&fixture->gte);
    const Gte gte_before = fixture->gte;
    ShipEventOrientResult result = SHIP_EVENT_ORIENT_OK;
    if (angles) {
        ship_event_rotate(&fixture->gte, &fixture->script.matrix[1],
                          angles[0], angles[1], angles[2]);
        assert(memcmp(&before.transform, &fixture->transform, sizeof before.transform) == 0);
    } else {
        result = ship_event_orient(&fixture->gte, &fixture->script, fixture->record,
                                   row->elapsed, row->mirrored);
    }
    assert(result == (row->span == 0 ? SHIP_EVENT_ORIENT_DIVISOR_ZERO
                                   : SHIP_EVENT_ORIENT_OK));
    if (row->span == 0) {
        assert(memcmp(&before.script, &fixture->script, sizeof before.script) == 0);
        assert(memcmp(&before.transform, &fixture->transform, sizeof before.transform) == 0);
        assert(memcmp(&gte_before, &fixture->gte, sizeof gte_before) == 0);
    }
    check_untouched(&before, &fixture->script, &fixture->object,
                    &fixture->transform, fixture->record);

    emit_u32(output, index);
    emit_u32(output, row->span);
    for (unsigned i = 0; i < 3; ++i) emit_u32(output, row->delta[i]);
    emit_u32(output, (uint32_t)row->elapsed);
    emit_u8(output, row->mirrored);
    emit_u8(output, row->base_pattern);
    emit_matrix(output, &fixture->script.matrix[1]);
    emit_matrix(output, &fixture->script.matrix[0]);
    emit_matrix(output, &fixture->script.base);
    emit_script_tail(output, &fixture->script);
    emit_transform(output, &fixture->transform);
    emit_gte(output, &fixture->gte);
}


int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);
    fixture = calloc(1, sizeof *fixture);
    assert(fixture);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)fixture > UINT32_MAX);
    assert((uintptr_t)&fixture->script > UINT32_MAX);
    assert((uintptr_t)&fixture->object > UINT32_MAX);
    assert((uintptr_t)&fixture->transform > UINT32_MAX);
#endif

    static const Row rows[] = {
        {1, {0, 0, 0}, 0, 0, 0},
        {1, {0x00000400, 0, 0}, 1, 0, 1},
        {1, {0, 0x0000fc00, 0}, 1, 0, 1},
        {1, {0, 0, 0x00000400}, 1, 0, 1},
        {1, {0x00000800, 0x00000c00, 0x00000fff}, 1, 0, 2},
        {1, {0xfffff800, 0xfffff400, 0xfffff001}, 1, 0, 2},
        {1, {0x00007fff, 0x00008000, 0x0000ffff}, 1, 0, 2},
        {1, {0x00000123, 0x00000456, 0x00000789}, 1, 0, 1},
        {1, {0x00000123, 0x00000456, 0x00000789}, 1, 1, 1},
        {1, {0x00000123, 0x00000456, 0x00000789}, 1, 255, 1},
        {1, {0xfffffedd, 0xfffffbaa, 0xfffff877}, 1, 0, 1},
        {7, {12345, 0xffffa460, 34567}, 11, 0, 2},
        {3, {1000, 0xfffff830, 3000}, -5, 0, 2},
        {0x10001, {0x12345678, 0x87654321, 0x7fffffff}, 0x40000001, 0, 0},
        {3, {0x80000000, 0x80000001, 0x7fffffff}, 2, 0, 2},
        {0, {1, 0xffffffff, 0x80000000}, 1, 0, 0},
        {1, {0x00010123, 0xfffefbaa, 0x0001ffff}, 1, 0, 1},
        {0xffffffff, {0xffffffff, 1, 0}, -1, 0, 1},
        {2, {1, 0xffffffff, 0x00010000}, INT32_MIN, 0, 0},
        {2, {0x7fffffff, 0x80000000, 0xffffffff}, INT32_MIN, 1, 2}
    };

    for (unsigned i = 0; i < sizeof rows / sizeof *rows; ++i)
        scenario(output, i, &rows[i], NULL);
    static const int16_t angles[][3] = {
        {0, 0, 0}, {1024, -1024, 2048}, {0x123, 0x456, 0x789},
        {INT16_MIN, INT16_MAX, -1}, {-0x123, -0x456, -0x789},
        {4095, 4096, -4097}
    };
    for (unsigned i = 0; i < sizeof angles / sizeof *angles; ++i)
        scenario(output, (unsigned)(sizeof rows / sizeof *rows) + i, &rows[0], angles[i]);
    assert(fclose(output) == 0);
    printf("event orientation: %zu actions, %zu direct constructors; full seeded GTE and untouched state\n",
           sizeof rows / sizeof *rows, sizeof angles / sizeof *angles);
    return 0;
}
