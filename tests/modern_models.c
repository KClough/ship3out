/* Packed asset layouts, real ship models and native model sources. */
#define _POSIX_C_SOURCE 200809L
#include "asset.h"
#include "model_loader.h"
#include "model_instances.h"
#include "race_models.h"
#include "rescue_droid.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "wipe/gte.h"
#include "test_assets.h"

#define TEMP_BYTES 0xa0000
#define MAIN_BYTES 0xe000
static heap_blk *temp, *main_heap;
static u8 *wire;
static QuadTextureResource *textures;
static char temporary[] = "/tmp/ship3out-models-XXXXXX", root[1024], directory[1200], model_path[1400];
static ShipFiles files;
static const QuadTextureResource *texture_table[32];
#define LIVE(x) (x)
#define CURSOR (ship_archive.next)
static void *host(const void *p) { return (void *)p; }
static void be16(u8 *p, u16 value) { p[0] = value >> 8; p[1] = value; }
static void be32(u8 *p, u32 value)
{
    p[0] = value >> 24; p[1] = value >> 16; p[2] = value >> 8; p[3] = value;
}
static void initialize(void)
{
    assert(mkdtemp(temporary)); snprintf(root, sizeof root, "%s/files", temporary);
    assert(mkdir(root, 0700) == 0); snprintf(directory, sizeof directory, "%s/WIPEOUT3", root);
    assert(mkdir(directory, 0700) == 0); snprintf(model_path, sizeof model_path, "%s/MODEL.BIN", directory);
    char cwd[2048] = "", source[3200], target[1400]; if (test_assets[0] != '/') assert(getcwd(cwd, sizeof cwd));
    snprintf(source, sizeof source, "%s%s%s/files/WIPEOUT3/TRACKM01.PBP", cwd, *cwd ? "/" : "", test_assets);
    snprintf(target, sizeof target, "%s/TRACKM01.PBP", directory); assert(symlink(source, target) == 0);
    files.root = root;
    temp = malloc(TEMP_BYTES); main_heap = malloc(MAIN_BYTES);
    wire = malloc(16384); textures = calloc(32, sizeof *textures);
    assert(temp && main_heap && wire && textures);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp > UINT32_MAX && (uintptr_t)wire > UINT32_MAX);
#endif
    for (unsigned i = 0; i < 32; ++i) {
        QuadTextureResource *texture = &textures[i]; memset(texture, 0, sizeof *texture);
        texture->header.component_0_or_depth = i & 1; texture->header.component_1_or_tpage = 0x100 + i;
        texture->header.component_2_or_clut = 0x400 + i;
        texture->pixel_x = (i & 7) * 64; texture->pixel_y = (i & 8) ? 256 : 0;
        ship_asset_put16(texture->u_top_left, (u16)(i & 1 ? -7 : 251));
        ship_asset_put16(texture->v_top_left, (u16)(i & 1 ? 249 : -11));
        texture_table[i] = texture;
    }
}
static void arenas_size(u32 main_bytes)
{
    memset(temp, 0xa5, TEMP_BYTES); memset(main_heap, 0xa5, main_bytes);
    ship_heap_init(temp, TEMP_BYTES, main_heap, main_bytes);
}
static void arenas(void) { arenas_size(MAIN_BYTES); }
static void release(heap_blk *heap, void *p)
{
    ship_heap_free(heap, (uintptr_t)p);
}
static ObjectHeader *load(const u8 *input, u32 size, const char *name, unsigned embedded,
                           unsigned mirror, s16 base, s32 *length)
{
    ShipModelLoader loader = {&files, texture_table, 32, embedded, mirror};
    return ship_model_load(&loader, input, size, 0, name, base, length);
}
static void snapshot(FILE *capture, ObjectHeader *first, s32 length, unsigned embedded)
{
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    assert(fwrite(&length, 4, 1, capture) == 1);
    unsigned count = 0;
    for (ObjectHeader *object = first; object; object = host(object->next)) {
        assert(++count < 1024);
        assert(fwrite(&object->list, 24, 1, capture) == 1);
        if (embedded) {
            TransformObject *node = host(object->transform); assert(node && !node->parent);
            assert(fwrite(node, 68, 1, capture) == 1);
            assert(fwrite(&node->unknown_48, 8, 1, capture) == 1);
        } else {
            assert(!object->transform); assert(fwrite(object + 1, 12, 1, capture) == 1);
        }
        unsigned vertices = (object->list.vertex_count + 2) & ~1u;
        VariableRecordTableEntry *table = host(object->list.table);
        assert(fwrite(table, vertices * 6, 1, capture) == 1);
        const u8 *primitive = host(object->list.records);
        for (s32 i = 0; i < object->list.count; ++i) {
            unsigned kind = primitive[0]; assert(kind < sizeof strides && strides[kind]);
            assert(fwrite(primitive, strides[kind], 1, capture) == 1); primitive += strides[kind];
        }
        assert((uintptr_t)object % _Alignof(ObjectHeader) == 0);
        assert((uintptr_t)table % _Alignof(VariableRecordTableEntry) == 0);
    }
    assert(fwrite(&count, sizeof count, 1, capture) == 1);
}
static unsigned synthetic_kinds(unsigned embedded, unsigned semi, const u8 *kinds, u16 count)
{
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    memset(wire, 0, 4096); unsigned at = 0;
    for (unsigned n = 0; n < 2; ++n) {
        u8 *header = wire + at; memcpy(header, n ? "SECOND_OBJECT" : "FIRST_OBJECT", 12);
        header[16] = n ? 3 : 1; header[17] = 0x59; be16(header + 18, n ? 1 : count);
        be32(header + 20, 0xf1223344 + n); at += 40;
        if (embedded) {
            for (unsigned i = 0; i < 9; ++i) {
                be16(wire + at + i * 2, (u16)(0x1000 - i * 0x135));
                ship_asset_put16(wire + at + 32 + i * 2, (u16)(0xa120 + i * 7));
            }
            be32(wire + at + 20, 0x80000000); be32(wire + at + 24, 0x12345678);
            be32(wire + at + 28, 0xffff0102); be32(wire + at + 52, 0x7fffffff);
            be32(wire + at + 56, 0xc1234567); be32(wire + at + 60, 0x12345678);
            be16(wire + at + 64, 0x8123); ship_asset_put32(wire + at + 72, 0x89abcdef);
            ship_asset_put32(wire + at + 76, 0x01234567); at += 80;
        } else {
            be32(wire + at, 0x80000000); be32(wire + at + 4, 0x12345678);
            be32(wire + at + 8, 0xffff0102); at += 12;
        }
        unsigned vertices = (header[16] + 2) & ~1u;
        for (unsigned i = 0; i < vertices * 3; ++i) be16(wire + at + i * 2, (u16)(i * 913 - 30000));
        at += vertices * 6;
        for (unsigned k = 0; k < (n ? 1u : count); ++k) {
            unsigned kind = n ? 1 : kinds[k]; u8 *p = wire + at;
            for (unsigned i = 0; i < strides[kind]; ++i) p[i] = i * 13 + k * 7;
            p[0] = kind; p[1] = semi ? 0x1c | (k & 3) : k & 3;
            if (kind == 2 || kind == 4 || kind == 6 || kind == 8) be16(p + (kind == 6 ? 10 : 2), 2);
            if (kind == 10 || kind == 11)
                for (unsigned offset = 2; offset <= 8; offset += 2) be16(p + offset, (u16)(offset * 519));
            at += strides[kind];
        }
    }
    assert(at % 4 == 0); return at;
}
static unsigned synthetic(unsigned embedded, unsigned semi)
{
    static const u8 kinds[] = {1,2,3,4,5,6,7,8,10,11};
    return synthetic_kinds(embedded, semi, kinds, sizeof kinds);
}
static void open_package(void)
{
    ship_archive_open(&files, "c:\\WIPEOUT3\\TRACKM01.PBP");
}
static void skip(void)
{
    ship_archive_next();
}

/* Model ownership operations (8015bd38, 801312d0, 80131000, 8012e408,
 * 80130cec) on every loaded object; outputs carry their untouched pads. */
#define OUT_ADDRESS 0x801ef300u
#define PARENT_ADDRESS 0x801ef400u
#define SLOT_ADDRESS 0x801def08u
#define MODEL_TABLE_ADDRESS 0x801e1204u
#define SLOT_COUNT 6
#define NO_LINK UINT32_C(0xfffffffe)
#define PATTERN_LINK UINT32_C(0xffffffff)
typedef ShipRaceSlot Slot;
static ShipRaceSlot native_slots[SLOT_COUNT];
static ObjectHeader *native_models[SLOT_COUNT];
static TransformObject native_parent;
static SVECTOR native_out[2];
static Gte native_gte;
_Static_assert(offsetof(MATRIX, t) == 20, "matrix pad");
static unsigned origin_calls, origin_skips, bounds_calls, byte_calls, clone_calls, chain_calls;
static void emit(FILE *c, const void *p, size_t n) { assert(fwrite(p, n, 1, c) == 1); }
static void emit32(FILE *c, u32 v) { emit(c, &v, 4); }
/* Retail slot bytes without a native field: the frozen capture keeps the fill. */
static void emit_fill(FILE *c, u8 value, size_t n) { while (n--) emit(c, &value, 1); }
static void emit_matrix(FILE *c, const MATRIX *m)
{
    emit(c, m->m, sizeof m->m); emit(c, (const u8 *)m + sizeof m->m, 2);
    for (unsigned i = 0; i < 3; ++i) emit32(c, (u32)m->t[i]);
}
static bool filled(const void *p, size_t n, u8 pattern)
{
    for (size_t i = 0; i < n; ++i) if (((const u8 *)p)[i] != pattern) return false;
    return true;
}
/* Origin contract: retail is fatal on a bad kind scanned at or before the
 * first match, and the match's vertex indices must name real table entries. */
static bool origin_defined(const VariableRecordList *list, u8 mask)
{
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    static const u8 offsets[9] = {0,4,16,4,16,4,12,4,16};
    const unsigned entries = (list->vertex_count + 2u) & ~1u;
    const u8 *record = host(list->records);
    for (s32 i = 0; i < list->count; ++i) {
        const unsigned kind = record[0];
        if (kind < 1 || kind > 8) return false;
        if (record[1] & mask) {
            const unsigned count = kind == 3 || kind == 4 || kind == 7 || kind == 8 ? 4 : 3;
            for (unsigned j = 0; j < count; ++j) if (record[offsets[kind] + j] >= entries) return false;
            return true;
        }
        record += strides[kind];
    }
    return true;
}
static void object_operations(FILE *c, ObjectHeader *object)
{
    static const u8 masks[] = {0, 1, 2, 3, 4, 0x10, 0x5c, 0xff};
    SVECTOR *out = native_out;
    emit32(c, (u32)ship_model_primitive_bytes(&object->list));
    ++byte_calls;
    for (unsigned m = 0; m < sizeof masks; ++m) {
        if (!origin_defined(&object->list, masks[m])) { emit32(c, PATTERN_LINK); ++origin_skips; continue; }
        memset(out, 0xa5 ^ m, 2 * sizeof *out);
        ship_model_origin(&object->list, masks[m], out);
        emit(c, out, 2 * sizeof *out); ++origin_calls;
    }
    memset(out, 0x5b, 2 * sizeof *out);
    ship_model_pair_bounds(object, out);
    emit(c, out, 2 * sizeof *out); ++bounds_calls;
}
static ObjectHeader *clone(FILE *c, ObjectHeader *source)
{
    ObjectHeader *copy = ship_model_instance_clone(source);
    TransformObject *from = host(source->transform), *to = host(copy->transform);
    assert(copy != source && to && to != from && !copy->next);
    assert(copy->list.table == source->list.table && copy->list.records == source->list.records);
    assert(!memcmp(to, from, sizeof *to));
    const u8 *heap = (const u8 *)main_heap;
    assert((const u8 *)copy > heap && (const u8 *)copy < heap + MAIN_BYTES);
    assert((const u8 *)to > heap && (const u8 *)to < heap + MAIN_BYTES);
    emit(c, &copy->list, 24); emit(c, to, 68); emit(c, &to->unknown_48, 8); ++clone_calls;
    return copy;
}
static u32 slot_index(const void *field, uintptr_t value, u8 pattern, uintptr_t base, unsigned count)
{
    if (filled(field, sizeof(((Slot *)0)->parent), pattern)) return PATTERN_LINK;
    if (!value) return NO_LINK;
    assert(value >= base && (value - base) % sizeof(Slot) == 0 && (value - base) / sizeof(Slot) < count);
    return (u32)((value - base) / sizeof(Slot));
}
static void chain_operations(FILE *c, ObjectHeader *first)
{
    ObjectHeader *chain[3], *models[3]; unsigned count = 0;
    for (ObjectHeader *object = first; object && count < 3; object = host(object->next)) chain[count++] = object;
    for (unsigned i = 0; i < 3; ++i) models[i] = clone(c, chain[i % count]);
    for (s16 index = 0; index <= 3; index += 3) {
        const u8 pattern = (u8)(0xa5 ^ index);
        Slot *slots = native_slots; ObjectHeader **table = native_models;
        TransformObject *parent = &native_parent; Gte *gte = &native_gte;
        const uintptr_t base = (uintptr_t)slots;
        memset(slots, pattern, SLOT_COUNT * sizeof *slots); memset(parent, 0x3c, sizeof *parent);
        for (unsigned i = 0; i < SLOT_COUNT; ++i) {
            unsigned k = (unsigned)(i - (unsigned)index);
            table[i] = k < 3 ? models[k] : NULL;
            if (k < 3) ((TransformObject *)host(models[k]->transform))->parent = NULL;
        }
        gte_reset(gte);
        for (unsigned i = 0; i < 32; ++i) {
            gte_write_data(gte, i, UINT32_C(0x13579bdf) ^ (i * UINT32_C(0x01020304)) ^ (u32)index);
            gte_write_ctrl(gte, i, UINT32_C(0x2468ace0) ^ (i * UINT32_C(0x04030201)));
        }
        ship_model_chain_attach(index, parent, slots, table, gte);
        assert(filled(parent, sizeof *parent, 0x3c));
        for (unsigned k = 0; k < 3; ++k) {
            TransformObject *transform = host(models[k]->transform);
            assert(transform->parent == parent);
        }
        for (unsigned i = 0; i < SLOT_COUNT; ++i) {
            const Slot *slot = &slots[i]; u32 model = PATTERN_LINK;
            if (!filled(&slot->model, sizeof slot->model, pattern))
                for (unsigned k = 0; k < 3; ++k)
                    if (slot->model == models[k]) model = k;
            emit32(c, model);
            emit_fill(c, pattern, 4);
            emit_matrix(c, &slot->composed);
            emit_fill(c, pattern, 88);
            emit_matrix(c, &slot->local); emit_matrix(c, &slot->world);
            emit32(c, slot_index(&slot->parent, (uintptr_t)slot->parent, pattern, base, SLOT_COUNT));
            emit32(c, slot_index(&slot->sibling, (uintptr_t)slot->sibling, pattern, base, SLOT_COUNT));
            emit32(c, slot_index(&slot->child, (uintptr_t)slot->child, pattern, base, SLOT_COUNT));
        }
        for (unsigned i = 0; i < 32; ++i) { emit32(c, gte_read_data(gte, i)); emit32(c, gte_read_ctrl(gte, i)); }
        ++chain_calls;
    }
    for (unsigned i = 3; i-- > 0;) { release(main_heap, host(models[i]->transform)); release(main_heap, models[i]); }
}
/* Racer model clones 80157a98, appended after the archive cases: grid
 * counts 0..16, shuffled and duplicated grid ships, random classes and
 * sixteen tagged class models. Untouched entries keep pointer and halfwords;
 * clone headers and transforms are ranked by address (allocation order). */
#define ENTRY_ADDRESS 0x801f6000u
#define SHIP_ADDRESS 0x801f7000u
#define SETUP_ADDRESS 0x801f9000u
#define DUMMY_ADDRESS 0x80700000u
static unsigned racer_clone_calls, racer_clones;
static int compare_address(const void *a, const void *b)
{
    const uintptr_t x = *(const uintptr_t *)a, y = *(const uintptr_t *)b;
    return x < y ? -1 : x > y;
}
static u32 address_rank(const uintptr_t *sorted, unsigned n, uintptr_t value)
{
    for (unsigned i = 0; i < n; ++i) if (sorted[i] == value) return i;
    abort();
}
static void racer_clone_cases(FILE *c)
{
    u32 seed = 0x2468ace1u;
    for (unsigned n = 0; n < 340; ++n) {
        const u8 count = (u8)(n % 17);
        arenas(); const unsigned size = synthetic(1, n & 1); s32 length;
        ObjectHeader *objects = load(wire, size, NULL, 1, 0, 0, &length);
        assert(objects && length == (s32)size);
        ObjectHeader *pair[2] = {objects, host(objects->next)}, *sources[16];
        for (unsigned e = 0; e < 16; ++e) {
            sources[e] = ship_model_instance_clone(pair[e & 1]);
            ((TransformObject *)host(sources[e]->transform))->unknown_48 = (s32)(0x1000 + e);
        }
        u8 by_slot[16], classes[15];
        for (unsigned i = 0; i < 16; ++i) by_slot[i] = (u8)(i < 15 ? i : 14 - n % 15);
        for (unsigned i = 15; i > 0; --i) {
            seed = seed * 1103515245u + 12345u; const unsigned j = (seed >> 16) % (i + 1);
            const u8 t = by_slot[i]; by_slot[i] = by_slot[j]; by_slot[j] = t;
        }
        if (n % 5 == 0) { seed = seed * 1103515245u + 12345u; by_slot[(seed >> 8) % 16] = by_slot[(seed >> 20) % 16]; }
        for (unsigned s = 0; s < 15; ++s) { seed = seed * 1103515245u + 12345u; classes[s] = (u8)((seed >> 16) % 8); }
        uintptr_t nodes[92], dummies[92]; u16 halves[92][2];
        static SceneNodeEntry entries[92]; static Ship ships[15]; static ObjectHeader dummy[92];
        memset(ships, 0x5c, sizeof ships);
        for (unsigned s = 0; s < 15; ++s) ships[s].cls = classes[s];
        for (unsigned i = 0; i < 92; ++i) {
            entries[i].node = i - 45 < 8 ? sources[i - 45] : i - 68 < 8 ? sources[i - 60] : &dummy[i];
            entries[i].reserved = (u16)(0x5a00 + i); entries[i].unknown_06 = (s16)(-1 - (int)i);
            dummies[i] = (uintptr_t)entries[i].node;
        }
        ship_racer_model_clones(entries, &native_parent, by_slot, count, ships);
        const uintptr_t parent = (uintptr_t)&native_parent;
        for (unsigned i = 0; i < 92; ++i) {
            nodes[i] = (uintptr_t)entries[i].node; halves[i][0] = entries[i].reserved; halves[i][1] = (u16)entries[i].unknown_06;
        }
        uintptr_t allocated[184]; unsigned allocations = 0;
        for (unsigned i = 0; i < 92; ++i) {
            if (nodes[i] == dummies[i]) continue;
            const ObjectHeader *clone = host((void *)nodes[i]);
            allocated[allocations++] = nodes[i]; allocated[allocations++] = (uintptr_t)clone->transform;
        }
        qsort(allocated, allocations, sizeof *allocated, compare_address);
        for (unsigned i = 0; i < 92; ++i) {
            if (nodes[i] == dummies[i]) {
                assert(halves[i][0] == (u16)(0x5a00 + i) && halves[i][1] == (u16)(-1 - (int)i));
                emit32(c, PATTERN_LINK); continue;
            }
            const ObjectHeader *clone = host((void *)nodes[i]);
            TransformObject *transform = host(clone->transform);
            assert((uintptr_t)transform->parent == parent && !clone->next && halves[i][1] == (u16)(-1 - (int)i));
            const u32 tag = (u32)transform->unknown_48 - 0x1000u; assert(tag < 16);
            assert(clone->list.table == sources[tag]->list.table && clone->list.records == sources[tag]->list.records);
            emit32(c, tag); emit32(c, halves[i][0]);
            emit(c, &clone->list, 24); emit(c, transform, 68);
            emit32(c, address_rank(allocated, allocations, nodes[i]));
            emit32(c, address_rank(allocated, allocations, (uintptr_t)clone->transform));
            ++racer_clones;
        }
        for (unsigned e = 0; e < 16; ++e) assert(!((TransformObject *)host(sources[e]->transform))->parent);
        ++racer_clone_calls;
    }
}
/* Rescue droid reset 800efee4 (through animation reset 800f03c8) and the
 * animation reset alone, on 15 racers cloning a loaded object. Guest racers
 * are 0x3a4-byte rows at 801910e0 with the droid at +0x2f0; every byte outside
 * the droid, model and type fields must survive. */
#define RACERS_ADDRESS 0x801910e0u
#define SCRIPT_ADDRESS 0x8017f84cu
#define DROID_SECTION 0x80123450u
#define DROID_MODEL 0x80123460u
static unsigned droid_reset_calls, droid_resets, droid_animation_calls, droid_restarts;
static u32 droid_seed = 0x13579bdfu;
static u32 droid_random(void)
{
    droid_seed = droid_seed * 1103515245u + 12345u;
    return droid_seed >> 9 ^ droid_seed << 11;
}
static u32 droid_script_fill(EventScript *script)
{
    for (unsigned k = 0; k < 6; ++k) {
        script->active[k] = (s16)(droid_random() % 3 ? 0 : droid_random());
        script->pos[k] = (s16)droid_random(); script->counter[k] = (u8)droid_random();
        script->last[k] = (s32)droid_random(); script->pending[k] = (u8)droid_random();
    }
    script->flags = (u8)droid_random();
    return droid_random(); /* Retired retail +0x70, still recorded in the capture. */
}
static void droid_script_emit(FILE *c, const EventScript *script, u32 retired_70)
{
    emit(c, &script->flags, 1); emit32(c, retired_70);
    emit(c, script->active, sizeof script->active); emit(c, script->pos, sizeof script->pos);
    emit(c, script->counter, sizeof script->counter); emit(c, script->last, sizeof script->last);
    emit(c, script->pending, sizeof script->pending);
}
static Section droid_section;
static ObjectHeader droid_model;
static void droid_handler(void) { abort(); }
static void droid_reset_cases(FILE *c)
{
    for (unsigned n = 0; n < 400; ++n) {
        const bool animation_only = n % 4 == 3;
        arenas(); const unsigned size = synthetic(1, n & 1); s32 length;
        ObjectHeader *objects = load(wire, size, NULL, 1, 0, 0, &length);
        assert(objects && length == (s32)size);
        ObjectHeader *source = n & 2 ? host(objects->next) : objects;
        const s32 phase = (s32[]){0,1,1,2,-1}[droid_random() % 5];
        const s32 selected = (s32)(droid_random() % 17) - 1;
        u8 types[15]; u32 fields[15][20];
        for (unsigned i = 0; i < 15; ++i) {
            types[i] = (u8)(droid_random() % 3 ? 0 : 1 + droid_random() % 4);
            for (unsigned k = 0; k < 20; ++k) fields[i][k] = droid_random();
        }
        static Racer racers[15], before[15]; static EventScript script, script_before;
        memset(racers, 0x5c, sizeof racers); memset(&script, 0x6d, sizeof script);
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &racers[i]; ShipDroid *d = &r->droid; const u32 *f = fields[i];
            r->control_type = types[i];
            d->section = f[0] & 1 ? &droid_section : NULL;
            d->pos = (VECTOR){(s32)f[2], (s32)f[3], (s32)f[4], (s32)f[5]};
            for (unsigned k = 0; k < 3; ++k) { d->vel[k] = (s32)f[6 + k]; d->push[k] = (s32)f[9 + k]; }
            d->yaw = (s16)f[12]; d->pitch = (s16)(f[12] >> 16); d->roll = (s16)f[13]; d->turn = (s16)(f[13] >> 16);
            d->timer = (s16)f[15];
            d->handler = f[16] & 1 ? droid_handler : NULL; d->state = (u8)f[17]; d->height = (s16)f[18];
            r->droid_model = f[19] & 1 ? &droid_model : NULL;
        }
        const u32 retired_70 = droid_script_fill(&script); script.obj = source;
        memcpy(before, racers, sizeof before); script_before = script;
        if (animation_only) ship_droid_animation_reset(&script);
        else ship_droid_reset(racers, &script, phase, selected, droid_handler);
        const size_t head = offsetof(Racer, droid), tail = offsetof(Racer, droid_model) + sizeof(void *);
        for (unsigned i = 0; i < 15; ++i) {
            assert(!memcmp(&racers[i], &before[i], head) && racers[i].control_type == types[i]);
            assert(!memcmp((u8 *)&racers[i] + tail, (u8 *)&before[i] + tail, sizeof(Racer) - tail));
            const ShipDroid *d = &racers[i].droid, *b = &before[i].droid;
            assert(!memcmp(d->velocity_pad, b->velocity_pad, 4) && !memcmp(d->push_pad, b->push_pad, 4));
        }
        assert(script.obj == source && !memcmp(script.matrix, script_before.matrix, sizeof script.matrix + sizeof script.base));
        assert(!memcmp(script.stream, script_before.stream, sizeof script.stream));
        u32 out[15][21]; uintptr_t models[15];
        for (unsigned i = 0; i < 15; ++i) {
            const ShipDroid *d = &racers[i].droid; u32 *o = out[i];
            const bool cleared = !animation_only && (types[i] == 0 || (phase == 1 && (s32)i == selected));
            o[0] = d->section == &droid_section ? 1 : d->section ? 2 : 0;
            o[1] = cleared ? 0 : (u16)fields[i][1];
            o[2] = (u32)d->pos.vx; o[3] = (u32)d->pos.vy; o[4] = (u32)d->pos.vz; o[5] = (u32)d->pos.pad;
            for (unsigned k = 0; k < 3; ++k) { o[6 + k] = (u32)d->vel[k]; o[9 + k] = (u32)d->push[k]; }
            o[12] = (u16)d->yaw | (u32)(u16)d->pitch << 16; o[13] = (u16)d->roll | (u32)(u16)d->turn << 16;
            o[14] = cleared ? 0 : fields[i][14]; o[15] = (u16)d->timer;
            o[16] = d->handler == droid_handler ? 2 : d->handler ? 3 : 0;
            o[17] = d->state; o[18] = (u16)d->height;
            models[i] = (uintptr_t)racers[i].droid_model;
            o[19] = racers[i].droid_model == &droid_model ? 1 : 0;
        }
        const EventScript *after = &script;
        uintptr_t allocated[30]; unsigned allocations = 0;
        for (unsigned i = 0; i < 15; ++i) {
            if (!models[i] || out[i][19]) continue;
            const ObjectHeader *copy = host((void *)models[i]);
            allocated[allocations++] = models[i]; allocated[allocations++] = (uintptr_t)copy->transform;
        }
        qsort(allocated, allocations, sizeof *allocated, compare_address);
        for (unsigned i = 0; i < 15; ++i) {
            out[i][20] = PATTERN_LINK;
            if (!models[i] || out[i][19]) { emit(c, out[i], sizeof out[i]); continue; }
            ObjectHeader *copy = host((void *)models[i]);
            TransformObject *from = host(source->transform), *to = host(copy->transform);
            assert(copy != source && to != from && !copy->next && !memcmp(to, from, sizeof *to));
            assert(copy->list.table == source->list.table && copy->list.records == source->list.records);
            out[i][20] = address_rank(allocated, allocations, models[i]);
            emit(c, out[i], sizeof out[i]); emit(c, &copy->list, 24); emit(c, to, 68);
            emit32(c, address_rank(allocated, allocations, (uintptr_t)copy->transform));
            ++droid_resets;
        }
        for (unsigned k = 0; k < 6; ++k) droid_restarts += after->active[k] != 0;
        droid_script_emit(c, after, retired_70);
        if (animation_only) ++droid_animation_calls; else ++droid_reset_calls;
    }
}
/* Record pulses 801516ec/8015191c/8015752c, appended after the racer clones:
 * synthetic all-kind objects (bare/embedded, both semi flags, including the
 * zero-stride kinds 10/11) and real ship archive objects, with random phases,
 * mode words and texture pairs, three rounds per object. Synthetic kind-4
 * vertex indices are rewritten inside the table; real ones must already be. */
static unsigned shade_calls, light_calls, rebase_calls;
static u32 pulse_seed = 0x5eed1234u;
static u32 pulse_random(void)
{
    pulse_seed = pulse_seed * 1103515245u + 12345u;
    return pulse_seed >> 9 ^ pulse_seed << 11;
}
static void emit_records(FILE *c, const VariableRecordList *list)
{
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    emit(c, list, 24);
    const u8 *record = host(list->records);
    for (s32 i = 0; i < list->count; ++i) {
        const unsigned kind = record[0]; assert(kind < sizeof strides && strides[kind]);
        emit(c, record, strides[kind]); record += strides[kind];
    }
}
static void pulse_object(FILE *c, ObjectHeader *object, bool shipped)
{
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    VariableRecordList *list = &object->list;
    const unsigned entries = (list->vertex_count + 2u) & ~1u;
    u8 *record = host(list->records);
    for (s32 i = 0; i < list->count; ++i) {
        if (record[0] == 4) {
            if (shipped) assert(record[0x10] < entries);
            else record[0x10] = (u8)(pulse_random() % entries);
        }
        record += strides[record[0]];
    }
    for (unsigned round = 0; round < 3; ++round) {
        const s16 phase = (s16)pulse_random(), slot = (s16)(pulse_random() % 92);
        const u32 mode = round == 1 ? pulse_random() & ~0xffu : pulse_random();
        const s16 source = (s16)(pulse_random() % 32), destination = (s16)(pulse_random() % 32);
        (void)slot;
        ship_model_shade_pulse(list, phase, (u8)mode);
        emit_records(c, list);
        ship_model_light_pulse(list, (s16)(phase ^ 0x2c5));
        emit_records(c, list);
        ship_model_texture_rebase(list, source, destination, texture_table, 32);
        emit_records(c, list);
        ++shade_calls; ++light_calls; ++rebase_calls;
    }
}
static void each_pulse_object(FILE *c, void (*visit)(FILE *, ObjectHeader *, bool))
{
    for (unsigned n = 0; n < 16; ++n) {
        const unsigned embedded = n & 1;
        /* Reordered kinds put kind-2/4 records after every stride, and after the
         * zero-stride kinds that retail never leaves. */
        static const u8 reordered[][14] = {{4,6,2,8,4,7,5,3,1,2,10,4,11,2}, {8,4,6,4,5,2,1,4,3,10,7,4,11,4}};
        arenas(); s32 length;
        const unsigned size = n < 8 ? synthetic(embedded, (n >> 1) & 1)
                                    : synthetic_kinds(embedded, (n >> 1) & 1, reordered[(n >> 2) & 1], 14);
        ObjectHeader *objects = load(wire, size, NULL, embedded, 0, (s16)(n % 5), &length);
        assert(objects && length == (s32)size);
        for (ObjectHeader *object = objects; object; object = host(object->next)) visit(c, object, false);
        release(main_heap, objects);
    }
    const unsigned archive[] = {20, 24, 27, 31, 35, 40};
    for (unsigned n = 0; n < sizeof archive / sizeof *archive; ++n) {
        arenas(); open_package(); while (CURSOR > archive[n]) skip();
        s32 length; ObjectHeader *objects = load(NULL, 0, NULL, 1, 0, 3, &length);
        assert(objects && length > 0);
        for (ObjectHeader *object = objects; object; object = host(object->next)) visit(c, object, true);
        release(temp, objects);
    }
}
/* Texture stamp 80157398, appended after the record pulses over the same
 * objects: random control words (both signs, bit 2 both ways), zero and
 * nonzero flags, bases keeping the texture inside the table, and textures
 * with random page, x and y for GetTPage. */
static unsigned stamp_calls, stamp_skips;
static void stamp_object(FILE *c, ObjectHeader *object, bool shipped)
{
    (void)shipped;
    VariableRecordList *list = &object->list;
    for (unsigned round = 0; round < 3; ++round) {
        for (unsigned i = 0; i < 32; ++i) {
            textures[i].header.component_0_or_depth = (s16)pulse_random();
            textures[i].pixel_x = (s16)pulse_random(); textures[i].pixel_y = (s16)pulse_random();
            textures[i].header.component_2_or_clut = (s16)pulse_random();
        }
        const u32 control = pulse_random() ^ (round == 2 ? 0x80000000u : 0);
        const s16 flag = round == 0 ? 0 : (s16)(pulse_random() | 1);
        const u16 base = (u16)(1 + pulse_random() % 16);
        const s32 result = ship_model_texture_stamp(list, flag, control, base, texture_table, 32);
        emit32(c, (u32)result); emit_records(c, list);
        ++stamp_calls; stamp_skips += !result;
    }
}
static void record_pulse_cases(FILE *c) { each_pulse_object(c, pulse_object); }
static void texture_stamp_cases(FILE *c) { each_pulse_object(c, stamp_object); }
static void operations(FILE *c, ObjectHeader *first, unsigned embedded)
{
    for (ObjectHeader *object = first; object; object = host(object->next)) object_operations(c, object);
    if (embedded) chain_operations(c, first);
}

/* 80132250/80134aa4: resident model construction over actual cloned owners.
 * Appended after earlier captures; the original heap size stays unchanged for
 * those cases. A larger final arena retains overwritten duplicate instances. */
static unsigned race_build_calls, cockpit_calls;
static void race_object(FILE *c, const ObjectHeader *object, uintptr_t parent, uintptr_t other)
{
    assert(object);
    const TransformObject *transform = host(object->transform);
    assert((u32)transform->unknown_48 - 0x4000u < 64);
    emit(c, &object->list, 24); emit(c, transform, 68);
    uintptr_t link = (uintptr_t)transform->parent;
    assert(!link || link == parent || link == other);
    emit32(c, !link ? 0 : link == parent ? 1 : 2);
    emit(c, &transform->unknown_48, 8);
    emit32(c, object->next ? (u32)((TransformObject *)host(((ObjectHeader *)host(object->next))->transform))->unknown_48 : 0);
}
static void race_build_cases(FILE *c)
{
    free(main_heap); main_heap = malloc(0x20000); assert(main_heap);
    for (unsigned scenario = 0; scenario < 96; ++scenario) {
        arenas_size(0x20000);
        ObjectHeader *loaded;
        s32 length;
        if (scenario % 5 == 0) {
            open_package(); while (CURSOR > 35) skip();
            loaded = load(NULL, 0, NULL, 1, 0, 3, &length);
        } else {
            const u8 kind = 3;
            const unsigned size = synthetic_kinds(1, scenario & 1, &kind, 1);
            loaded = load(wire, size, NULL, 1, 0, 0, &length);
            for (ObjectHeader *object = loaded; object; object = host(object->next)) {
                u8 *record = host(object->list.records);
                record[1] = scenario % 4 ? 2 : 0;
                for (unsigned j = 0; j < (record[0] == 3 ? 4u : 3u); ++j)
                    record[4+j] = j % ((object->list.vertex_count+2u)&~1u);
            }
        }
        assert(loaded && origin_defined(&loaded->list, 2));
        ObjectHeader *pool[64];
        ObjectHeader *second = host(loaded->next);
        static ShipRaceModels state;
        static Ship ships[15];
        static ShipTextureStore store;
        TransformObject *parent = &native_parent;
        static TransformObject foreign_parent;
        const uintptr_t parent_value = (uintptr_t)parent, other_value = (uintptr_t)&foreign_parent;
        Slot *slots = state.slots; ObjectHeader **table = state.models;
        ObjectHeader **markers = state.markers, **pulses = state.pulses;
        Gte *gte = &native_gte;
        memset(ships, 0x5c, 15*sizeof *ships); memset(slots, 0x5c, 42*sizeof *slots);
        memset(parent, 0x3c, sizeof *parent);
        for (unsigned i = 0; i < 64; ++i) {
            ObjectHeader *source = i & 1 && second ? second : loaded;
            pool[i] = ship_model_instance_clone(source);
            TransformObject *transform = host(pool[i]->transform);
            transform->unknown_48 = 0x4000+i;
            transform->parent = (TransformObject *)other_value;
            if (i < 42) {
                table[i] = pool[i];
            }
        }
        for (unsigned i = 42; i < 54; ++i) {
            if (i % 3 != 2) {
                pool[i]->next = pool[i+1];
            }
        }
        for (unsigned i = 0; i < 15; ++i) {
            ships[i].cls = (i*3+scenario)%8;
            markers[i] = pool[0]; pulses[i] = pool[1];
        }
        ships[14].cls = 255; /* backed ship/marker, not a backed chain */
        u8 by_slot[16], classes[4];
        for (unsigned i = 0; i < 16; ++i) by_slot[i] = (i*5+scenario)%14;
        if (scenario % 7 == 0) by_slot[0] = 14;
        for (unsigned i = 0; i < 4; ++i) classes[i] = (scenario + (scenario%5 ? i*2 : 0))%8;
        const u8 count = scenario%17;
        const s32 split_values[] = {0,1,-7,INT32_MIN};
        const s32 split = split_values[scenario%4];
        const s32 preview = scenario%3 ? 12+(scenario&1) : 0;
        const s32 secondary = split ? (s32)(scenario%14) : INT32_MIN;
        const u16 texture_count = (u16)(scenario*517u+0x8000u);
        store = (ShipTextureStore){.count=(s16)texture_count,.palette_bank=5,.alternate_count=-17};
        state.ships = ships; state.ship_by_slot = by_slot; state.count = count;
        memcpy(state.classes, classes, 4);
        for (unsigned i = 0; i < 4; ++i) state.class_chains[i] = pool[42+i*3];
        for (unsigned i = 0; i < 8; ++i) state.class_pulses[i] = pool[54+i];
        state.marker_source = pool[62]; state.cockpit_source = split ? NULL : pool[63];
        state.cockpit = pool[0]; state.preview[0] = preview; state.preview[1] = secondary;
        state.split = split; state.textures = &store; state.gte = gte;
        for (unsigned i = 0; i < 16; ++i) state.phases[i] = (s16)(-500+i*17);
        uintptr_t cutoff = UINTPTR_MAX;
        for (heap_blk *b = main_heap; b; b = host(b->next))
            if (b->flag && (uintptr_t)host(b->block) < cutoff) cutoff = (uintptr_t)host(b->block);
        gte_reset(gte);
        for (unsigned i = 0; i < 32; ++i) {
            gte_write_data(gte,i,0x13579bdfu ^ i*0x1020304u ^ scenario);
            gte_write_ctrl(gte,i,0x2468ace0u ^ i*0x4030201u);
        }
        ship_race_models_build(&state,parent);
        emit32(c,state.saved_texture_count); emit32(c,store.palette_bank); emit32(c,store.alternate_count);
        emit(c,state.phases,sizeof state.phases);
        assert(state.cockpit == (split ? NULL : pool[63]));
        assert(filled(parent,sizeof *parent,0x3c));
        for (unsigned i = 0; i < 15; ++i) {
            emit(c,&ships[i],offsetof(Ship,handler));
            emit(c,&ships[i].flags,offsetof(Ship,unknown_169)+sizeof ships[i].unknown_169 - offsetof(Ship,flags));
            assert(filled(&ships[i].handler,sizeof ships[i].handler,0x5c));
            assert(filled(&ships[i].section,sizeof ships[i].section,0x5c));
            assert(filled(&ships[i].last_section,sizeof ships[i].last_section,0x5c));
            race_object(c,host((void *)(uintptr_t)markers[i]),parent_value,other_value);
            race_object(c,host((void *)(uintptr_t)pulses[i]),parent_value,other_value);
        }
        for (unsigned i = 0; i < 42; ++i) {
            race_object(c,host((void *)(uintptr_t)table[i]),parent_value,other_value);
            emit_fill(c,0x5c,4);
            emit_matrix(c,&slots[i].composed);
            emit_fill(c,0x5c,88);
            emit_matrix(c,&slots[i].local); emit_matrix(c,&slots[i].world);
            uintptr_t base = (uintptr_t)slots;
            bool untouched = filled(&slots[i].model,sizeof slots[i].model,0x5c);
            ObjectHeader *slot_model = slots[i].model;
            emit32(c,untouched ? PATTERN_LINK : (u32)((TransformObject *)host(slot_model->transform))->unknown_48);
            emit32(c,slot_index(&slots[i].parent,(uintptr_t)slots[i].parent,0x5c,base,42));
            emit32(c,slot_index(&slots[i].sibling,(uintptr_t)slots[i].sibling,0x5c,base,42));
            emit32(c,slot_index(&slots[i].child,(uintptr_t)slots[i].child,0x5c,base,42));
        }
        race_object(c,pool[63],parent_value,other_value);
        /* Every new allocation, including overwritten duplicate instances, in
         * address order. Header sizes/addresses vary, logical object tags do not. */
        unsigned allocations = 0;
        for (heap_blk *b = main_heap; b; b = host(b->next)) {
            if (!b->flag || (uintptr_t)host(b->block) >= cutoff) continue;
            void *payload = host(b->block);
            if (b->size == ((sizeof(ObjectHeader)+_Alignof(heap_blk)-1u)&~(_Alignof(heap_blk)-1u))) {
                emit32(c,1); race_object(c,payload,parent_value,other_value);
            } else {
                assert(b->size == ((sizeof(TransformObject)+_Alignof(heap_blk)-1u)&~(_Alignof(heap_blk)-1u)));
                TransformObject *transform = payload;
                emit32(c,2); emit32(c,transform->unknown_48);
            }
            ++allocations;
        }
        emit32(c,0); emit32(c,allocations);
        for (unsigned i = 0; i < 32; ++i) { emit32(c,gte_read_data(gte,i)); emit32(c,gte_read_ctrl(gte,i)); }
        ++race_build_calls;
        /* Selector independently covers a NULL parent and the non-reading
         * split path with a NULL source, retaining the selected source bytes. */
        for (unsigned mode = 0; mode < 4; ++mode) {
            TransformObject *transform = host(pool[63]->transform);
            transform->parent = (TransformObject *)other_value;
            ObjectHeader *selected = ship_race_cockpit_attach(mode ? NULL : pool[63],NULL,split_values[mode]);
            assert(selected == (mode ? NULL : pool[63]));
            race_object(c,pool[63],parent_value,other_value); ++cockpit_calls;
        }
    }
}


/* Preview-chain copy (801316a0) preserves a full owning allocation rather
 * than instance-clone borrowing. Palette remap (80131858) follows the
 * narrower draw stride, including zero-stride unsupported records. */
static const u8 preview_strides[24] = {
    0,12,24,12,24,20,28,24,36,0,14,14,14,26,18,30,26,38,34,50,56,14,28,40};
static unsigned preview_copy_calls, preview_remap_calls;
static size_t preview_record_bytes(const VariableRecordList *list)
{
    size_t bytes = 0; const u8 *records = host(list->records);
    for (s32 i = 0; i < list->count; ++i) {
        unsigned kind = records[bytes]; assert(kind < 24 && preview_strides[kind]);
        bytes += preview_strides[kind];
    }
    return bytes;
}
static void preview_copy_case(FILE *c, ObjectHeader *source, u32 packed_bytes)
{
    ObjectHeader saved[1024]; TransformObject transforms[1024];
    ObjectHeader *originals[1024]; unsigned count = 0;
    for (ObjectHeader *object = source; object; object = host(object->next)) {
        assert(count < 1024); originals[count] = object;
        saved[count] = *object; transforms[count] = *(TransformObject *)host(object->transform); ++count;
    }
    const u32 free_before = temp->used;
    (void)packed_bytes;
    ObjectHeader *copy = ship_model_chain_copy(temp, source);
    assert(copy && temp->used < free_before);
    unsigned allocated = 0;
    for (heap_blk *b = temp; b; b = host(b->next)) if (b->flag) ++allocated;
    assert(allocated == 1);
    ObjectHeader *object = copy;
    for (unsigned i = 0; i < count; ++i) {
        assert(object && !memcmp(originals[i],&saved[i],sizeof saved[i]));
        TransformObject *transform = host(object->transform);
        const size_t table_bytes = ((object->list.vertex_count+2u)&~1u)*6;
        const size_t record_bytes = preview_record_bytes(&object->list);
        assert(object != originals[i] && object->transform != originals[i]->transform);
        assert(object->list.table != originals[i]->list.table && object->list.records != originals[i]->list.records);
        assert(!memcmp(transform,&transforms[i],sizeof *transform));
        assert(!memcmp(host(originals[i]->transform),&transforms[i],sizeof *transform));
        assert(!memcmp(host(object->list.table),host(originals[i]->list.table),table_bytes));
        assert(!memcmp(host(object->list.records),host(originals[i]->list.records),record_bytes));
        const u8 *arena = (const u8 *)temp;
        const void *owners[] = {object,transform,host(object->list.table),host(object->list.records)};
        for (unsigned j = 0; j < 4; ++j)
            assert((const u8 *)owners[j] > arena &&
                   ((const u8 *)owners[j] < arena+free_before+sizeof *temp ||
                    (j == 3 && !record_bytes && (const u8 *)owners[j] == arena+free_before+sizeof *temp)));
        emit(c,&object->list,24); emit(c,transform,68); emit(c,&transform->unknown_48,8);
        emit(c,host(object->list.table),table_bytes);
        if (record_bytes) emit(c,host(object->list.records),record_bytes);
        /* Source-identity parent links are copied, not reparented to copied
         * transforms. The equality above includes NULL/external/internal links. */
        u32 parent = transform->parent ? 1 : 0;
        for (unsigned j = 0; j < count; ++j)
            if (transform->parent == originals[j]->transform) parent = j+2;
        emit32(c,parent);
        VariableRecordTableEntry *table = host(object->list.table);
        table[0].component_0_or_depth ^= 0x1234;
        assert(memcmp(table,host(originals[i]->list.table),table_bytes));
        table[0].component_0_or_depth ^= 0x1234;
        if (record_bytes) {
            u8 *records = host(object->list.records); records[1] ^= 0x80;
            assert(memcmp(records,host(originals[i]->list.records),record_bytes)); records[1] ^= 0x80;
        }
        object = host(object->next);
    }
    assert(!object); emit32(c,count);
    release(temp,copy);
    assert(!temp->flag && !temp->next && temp->used == free_before);
    ++preview_copy_calls;
}
static void preview_chain_cases(FILE *c)
{
    static const u8 kinds[] = {1,2,3,4,5,6,7,8,10,11,12,13,14,15,16,17,18,19,20,21,22,23};
    static const s16 counts[] = {0,-1,INT16_MIN,1,22,33};
    static const u8 vertices[] = {0,1,2,127,254,255};
    for (unsigned n = 0; n < 144; ++n) {
        arenas_size(0x20000);
        ObjectHeader objects[3]; TransformObject transforms[3];
        VariableRecordTableEntry tables[3][256]; _Alignas(VariableRecord) u8 records[3][2048];
        ObjectHeader *source[3]; u32 packed = 0;
        unsigned length = 1+n%3;
        for (unsigned i = 0; i < length; ++i) {
            const s16 count = counts[(n+i)%6];
            const u8 vertex_count = vertices[(n/6+i)%6];
            const unsigned table_bytes = ((vertex_count+2u)&~1u)*6;
            unsigned bytes = 0;
            source[i] = &objects[i]; TransformObject *transform = &transforms[i];
            VariableRecordTableEntry *table = tables[i]; u8 *record = records[i];
            memset(source[i],0x5c,sizeof *source[i]); memset(transform,0x6d,sizeof *transform);
            source[i]->list.vertex_count = vertex_count; source[i]->list.count = count;
            for (unsigned j = 0; j < table_bytes; ++j) ((u8 *)table)[j] = n*17+i*29+j*31;
            for (s32 j = 0; j < count; ++j) {
                unsigned kind = kinds[(j+n)%sizeof kinds], stride = preview_strides[kind];
                for (unsigned k = 0; k < stride; ++k) record[bytes+k] = n*7+j*13+k*17;
                record[bytes] = kind; bytes += stride;
            }
            /* Retail's next header must admit word stores. Extended records
             * can have a two-byte remainder; close it with one kind-10 record
             * before a following header, not invented padding. */
            if (i+1 < length && (bytes & 2)) {
                memset(record+bytes,0x37,14); record[bytes] = 10; bytes += 14;
                ++source[i]->list.count;
            }
            source[i]->transform = transform; source[i]->list.table = table;
            source[i]->list.records = (VariableRecord *)record;
            transform->parent = i ? &transforms[i-1] : n&1 ? &native_parent : NULL;
            if (i) source[i-1]->next = source[i];
            source[i]->next = NULL;
            packed += 40+80+table_bytes+bytes;
        }
        assert(packed < 16384); preview_copy_case(c,source[0],packed);
    }
    /* Complete actually decoded embedded-model allocations, not only the
     * manually constructed full-dialect chain above. */
    const unsigned entries[] = {20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,37,40};
    for (unsigned n = 0; n < sizeof entries/sizeof *entries; ++n) {
        arenas_size(0x20000); open_package(); while (CURSOR > entries[n]) skip();
        s32 bytes; ObjectHeader *source = load(NULL,0,NULL,1,0,3,&bytes);
        assert(source && bytes > 0);
        /* Archive source is in temp; copy goes to main instead. The helper
         * expects an initially empty destination temp, so swap named owners. */
        heap_blk *source_heap = temp; temp = main_heap; main_heap = source_heap;
        preview_copy_case(c,source,bytes);
        source_heap = temp; temp = main_heap; main_heap = source_heap;
    }
    assert(ship_model_chain_copy(NULL,NULL) == NULL);
}
static void preview_palette_cases(FILE *c)
{
    static const u8 kinds[] = {1,2,3,4,5,6,7,8,0,9,10,11,23,255};
    static const s16 origins[6][2] = {{0,0},{INT16_MIN,INT16_MAX},{INT16_MAX,INT16_MIN},
                                     {INT16_MAX,INT16_MAX},{INT16_MIN,INT16_MIN},{16,-8}};
    static const u16 edges[] = {0,15,16,63,64,511,512,1023,0x7fff,0x8000,0xffff};
    VariableRecordList local_list; _Alignas(VariableRecord) u8 storage[160];
    TexturePositionPair positions[64];
    ShipTextureStore store = {.textures = (QuadTextureResource **)texture_table,
        .capacity=32,.alternate_palettes=positions,.alternate_capacity=64};
    VariableRecordList *list = &local_list; u8 *records = storage;
    for (unsigned n = 0; n < 840; ++n) {
        for (unsigned i = 0; i < 64; ++i) {
            positions[i].palette_x = edges[(n+i)%11]; positions[i].palette_y = edges[(n/11+i)%11];
        }
        QuadTextureResource texture_before[32];
        for (unsigned i = 0; i < 32; ++i) {
            textures[i].pixel_x = (s16)edges[(n+i*3)%11];
            textures[i].pixel_y = (s16)edges[(n/3+i*5)%11];
        }
        memcpy(texture_before,textures,sizeof texture_before);
        TexturePositionPair positions_before[64]; memcpy(positions_before,positions,sizeof positions_before);
        memset(list,0x6d,sizeof *list); memset(records,0x5c,160);
        const unsigned kind = kinds[n%sizeof kinds];
        const unsigned stride = kind < 9 ? preview_strides[kind] : 0;
        const s16 count = n%19==0 ? INT16_MIN : n%17==0 ? -1 : n%13==0 ? 0 : 3;
        for (unsigned i = 0; i < 3; ++i) {
            u8 *record = records+i*stride;
            record[0] = kind; record[1] = n+i*17;
            ship_asset_put16(record+2,24+(n+i)%8);
        }
        list->count = count;
        list->records = (VariableRecord *)records;
        const s16 base = origins[(n/sizeof kinds)%6][0], target = origins[(n/sizeof kinds)%6][1];
        const VariableRecordList before = *list;
        /* Lazy owner reads: unsupported/empty records need no texture store. */
        ship_model_palette_remap(list,base,target,kind==2 || kind==4 ? &store : NULL);
        assert(!memcmp(list,&before,sizeof before));
        assert(!memcmp(textures,texture_before,sizeof texture_before));
        assert(!memcmp(positions,positions_before,sizeof positions_before));
        emit(c,records,160); ++preview_remap_calls;
    }
}

int main(int argc, char **argv)
{
    test_assets_require("check-modern-models", (const char *const[]){"files/WIPEOUT3/TRACKM01.PBP", NULL});
    assert(argc == 2); initialize(); FILE *capture = fopen(argv[1], "wb"); assert(capture);
    unsigned cases = 0;
    for (unsigned embedded = 0; embedded < 2; ++embedded)
        for (unsigned mirror = 0; mirror < 2; ++mirror)
            for (unsigned semi = 0; semi < 2; ++semi)
                for (s16 base = -2; base <= 4; base += 3)
                    for (unsigned named = 0; named < 2; ++named) {
                        arenas(); unsigned size = synthetic(embedded, semi);
                        if (named) {
                            FILE *file = fopen(model_path, "wb"); assert(file);
                            assert(fwrite(wire, size, 1, file) == 1 && fclose(file) == 0);
                        }
                        s32 length;
                        ObjectHeader *objects = load(named ? NULL : wire, size,
                            named ? "c:\\WIPEOUT3\\MODEL.BIN" : NULL, embedded, mirror, base, &length);
                        assert(objects && length == (s32)size);
                        snapshot(capture, objects, length, embedded); operations(capture, objects, embedded);
                        release(main_heap, objects); ++cases;
                        assert(!main_heap->flag && !main_heap->next && main_heap->used == MAIN_BYTES - sizeof *main_heap);
                    }
    const unsigned entries[] = {20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,37,40};
    for (unsigned n = 0; n < sizeof entries / sizeof *entries; ++n)
        for (unsigned buffered = 0; buffered < 2; ++buffered) {
            arenas(); open_package(); while (CURSOR > entries[n]) skip();
            const u8 *source = NULL; u32 size = 0;
            if (buffered) {
                source = ship_archive_entry(1); size = ship_archive_entry_size(); ship_archive_next();
            }
            s32 length; ObjectHeader *objects = load(source, size, NULL, 1, 0, 3, &length);
            assert(objects && length > 0); snapshot(capture, objects, length, 1); operations(capture, objects, 1);
            heap_blk *owner = buffered ? main_heap : temp;
            assert((u8 *)objects > (u8 *)owner && (u8 *)objects < (u8 *)owner + (buffered ? MAIN_BYTES : TEMP_BYTES));
            release(owner, objects); if (source) release(temp, (void *)source); ++cases;
            assert(!main_heap->flag && !main_heap->next && main_heap->used == MAIN_BYTES - sizeof *main_heap);
        }
    racer_clone_cases(capture);
    assert(racer_clones);
    droid_reset_cases(capture);
    assert(droid_resets && droid_restarts);
    record_pulse_cases(capture);
    texture_stamp_cases(capture);
    race_build_cases(capture);
    preview_chain_cases(capture);
    preview_palette_cases(capture);
    assert(fclose(capture) == 0);
    free(temp); free(main_heap); free(wire); free(textures);
    char target[1400]; snprintf(target, sizeof target, "%s/TRACKM01.PBP", directory);
    assert(unlink(target) == 0 && unlink(model_path) == 0 && rmdir(directory) == 0 && rmdir(root) == 0 && rmdir(temporary) == 0);
    printf("models: %u full/bare/all-kind/file/buffer/real-ship archive cases passed, pointer=%zu\n", cases, sizeof(void *));
    printf("model instances: %u primitive sizes, %u origins (%u fatal/out-of-table skipped), %u pair bounds, %u clones, %u chain attaches\n",
           byte_calls, origin_calls, origin_skips, bounds_calls, clone_calls, chain_calls);
    printf("racer model clones: %u calls, %u cloned entries\n", racer_clone_calls, racer_clones);
    printf("rescue droid: %u resets (%u droid clones), %u animation resets, %u channel restarts\n",
           droid_reset_calls, droid_resets, droid_animation_calls, droid_restarts);
    printf("model record pulses: %u shade, %u light, %u texture rebase calls\n", shade_calls, light_calls, rebase_calls);
    printf("model texture stamps: %u calls, %u gated off\n", stamp_calls, stamp_skips);
    printf("race model construction: %u calls and %u independent cockpit selections\n", race_build_calls, cockpit_calls);
    printf("preview model copies: %u chains; palette remap: %u calls\n", preview_copy_calls, preview_remap_calls);
    return 0;
}
