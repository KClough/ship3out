/* Event page reroute: independent original-EXE reference versus the real
 * native archive. Captures only fixed-width LE scalars and sentinel-backed
 * bytes, never pointers, guest RAM dumps or machine state.
 *
 * The reference machine executes the unmodified EXE function at 800e7a20 with
 * no native bindings, HAL callbacks, GPU scheduling or VBlank. The table is
 * the retail global array at 801a4b90; it is filled with real guest pointers
 * for every slot the call can reach. The guest pointer global 801d1b7c lives
 * inside that array's extended range, so its slot is re-pointed after filling
 * and that one slot is excluded from the table-unchanged check. No code reads
 * it as a texture in these rows.
 *
 * Inputs stay within the documented valid contract: record types 1..8 with
 * canonical strides and enough backing storage, and valid table indices for
 * every reachable slot. No malformed record or invalid pointer behavior is
 * claimed, and no scheduling or hardware execution is exercised. */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "event_reroute.h"
#include "texture_store.h"
#include "variable_records.h"

enum {
    RESOURCE_COUNT = 8,
    RESOURCE_SIZE = 38,
    TABLE_SLOTS = 65538,
    ARENA_SIZE = 0x400,
    MAX_RECORDS = 8,
    LIST_SIZE = 0x20,
    LIST_TABLE_BYTES = RESOURCE_COUNT * 6
};

#define LIST_ADDR 0x80050000u
#define RECORD_ADDR 0x80051000u
#define TEXTURE_ADDR 0x80052000u
#define TRACK_ADDR 0x80053000u
#define LIST_TABLE_ADDR 0x80054000u
#define TABLE_ADDR 0x801a4b90u
#define BASE_ADDR 0x801732d8u
#define DISPLAY_ADDR 0x80175cb2u
#define CURRENT_A_ADDR 0x801748acu
#define CURRENT_B_ADDR 0x801748b0u
#define TRACK_POINTER_ADDR 0x801d1b7cu

#define DAT_POINTER_SLOT ((TRACK_POINTER_ADDR - TABLE_ADDR) / 4u)
#define SIDE_NONE 1234

typedef struct {
    uint8_t type;
    uint16_t index;
    uint8_t code;
} RecordSpec;

typedef struct {
    uint16_t offset;
    uint16_t stride;
    uint8_t type;
} Layout;

typedef struct {
    uint16_t slot;
    uint8_t resource;
} SlotOverride;

typedef struct {
    const char *name;
    uint16_t texture_base;
    int16_t source;
    int16_t destination;
    int16_t display_page;
    uint8_t track_kind;
    bool override_count;
    int16_t count;
    int32_t current_a;
    int32_t current_b;
    const RecordSpec *records;
    uint16_t record_count;
    const SlotOverride *slots;
    uint16_t slot_count;
} Row;

static const uint16_t strides[8] = {12, 24, 12, 24, 20, 28, 24, 36};

/* Full semantic texture resource, serialized to the retail 38-byte record. */
typedef struct {
    int16_t h00, h02, h04;
    uint16_t f06, f08, f0a, f0c;
    int16_t f0e, f10;
    uint16_t f12, f14;
    uint8_t b16[2], b18[2], b1a[2], b1c[2], b1e[2], b20[2], b22[2], b24[2];
} TextureSpec;

static void le16_store(void *p, uint16_t value)
{
    uint8_t *bytes = p;
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}


static void le32_store(void *p, uint32_t value)
{
    uint8_t *bytes = p;
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}


static void emit_bytes(FILE *output, const void *data, size_t size)
{
    assert(fwrite(data, size, 1, output) == 1);
}

static void emit_u16(FILE *output, uint16_t value)
{
    uint8_t bytes[2];
    le16_store(bytes, value);
    emit_bytes(output, bytes, sizeof bytes);
}

static void emit_u32(FILE *output, uint32_t value)
{
    uint8_t bytes[4];
    le32_store(bytes, value);
    emit_bytes(output, bytes, sizeof bytes);
}

static uint16_t wrapped(uint16_t texture_base, int16_t index)
{
    return (uint16_t)((uint16_t)index + texture_base);
}

static void texture_spec(TextureSpec *spec, unsigned resource)
{
    memset(spec, 0, sizeof *spec);
    spec->h00 = (int16_t)(0x0100 + resource);
    spec->h02 = (int16_t)(0x0200 + resource * 0x10);
    spec->h04 = (int16_t)(0x0300 + resource);
    spec->f06 = (uint16_t)(0x0600 + resource);
    spec->f08 = (uint16_t)(0x0800 + resource);
    spec->f0a = (uint16_t)(0x0a00 + resource);
    spec->f0c = (uint16_t)(0x0c00 + resource);
    spec->f0e = (int16_t)(0x0e00 + resource);
    spec->f10 = (int16_t)(0x1000 + resource);
    spec->f12 = (uint16_t)(0x1200 + resource);
    spec->f14 = (uint16_t)(0x1400 + resource);
    for (unsigned i = 0; i < 2; ++i) {
        const uint8_t value = (uint8_t)(0x20 + resource * 2 + i);
        spec->b16[i] = value;
        spec->b18[i] = (uint8_t)(value + 0x10);
        spec->b1a[i] = (uint8_t)(value + 0x20);
        spec->b1c[i] = (uint8_t)(value + 0x30);
        spec->b1e[i] = (uint8_t)(value + 0x40);
        spec->b20[i] = (uint8_t)(value + 0x50);
        spec->b22[i] = (uint8_t)(value + 0x60);
        spec->b24[i] = (uint8_t)(value + 0x70);
    }
}


_Static_assert(sizeof(QuadTextureResource) == RESOURCE_SIZE,
               "retail 38-byte texture resource");
_Static_assert(offsetof(QuadTextureResource, palette_x) == 6,
               "shared page siblings start at +6");
_Static_assert(offsetof(QuadTextureResource, u_top_left) == 22,
               "origin bytes follow the scalar header");

static void texture_spec_load(QuadTextureResource *resource, const TextureSpec *spec)
{
    memset(resource, 0, sizeof *resource);
    resource->header.component_0_or_depth = spec->h00;
    resource->header.component_1_or_tpage = spec->h02;
    resource->header.component_2_or_clut = spec->h04;
    resource->palette_x = spec->f06;
    resource->palette_y = spec->f08;
    resource->palette_width = spec->f0a;
    resource->palette_height = spec->f0c;
    resource->pixel_x = spec->f0e;
    resource->pixel_y = spec->f10;
    resource->pixel_width = spec->f12;
    resource->pixel_height = spec->f14;
    memcpy(resource->u_top_left, spec->b16, 2);
    memcpy(resource->v_top_left, spec->b18, 2);
    memcpy(resource->u_top_right, spec->b1a, 2);
    memcpy(resource->v_top_right, spec->b1c, 2);
    memcpy(resource->u_bottom_left, spec->b1e, 2);
    memcpy(resource->v_bottom_left, spec->b20, 2);
    memcpy(resource->u_bottom_right, spec->b22, 2);
    memcpy(resource->v_bottom_right, spec->b24, 2);
}

static void texture_write(uint8_t *out, const QuadTextureResource *resource)
{
    le16_store(out + 0, (uint16_t)resource->header.component_0_or_depth);
    le16_store(out + 2, (uint16_t)resource->header.component_1_or_tpage);
    le16_store(out + 4, (uint16_t)resource->header.component_2_or_clut);
    le16_store(out + 6, resource->palette_x);
    le16_store(out + 8, resource->palette_y);
    le16_store(out + 10, resource->palette_width);
    le16_store(out + 12, resource->palette_height);
    le16_store(out + 14, (uint16_t)resource->pixel_x);
    le16_store(out + 16, (uint16_t)resource->pixel_y);
    le16_store(out + 18, resource->pixel_width);
    le16_store(out + 20, resource->pixel_height);
    memcpy(out + 22, resource->u_top_left, 2);
    memcpy(out + 24, resource->v_top_left, 2);
    memcpy(out + 26, resource->u_top_right, 2);
    memcpy(out + 28, resource->v_top_right, 2);
    memcpy(out + 30, resource->u_bottom_left, 2);
    memcpy(out + 32, resource->v_bottom_left, 2);
    memcpy(out + 34, resource->u_bottom_right, 2);
    memcpy(out + 36, resource->v_bottom_right, 2);
}

static void assert_only_page_changed(const QuadTextureResource *before,
                                     const QuadTextureResource *after)
{
    QuadTextureResource left = *before;
    QuadTextureResource right = *after;
    left.header.component_1_or_tpage = 0;
    right.header.component_1_or_tpage = 0;
    assert(memcmp(&left, &right, sizeof left) == 0);
}

/* The fixture chooses a resource for each table slot deterministically. */
static uint8_t expected_resource(const Row *row, uint32_t slot)
{
    uint8_t resource = (uint8_t)(slot % RESOURCE_COUNT);
    if (row->source != SIDE_NONE && slot == wrapped(row->texture_base, row->source)) {
        resource = 2;
    }
    if (row->destination != SIDE_NONE && slot == wrapped(row->texture_base, row->destination)) {
        resource = 3;
    }
    if (row->current_a != -1 && slot == (uint32_t)row->current_a) resource = 4;
    if (row->current_b != -1 && slot == (uint32_t)row->current_b) resource = 5;
    for (uint16_t i = 0; i < row->slot_count; ++i) {
        if (slot == row->slots[i].slot) resource = row->slots[i].resource;
    }
    return resource;
}

static int16_t build_records(uint8_t *arena, const Row *row, Layout *layout)
{
    memset(arena, 0xa5, ARENA_SIZE);
    assert(row->record_count <= MAX_RECORDS);
    uint16_t offset = 0;
    for (uint16_t i = 0; i < row->record_count; ++i) {
        const RecordSpec *spec = &row->records[i];
        assert(spec->type >= 1 && spec->type <= 8);
        const uint16_t stride = strides[spec->type - 1];
        assert((uint32_t)offset + stride <= ARENA_SIZE);
        arena[offset] = spec->type;
        if (spec->type == 2 || spec->type == 4 || spec->type == 8) {
            le16_store(arena + offset + 2, spec->index);
            le16_store(arena + offset + 6, (uint16_t)(0xb000 + i * 2));
        } else if (spec->type == 6) {
            le16_store(arena + offset + 2, (uint16_t)(0xa000 + i));
            le16_store(arena + offset + 6, (uint16_t)(0xc000 + i));
            arena[offset + 15] = spec->code;
        }
        layout[i].offset = offset;
        layout[i].stride = stride;
        layout[i].type = spec->type;
        offset = (uint16_t)(offset + stride);
    }
    return row->override_count ? row->count : (int16_t)row->record_count;
}

/* Only the retail page field of a processed record may differ: +2 for a GT3
 * type 6 and +6 for kinds 2, 4 and 8. Everything else, including the entire
 * unused arena tail, must be byte-identical. */
static void check_record_writes(const uint8_t *before, const uint8_t *after,
                                const Layout *layout, uint16_t records, int16_t count)
{
    if (count <= 0) {
        assert(memcmp(before, after, ARENA_SIZE) == 0);
        return;
    }
    uint8_t left[ARENA_SIZE];
    uint8_t right[ARENA_SIZE];
    memcpy(left, before, ARENA_SIZE);
    memcpy(right, after, ARENA_SIZE);
    for (uint16_t i = 0; i < records; ++i) {
        const uint16_t offset = layout[i].offset;
        if (layout[i].type == 6) {
            memset(left + offset + 2, 0, 2);
            memset(right + offset + 2, 0, 2);
        } else if (layout[i].type == 2 || layout[i].type == 4 || layout[i].type == 8) {
            memset(left + offset + 6, 0, 2);
            memset(right + offset + 6, 0, 2);
        }
    }
    assert(memcmp(left, right, ARENA_SIZE) == 0);
}

static const RecordSpec r_mixed[] = {
    {1, 0, 0}, {2, 2, 0}, {3, 0, 0}, {4, 3, 0},
    {5, 0, 0}, {6, 0, 0x43}, {7, 0, 0}, {8, 2, 0}
};
static const RecordSpec r_advance[] = {{1, 0, 0}, {3, 0, 0}, {5, 0, 0}, {7, 0, 0}};
static const RecordSpec r_type2[] = {{2, 2, 0}, {2, 3, 0}, {2, 9, 0}};
static const RecordSpec r_type4[] = {{4, 2, 0}, {4, 3, 0}, {4, 9, 0}};
static const RecordSpec r_type6[] = {{6, 0, 0x43}, {6, 0, 0x84}, {6, 0, 0x80}};
static const RecordSpec r_type8[] = {{8, 2, 0}, {8, 3, 0}, {8, 7, 0}};
static const RecordSpec r_from_to2[] = {{2, 2, 0}, {2, 3, 0}};
static const RecordSpec r_dest_only[] = {{2, 3, 0}};
static const RecordSpec r_source_only[] = {{2, 2, 0}};
static const RecordSpec r_same[] = {{2, 2, 0}, {8, 2, 0}};
static const RecordSpec r_base_wrap[] = {{2, 1, 0}, {2, 2, 0}};
static const RecordSpec r_base_negative[] = {{8, 1, 0}, {8, 0, 0}};
static const RecordSpec r_alias[] = {{2, 2, 0}, {4, 3, 0}, {2, 9, 0}};
static const RecordSpec r_alias_current[] = {{8, 4, 0}, {8, 5, 0}};
static const RecordSpec r_current_disabled[] = {{8, 4, 0}};
static const RecordSpec r_wide[] = {{8, 1, 0}, {8, 7, 0}};
static const RecordSpec r_current_a[] = {{8, 4, 0}, {8, 1, 0}};
static const RecordSpec r_current_b[] = {{8, 5, 0}, {8, 1, 0}};
static const RecordSpec r_signed_negative[] = {{8, 0xffff, 0}, {8, 0xfffe, 0}};
static const RecordSpec r_sentinel[] = {{2, 1233, 0}, {8, 1233, 0}};
static const RecordSpec r_nonmatch[] = {{8, 9, 0}};
static const RecordSpec r_gt3_other[] = {{6, 0, 0x80}};

static const SlotOverride alias_one[] = {{2, 1}, {3, 1}, {4, 1}, {5, 1}};
static const SlotOverride sentinel_slot[] = {{1233, 6}};

static const Row rows[] = {
    {.name = "mixed_all", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 1, .current_a = -1, .current_b = -1,
     .records = r_mixed, .record_count = 8},
    {.name = "advance_only", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 0, .current_a = -1,
     .current_b = -1, .records = r_advance, .record_count = 4},
    {.name = "type2_match", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 0, .current_a = -1, .current_b = -1,
     .records = r_type2, .record_count = 3},
    {.name = "type4_match", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 0, .current_a = -1, .current_b = -1,
     .records = r_type4, .record_count = 3},
    {.name = "type6_codes", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 1, .current_a = -1, .current_b = -1,
     .records = r_type6, .record_count = 3},
    {.name = "type8_match", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 0, .current_a = -1, .current_b = -1,
     .records = r_type8, .record_count = 3},
    {.name = "mirror_zero", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 0, .current_a = 4, .current_b = 5,
     .records = r_from_to2, .record_count = 2},
    {.name = "mirror_positive", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 1, .current_a = 4, .current_b = 5,
     .records = r_from_to2, .record_count = 2},
    {.name = "mirror_negative", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = -1, .current_a = 4, .current_b = 5,
     .records = r_from_to2, .record_count = 2},
    {.name = "source_none", .texture_base = 0, .source = SIDE_NONE,
     .destination = 3, .display_page = 1, .current_a = 4, .current_b = 5,
     .records = r_dest_only, .record_count = 1},
    {.name = "dest_none", .texture_base = 0, .source = 2,
     .destination = SIDE_NONE, .display_page = 0, .current_a = 4,
     .current_b = 5, .records = r_source_only, .record_count = 1},
    {.name = "both_none_currents", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 0, .current_a = 4,
     .current_b = 5, .records = r_type2, .record_count = 3},
    {.name = "both_none_no_currents", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 1, .current_a = -1,
     .current_b = -1, .records = r_mixed, .record_count = 8},
    {.name = "base_wrap", .texture_base = 65535, .source = 2, .destination = 3,
     .display_page = 1, .current_a = -1, .current_b = -1,
     .records = r_base_wrap, .record_count = 2},
    {.name = "base_32768_negative", .texture_base = 32768, .source = -32767,
     .destination = -32766, .display_page = 0, .current_a = -1,
     .current_b = -1, .records = r_base_wrap, .record_count = 2},
    {.name = "base_negative", .texture_base = 2, .source = -1, .destination = -2,
     .display_page = 1, .current_a = -1, .current_b = -1,
     .records = r_base_negative, .record_count = 2},
    {.name = "source_equals_dest", .texture_base = 0, .source = 2,
     .destination = 2, .display_page = 1, .current_a = -1, .current_b = -1,
     .records = r_same, .record_count = 2},
    {.name = "alias_four", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 1, .current_a = 4, .current_b = 5,
     .records = r_alias, .record_count = 3, .slots = alias_one, .slot_count = 4},
    {.name = "alias_current_equal", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 1, .track_kind = 6,
     .current_a = 4, .current_b = 4, .records = r_alias_current,
     .record_count = 2},
    {.name = "alias_dest_same_slot", .texture_base = 0, .source = 2,
     .destination = 2, .display_page = 0, .current_a = -1, .current_b = -1,
     .records = r_same, .record_count = 2},
    {.name = "current_disabled", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 1, .track_kind = 6,
     .current_a = -1, .current_b = -1, .records = r_current_disabled,
     .record_count = 1},
    {.name = "current_wide_b", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 1, .track_kind = 6,
     .current_a = -1, .current_b = 65537, .records = r_wide, .record_count = 2},
    {.name = "current_wide_a", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 1, .track_kind = 6,
     .current_a = 65537, .current_b = -1, .records = r_wide, .record_count = 2},
    {.name = "current_a_match", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 1, .track_kind = 6,
     .current_a = 4, .current_b = -1, .records = r_current_a, .record_count = 2},
    {.name = "current_b_match", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 0, .track_kind = 6,
     .current_a = -1, .current_b = 5, .records = r_current_b, .record_count = 2},
    {.name = "current_track_other", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 1, .track_kind = 0,
     .current_a = 4, .current_b = 5, .records = r_alias_current,
     .record_count = 2},
    {.name = "signed_negative_current", .texture_base = 0,
     .source = SIDE_NONE, .destination = SIDE_NONE, .display_page = 1,
     .current_a = -1, .current_b = -1, .records = r_signed_negative,
     .record_count = 2},
    {.name = "signed_negative_vs_from", .texture_base = 0, .source = 2,
     .destination = 3, .display_page = 0, .current_a = -1, .current_b = -1,
     .records = r_signed_negative, .record_count = 2},
    {.name = "sentinel_precedence", .texture_base = 65535,
     .source = SIDE_NONE, .destination = SIDE_NONE, .display_page = 1,
     .track_kind = 6, .current_a = -1, .current_b = -1,
     .records = r_sentinel, .record_count = 2, .slots = sentinel_slot,
     .slot_count = 1},
    {.name = "count_zero", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 1, .override_count = true, .count = 0, .current_a = 4,
     .current_b = 5, .records = r_mixed, .record_count = 8},
    {.name = "count_negative", .texture_base = 0, .source = 2, .destination = 3,
     .display_page = 1, .override_count = true, .count = -1, .current_a = 4,
     .current_b = 5, .records = r_mixed, .record_count = 8},
    {.name = "count_zero_no_writes", .texture_base = 0, .source = SIDE_NONE,
     .destination = SIDE_NONE, .display_page = 0, .override_count = true,
     .count = 0, .current_a = -1, .current_b = -1, .records = r_mixed,
     .record_count = 8},
    {.name = "type8_nonmatch", .texture_base = 0, .source = 2,
     .destination = 3, .display_page = 0, .current_a = -1, .current_b = -1,
     .records = r_nonmatch, .record_count = 1},
    {.name = "gt3_other_code", .texture_base = 0, .source = 2,
     .destination = 3, .display_page = 1, .current_a = -1, .current_b = -1,
     .records = r_gt3_other, .record_count = 1}
};

typedef struct {
    VariableRecordList list;
    ShipTextureStore store;
    QuadTextureResource resources[RESOURCE_COUNT];
    QuadTextureResource **table;
    VariableRecordTableEntry list_table[RESOURCE_COUNT];
    uint8_t *arena;
} Fixture;

static Fixture *fixture_new(void)
{
    Fixture *fixture = calloc(1, sizeof *fixture);
    assert(fixture);
    fixture->table = calloc(TABLE_SLOTS, sizeof *fixture->table);
    fixture->arena = malloc(ARENA_SIZE);
    assert(fixture->table && fixture->arena);
    return fixture;
}

static void fixture_free(Fixture *fixture)
{
    free(fixture->table);
    free(fixture->arena);
    free(fixture);
}

static void run_row(Fixture *fixture, const Row *row, FILE *output)
{
    Layout layout[MAX_RECORDS];
    uint8_t arena_before[ARENA_SIZE];
    uint8_t texture_before[RESOURCE_COUNT * RESOURCE_SIZE];
    QuadTextureResource texture_structs[RESOURCE_COUNT];

    memset(&fixture->list, 0xa5, sizeof fixture->list);
    memset(fixture->list_table, 0xa5, sizeof fixture->list_table);
    const int16_t count = build_records(fixture->arena, row, layout);
    fixture->list.count = count;
    fixture->list.xz_radius = -1515870811; /* 0xa5a5a5a5 */
    fixture->list.table = fixture->list_table;
    fixture->list.records = (VariableRecord *)fixture->arena;

    for (unsigned i = 0; i < RESOURCE_COUNT; ++i) {
        TextureSpec spec;
        texture_spec(&spec, i);
        texture_spec_load(&fixture->resources[i], &spec);
    }
    for (uint32_t slot = 0; slot < TABLE_SLOTS; ++slot) {
        fixture->table[slot] = &fixture->resources[expected_resource(row, slot)];
    }

    memset(&fixture->store, 0, sizeof fixture->store);
    fixture->store.textures = fixture->table;
    fixture->store.capacity = TABLE_SLOTS;
    fixture->store.count = RESOURCE_COUNT;
    fixture->store.current_a = row->current_a;
    fixture->store.current_b = row->current_b;

    const VariableRecordList list_before = fixture->list;
    const ShipTextureStore store_before = fixture->store;
    VariableRecordTableEntry list_table_before[RESOURCE_COUNT];
    memcpy(list_table_before, fixture->list_table, sizeof list_table_before);
    memcpy(arena_before, fixture->arena, ARENA_SIZE);
    for (unsigned i = 0; i < RESOURCE_COUNT; ++i) {
        texture_structs[i] = fixture->resources[i];
    }

    ship_event_reroute(&fixture->list, &fixture->store, row->texture_base,
                       row->source, row->destination, row->display_page,
                       row->track_kind);

    assert(memcmp(&list_before, &fixture->list, sizeof fixture->list) == 0);
    assert(memcmp(&store_before, &fixture->store, sizeof fixture->store) == 0);
    assert(memcmp(list_table_before, fixture->list_table, sizeof list_table_before) == 0);
    for (uint32_t slot = 0; slot < TABLE_SLOTS; ++slot) {
        assert(fixture->table[slot]
               == &fixture->resources[expected_resource(row, slot)]);
    }
    for (unsigned i = 0; i < RESOURCE_COUNT; ++i) {
        assert_only_page_changed(&texture_structs[i], &fixture->resources[i]);
        texture_write(texture_before + i * RESOURCE_SIZE, &fixture->resources[i]);
    }
    check_record_writes(arena_before, fixture->arena, layout, row->record_count, count);

    emit_u32(output, 0);
    emit_bytes(output, fixture->list.name, 16);
    emit_bytes(output, &fixture->list.vertex_count, 1);
    emit_bytes(output, &fixture->list.unknown_11, 1);
    emit_u16(output, (uint16_t)fixture->list.count);
    emit_u32(output, (uint32_t)fixture->list.xz_radius);
    emit_bytes(output, texture_before, sizeof texture_before);
    emit_bytes(output, fixture->arena, ARENA_SIZE);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);

    Fixture *fixture = fixture_new();
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)&fixture->list > UINT32_MAX);
    assert((uintptr_t)fixture->arena > UINT32_MAX);
    assert((uintptr_t)fixture->resources > UINT32_MAX);
    assert((uintptr_t)fixture->table > UINT32_MAX);
#endif
    for (size_t i = 0; i < sizeof rows / sizeof *rows; ++i) {
        run_row(fixture, &rows[i], output);
    }
    fixture_free(fixture);

    assert(fclose(output) == 0);
    printf("event reroute: %zu scenarios; sentinel/base wrap, mirror page, "
           "alias/write-order, current32, GT3 codes, type-8 traversal and "
           "count boundaries captured\n", sizeof rows / sizeof *rows);
    return 0;
}
