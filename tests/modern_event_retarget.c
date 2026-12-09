/* Compare native retarget output to the recorded retail capture.
 * Native capture calls the real converted archive. Output contains only
 * fixed-width scalar bytes, the record buffer plus sentinels, and canonical
 * non-pointer resource/list fields. No event dispatcher, scheduling, asset
 * loader, pointer-width or malformed-input claim is made. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "event_retarget.h"

enum {
    RESOURCE_COUNT = 12,
    TABLE_COUNT = 12,
    RESOURCE_BYTES = 0x26,
    RECORD_REGION = 0x400,
    RECORD_OFFSET = 0x200,
    LIST_BYTES = 32,
    LIST_TABLE_BYTES = 8,
    LIST_TABLE_ENTRIES = 4
};

typedef struct {
    uint8_t type;
    uint16_t index;
    uint16_t palette;
    uint16_t page;
    uint8_t uv[8];
} RecordSpec;

static uint16_t load16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}

static void store16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void store32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (8 * i));
}


static size_t record_stride(uint8_t type)
{
    static const uint8_t strides[9] = {0, 12, 24, 12, 24, 20, 28, 24, 36};
    assert(type >= 1 && type <= 8);
    return strides[type];
}

/* Build exactly the record spans in an already sentinel-filled region. */
static void build_records(uint8_t *region, size_t offset, size_t limit,
                          unsigned row, const RecordSpec *specs,
                          unsigned nrecords)
{
    for (unsigned record = 0; record < nrecords; ++record) {
        const size_t stride = record_stride(specs[record].type);
        assert(offset + stride <= limit);
        for (size_t i = 0; i < stride; ++i)
            region[offset + i] = (uint8_t)(0x5d + row * 23u + record * 41u + i * 11u);
        region[offset] = specs[record].type;
        store16(region + offset + 2, specs[record].index);
        store16(region + offset + 4, specs[record].palette);
        store16(region + offset + 6, specs[record].page);
        memcpy(region + offset + 8, specs[record].uv, 8);
        offset += stride;
    }
}

static RecordSpec single_spec(uint8_t type, uint16_t index)
{
    RecordSpec spec = {0};
    spec.type = type;
    spec.index = index;
    spec.palette = (uint16_t)(0x3000u + type);
    spec.page = (uint16_t)(0x400u + type * 17u);
    for (unsigned i = 0; i < 8; ++i) spec.uv[i] = (uint8_t)(i * 31u + type * 7u);
    return spec;
}

static void mutable_specs(RecordSpec out[3], uint16_t index)
{
    out[0] = (RecordSpec){2, index, 0x1111, 0x2222,
                          {0, 255, 1, 254, 128, 127, 0, 0}};
    out[1] = (RecordSpec){4, index, 0x3333, 0x4444,
                          {3, 252, 4, 251, 5, 250, 6, 249}};
    out[2] = (RecordSpec){8, index, 0x5555, 0x6666,
                          {7, 248, 8, 247, 9, 246, 10, 245}};
}

static void resource_words(unsigned resource, uint16_t words[19])
{
    words[0] = (uint16_t)(0x2000u + resource);
    words[1] = (uint16_t)(0x120u + resource * 13u);
    words[2] = (uint16_t)(0x2300u + resource * 0x311u);
    for (unsigned i = 3; i <= 10; ++i)
        words[i] = (uint16_t)(0x4000u + resource * 0x101u + i * 0x37u);
    words[11] = (uint16_t)(0x1200u + resource * 0x101u + 0x34u);
    words[12] = (uint16_t)(0x3400u + resource * 0x103u + 0x56u);
    for (unsigned i = 13; i < 19; ++i)
        words[i] = (uint16_t)(0x5000u + resource * 0x10bu + i * 0x29u);
}

static void emit_u16(FILE *output, uint16_t value)
{
    uint8_t bytes[2];
    store16(bytes, value);
    assert(fwrite(bytes, sizeof bytes, 1, output) == 1);
}

static void emit_u32(FILE *output, uint32_t value)
{
    uint8_t bytes[4];
    store32(bytes, value);
    assert(fwrite(bytes, sizeof bytes, 1, output) == 1);
}

static int32_t wrapped_index(uint16_t base, int16_t value)
{
    const uint16_t wrapped = (uint16_t)(base + (uint16_t)value);
    return wrapped <= INT16_MAX ? (int32_t)wrapped : (int32_t)wrapped - 65536;
}

/* Only structural guards: the recorded retail capture checks exact values. */
static void check_records(const uint8_t before[RECORD_REGION],
                          const uint8_t after[RECORD_REGION],
                          const RecordSpec *specs, unsigned nrecords,
                          int16_t count, uint16_t source_bits)
{
    uint8_t allowed[RECORD_REGION] = {0};
    if (count > 0) {
        assert((unsigned)count <= nrecords);
        size_t offset = RECORD_OFFSET;
        for (unsigned record = 0; record < (unsigned)count; ++record) {
            const uint8_t type = before[offset];
            assert(type == specs[record].type);
            if ((type == 2 || type == 4 || type == 8) &&
                load16(before + offset + 2) == source_bits) {
                const size_t end = offset + 8 + (type == 2 ? 6 : 8);
                for (size_t i = offset + 2; i < end; ++i) allowed[i] = 1;
            }
            offset += record_stride(type);
        }
    }
    for (size_t i = 0; i < RECORD_REGION; ++i)
        if (!allowed[i]) assert(after[i] == before[i]);
}



_Static_assert(sizeof(QuadTextureResource) == RESOURCE_BYTES,
               "canonical resource size");

typedef struct {
    VariableRecordList list;
    ShipTextureStore store;
    QuadTextureResource resources[RESOURCE_COUNT];
    QuadTextureResource *table[TABLE_COUNT];
    VariableRecordTableEntry list_table[LIST_TABLE_ENTRIES];
    uint8_t records[RECORD_REGION];
} NativeFixture;

static NativeFixture *native_fixture;

static void init_native_list(VariableRecordList *list, VariableRecord *records,
                             VariableRecordTableEntry *table, int16_t count)
{
    memset(list, 0x9b, sizeof *list);
    for (unsigned i = 0; i < 16; ++i) list->name[i] = (char)(0x40 + i);
    list->vertex_count = 0x7a;
    list->unknown_11 = 0xc3;
    list->count = count;
    list->unknown_14 = (int32_t)-1985229329LL;
    list->table = table;
    list->records = records;
}

static void native_resource_set(QuadTextureResource *resource, const uint16_t words[19])
{
    resource->header.component_0_or_depth = (s16)words[0];
    resource->header.component_1_or_tpage = (s16)words[1];
    resource->header.component_2_or_clut = (s16)words[2];
    resource->palette_x = words[3];
    resource->palette_y = words[4];
    resource->palette_width = words[5];
    resource->palette_height = words[6];
    resource->pixel_x = (s16)words[7];
    resource->pixel_y = (s16)words[8];
    resource->pixel_width = words[9];
    resource->pixel_height = words[10];
    store16(resource->u_top_left, words[11]);
    store16(resource->v_top_left, words[12]);
    store16(resource->u_top_right, words[13]);
    store16(resource->v_top_right, words[14]);
    store16(resource->u_bottom_left, words[15]);
    store16(resource->v_bottom_left, words[16]);
    store16(resource->u_bottom_right, words[17]);
    store16(resource->v_bottom_right, words[18]);
}

static void init_native_fixture(NativeFixture *fixture,
                                const uint8_t ids[TABLE_COUNT],
                                VariableRecord *records, int16_t count)
{
    memset(fixture, 0, sizeof *fixture);
    init_native_list(&fixture->list, records, fixture->list_table, count);
    for (unsigned i = 0; i < TABLE_COUNT; ++i)
        fixture->table[i] = &fixture->resources[ids[i]];
    for (unsigned resource = 0; resource < RESOURCE_COUNT; ++resource) {
        uint16_t words[19];
        resource_words(resource, words);
        native_resource_set(&fixture->resources[resource], words);
    }
    memset(fixture->list_table, 0x9b, sizeof fixture->list_table);
    fixture->store.textures = fixture->table;
    fixture->store.capacity = TABLE_COUNT;
    fixture->store.count = TABLE_COUNT;
}

static uint8_t native_resource_id(const NativeFixture *fixture, unsigned entry)
{
    for (unsigned resource = 0; resource < RESOURCE_COUNT; ++resource)
        if (fixture->table[entry] == &fixture->resources[resource])
            return (uint8_t)resource;
    abort();
}

static void pack_native_list(uint8_t out[24], const VariableRecordList *list)
{
    memcpy(out, list->name, 16);
    out[16] = list->vertex_count;
    out[17] = list->unknown_11;
    store16(out + 18, (uint16_t)list->count);
    store32(out + 20, (uint32_t)list->unknown_14);
}

static void pack_native_resource(uint8_t out[RESOURCE_BYTES],
                                 const QuadTextureResource *resource)
{
    const uint16_t words[19] = {
        (uint16_t)resource->header.component_0_or_depth,
        (uint16_t)resource->header.component_1_or_tpage,
        (uint16_t)resource->header.component_2_or_clut,
        resource->palette_x,
        resource->palette_y,
        resource->palette_width,
        resource->palette_height,
        (uint16_t)resource->pixel_x,
        (uint16_t)resource->pixel_y,
        resource->pixel_width,
        resource->pixel_height,
        load16(resource->u_top_left),
        load16(resource->v_top_left),
        load16(resource->u_top_right),
        load16(resource->v_top_right),
        load16(resource->u_bottom_left),
        load16(resource->v_bottom_left),
        load16(resource->u_bottom_right),
        load16(resource->v_bottom_right)
    };
    for (unsigned word = 0; word < 19; ++word) store16(out + word * 2, words[word]);
}

/* Native-only unaligned-storage smoke: the same records and codec inputs at an
 * even and an odd byte address must produce the same record bytes. This is
 * a portability check, not part of the retail capture. */
static void odd_alignment_smoke(const uint8_t ids[TABLE_COUNT])
{
    enum { SMOKE_BYTES = 0x100 };
    RecordSpec specs[3];
    mutable_specs(specs, 1);
    const size_t total = record_stride(2) + record_stride(4) + record_stride(8);
    uint8_t *aligned = malloc(SMOKE_BYTES);
    uint8_t *odd = malloc(SMOKE_BYTES);
    assert(aligned && odd);
    assert(((uintptr_t)aligned & 1u) == 0 && ((uintptr_t)odd & 1u) == 0);
    memset(aligned, 0xa5, SMOKE_BYTES);
    memset(odd, 0xa5, SMOKE_BYTES);
    build_records(aligned, 0, SMOKE_BYTES, 0x77, specs, 3);
    build_records(odd, 1, SMOKE_BYTES, 0x77, specs, 3);

    NativeFixture *fixture = calloc(1, sizeof *fixture);
    assert(fixture);
    init_native_fixture(fixture, ids, (VariableRecord *)aligned, 3);
    ship_event_retarget(&fixture->list, &fixture->store, 0, 1, 2);
    uint8_t first[128];
    memcpy(first, aligned, total);

    fixture->list.records = (VariableRecord *)(odd + 1);
    fixture->list.count = 3;
    ship_event_retarget(&fixture->list, &fixture->store, 0, 1, 2);
    assert(memcmp(first, odd + 1, total) == 0);
    free(fixture);
    free(aligned);
    free(odd);
}


static const uint8_t identity_ids[TABLE_COUNT] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
static const uint8_t alias_ids[TABLE_COUNT] = {0, 3, 3, 4, 5, 6, 7, 8, 9, 10, 11, 2};

static void scenario(FILE *output, unsigned row, uint16_t base,
                     int16_t source, int16_t destination,
                     const RecordSpec *specs, unsigned nrecords, int16_t count,
                     const uint8_t ids[TABLE_COUNT])
{
    assert(nrecords <= 8);
    if (count > 0) assert((unsigned)count <= nrecords);
    const int32_t source_index = wrapped_index(base, source);
    const int32_t destination_index = wrapped_index(base, destination);
    assert(source_index >= 0 && source_index < (int32_t)TABLE_COUNT);
    assert(destination_index >= 0 && destination_index < (int32_t)TABLE_COUNT);
    const uint16_t source_bits = (uint16_t)(base + (uint16_t)source);
    const uint16_t destination_bits = (uint16_t)(base + (uint16_t)destination);

    uint8_t before[RECORD_REGION];
    for (size_t i = 0; i < RECORD_REGION; ++i)
        before[i] = (uint8_t)(0xa5u ^ (row * 13u) ^ (i * 7u));
    build_records(before, RECORD_OFFSET, RECORD_REGION, row, specs, nrecords);

    uint8_t list_out[24];
    uint8_t table_out[TABLE_COUNT];
    uint8_t resources_out[RESOURCE_COUNT * RESOURCE_BYTES];
    uint8_t after[RECORD_REGION];

    init_native_fixture(native_fixture, ids,
                        (VariableRecord *)(native_fixture->records + RECORD_OFFSET),
                        count);
    memcpy(native_fixture->records, before, RECORD_REGION);

    VariableRecordList list_before = native_fixture->list;
    ShipTextureStore store_before = native_fixture->store;
    QuadTextureResource *table_before[TABLE_COUNT];
    memcpy(table_before, native_fixture->table, sizeof table_before);
    QuadTextureResource resources_before[RESOURCE_COUNT];
    memcpy(resources_before, native_fixture->resources, sizeof resources_before);
    VariableRecordTableEntry list_table_before[LIST_TABLE_ENTRIES];
    memcpy(list_table_before, native_fixture->list_table, sizeof list_table_before);

    ship_event_retarget(&native_fixture->list, &native_fixture->store,
                        base, source, destination);
    assert(memcmp(&list_before, &native_fixture->list, sizeof list_before) == 0);
    assert(memcmp(&store_before, &native_fixture->store, sizeof store_before) == 0);
    assert(memcmp(table_before, native_fixture->table, sizeof table_before) == 0);
    assert(memcmp(resources_before, native_fixture->resources,
                  sizeof resources_before) == 0);
    assert(memcmp(list_table_before, native_fixture->list_table,
                  sizeof list_table_before) == 0);

    pack_native_list(list_out, &native_fixture->list);
    for (unsigned i = 0; i < TABLE_COUNT; ++i)
        table_out[i] = native_resource_id(native_fixture, i);
    for (unsigned resource = 0; resource < RESOURCE_COUNT; ++resource)
        pack_native_resource(resources_out + resource * RESOURCE_BYTES,
                             &native_fixture->resources[resource]);
    memcpy(after, native_fixture->records, RECORD_REGION);

    check_records(before, after, specs, nrecords, count, source_bits);

    emit_u32(output, row);
    emit_u32(output, base);
    emit_u32(output, (uint32_t)(int32_t)source);
    emit_u32(output, (uint32_t)(int32_t)destination);
    emit_u32(output, (uint32_t)(int32_t)count);
    emit_u32(output, nrecords);
    emit_u16(output, source_bits);
    emit_u16(output, destination_bits);
    assert(fwrite(list_out, sizeof list_out, 1, output) == 1);
    assert(fwrite(table_out, sizeof table_out, 1, output) == 1);
    assert(fwrite(resources_out, sizeof resources_out, 1, output) == 1);
    assert(fwrite(after, sizeof after, 1, output) == 1);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);
    native_fixture = calloc(1, sizeof *native_fixture);
    assert(native_fixture);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)native_fixture > UINT32_MAX);
    assert((uintptr_t)&native_fixture->list > UINT32_MAX);
    assert((uintptr_t)&native_fixture->resources[0] > UINT32_MAX);
    assert((uintptr_t)&native_fixture->table[0] > UINT32_MAX);
#endif

    static const RecordSpec mixed[8] = {
        {1, 1, 0x0101, 0x0202, {0}},
        {2, 1, 0x1111, 0x2222, {0, 255, 1, 254, 128, 127, 0, 0}},
        {3, 2, 0x3333, 0x4444, {0}},
        {4, 1, 0x5555, 0x6666, {3, 252, 4, 251, 5, 250, 6, 249}},
        {5, 3, 0x7777, 0x8888, {0}},
        {6, 4, 0x9999, 0xaaaa, {0}},
        {7, 5, 0xbbbb, 0xcccc, {0}},
        {8, 1, 0xdddd, 0xeeee, {7, 248, 8, 247, 9, 246, 10, 245}}
    };

    unsigned rows = 0;
    scenario(output, rows++, 0, 1, 2, mixed, 8, 8, identity_ids);

    static const uint8_t kinds[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    for (unsigned i = 0; i < 8; ++i) {
        const RecordSpec one = single_spec(kinds[i], 1);
        scenario(output, rows++, 0, 1, 2, &one, 1, 1, identity_ids);
    }
    static const uint8_t textured_kinds[] = {2, 4, 8};
    for (unsigned i = 0; i < sizeof textured_kinds / sizeof *textured_kinds; ++i) {
        const RecordSpec one = single_spec(textured_kinds[i], 2);
        scenario(output, rows++, 0, 1, 2, &one, 1, 1, identity_ids);
    }

    RecordSpec trio[3];
    mutable_specs(trio, 3);
    scenario(output, rows++, 0, 3, 3, trio, 3, 3, identity_ids);
    mutable_specs(trio, 1);
    scenario(output, rows++, 0, 1, 2, trio, 3, 3, alias_ids);
    mutable_specs(trio, 2);
    scenario(output, rows++, 0, 2, 1, trio, 3, 3, identity_ids);
    mutable_specs(trio, 1);
    scenario(output, rows++, 65535, 2, 3, trio, 3, 3, identity_ids);
    mutable_specs(trio, 1);
    scenario(output, rows++, 32768, -32767, -32766, trio, 3, 3, identity_ids);
    mutable_specs(trio, 9);
    scenario(output, rows++, 10, -1, 1, trio, 3, 3, identity_ids);
    mutable_specs(trio, 11);
    scenario(output, rows++, 0, 11, 0, trio, 3, 3, identity_ids);
    scenario(output, rows++, 0, 1, 2, mixed, 8, 0, identity_ids);
    scenario(output, rows++, 0, 1, 2, mixed, 8, -1, identity_ids);

    odd_alignment_smoke(identity_ids);

    assert(fclose(output) == 0);
    free(native_fixture);
    printf("event retarget: %u scenarios; wrapped indices, all record kinds, UV shifts, aliasing and unchanged state captured\n", rows);
    return 0;
}
