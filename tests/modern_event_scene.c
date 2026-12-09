/* Original EXE bodies, no native bindings or action substitutions. Host pointer
 * identities are compared semantically; new alignment padding is not PS1 RAM. */
#include "event_scene.h"
#include "asset.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "heap.h"
static void *temp, *main_heap;
static ShipEventScene scene;
static ShipSoundSpatial spatial;
static Gte native_gte;

enum { COUNT = 20, SECTION_COUNT = 4, RECORD_BYTES = 320 };
static EventScript *scripts;
static ObjectHeader *objects;
static TransformObject *transforms;
static Section *sections;
static TrackObject *tracks;
static int16_t (*indices)[4];
static VariableRecordTableEntry (*tables)[8];
static uint8_t (*primitives)[RECORD_BYTES], (*streams)[64];
static BackdropState *backdrop;
static ShipAnimationAssets animations;
static ShipCircuitResources circuit;
static TrackObject *track_links[4];
static FILE *output;
static unsigned operations;
static void word(uint32_t value)
{
    uint8_t bytes[4]; ship_asset_put32(bytes, value);
    assert(fwrite(bytes, sizeof bytes, 1, output) == 1);
}
static void raw(const void *data, size_t size)
{
    assert(fwrite(data, size, 1, output) == 1);
}
static void *link(unsigned kind, unsigned i)
{
    return kind == 0 ? (void *)&scripts[i] : kind == 1 ? (void *)&objects[i]
         : kind == 2 ? (void *)&transforms[i] : kind == 3 ? (void *)&sections[i] : (void *)&tracks[i];
}
static uint32_t identity(unsigned kind, const void *pointer)
{
    if (!pointer) return 0;
    unsigned count = kind < 3 ? COUNT : SECTION_COUNT;
    for (unsigned i = 0; i < count; ++i) if (pointer == link(kind, i)) return i + 1;
    fprintf(stderr, "unexpected identity kind=%u pointer=%p\n", kind, pointer); abort();
}
static void reset_heap(void)
{
    memset(temp, 0x5b, 0x20000); memset(main_heap, 0x5b, 0x20000);
    ship_heap_init(temp, 0x20000, main_heap, 0x20000);
}
static Gte *gte_state(void)
{
    return &native_gte;
}
static void geometry(unsigned variant)
{
    memset(objects, 0, COUNT * sizeof *objects);
    memset(scripts, 0, COUNT * sizeof *scripts);
    memset(transforms, 0, COUNT * sizeof *transforms);
    memset(sections, 0, SECTION_COUNT * sizeof *sections);
    memset(tracks, 0, SECTION_COUNT * sizeof *tracks);
    memset(primitives, 0, COUNT * sizeof *primitives);
    memset(streams, 0, COUNT * sizeof *streams);
    memset(&circuit, 0, sizeof circuit);
    circuit.circuit.section_count = SECTION_COUNT;
    circuit.circuit.sections = sections;
    circuit.objects = track_links; circuit.object_count = SECTION_COUNT;
    for (unsigned i = 0; i < SECTION_COUNT; ++i) {
        sections[i].next = link(3, (i + 1) % SECTION_COUNT);
        sections[i].prev = link(3, (i + SECTION_COUNT - 1) % SECTION_COUNT);
        sections[i].visibility_stamp = 0x1230 + i;
        sections[i].pos[0] = variant == 2 ? (int32_t)(0x7fffff00u + i * 128u) : (int32_t)i * 2048;
        sections[i].pos[1] = variant == 3 ? (int32_t)(i * 0x100000u) : -(int32_t)i * 321;
        sections[i].pos[2] = variant == 1 ? 0 : (int32_t)i * -1536;
        sections[i].object_count = 4;
        sections[i].objects = indices[i];
        for (unsigned j = 0; j < 4; ++j) indices[i][j] = (int16_t)((i + j) % 4);
        ship_track_object_set_stamp(&tracks[i], 0x4320 + i);
        tracks[i].x = variant == 2 && !(i & 1) ? 0 : sections[i].pos[0];
        tracks[i].y = variant == 3 ? (int32_t)(0x80000000u + i * 40000u) : sections[i].pos[1];
        tracks[i].z = sections[i].pos[2];
        track_links[i] = link(4, i);
    }
    for (unsigned i = 0; i < COUNT; ++i) {
        objects[i].transform = link(2, i);
        objects[i].next = i + 1 < COUNT ? link(1, i + 1) : NULL;
        scripts[i].obj = link(1, i);
        transforms[i].local_tx = sections[i % 4].pos[0];
        transforms[i].local_ty = sections[i % 4].pos[1];
        transforms[i].local_tz = sections[i % 4].pos[2];
        scripts[i].stream[0] = streams[i];
    }
    Gte *g = gte_state(); memset(g, 0, sizeof *g);
    for (unsigned i = 0; i < 32; ++i) {
        gte_write_data(g, i, 0x5b329400u + i * 0x10321u);
        gte_write_ctrl(g, i, 0x83b6a100u + i * 0x13421u);
    }
}
static void opcode(unsigned i, unsigned *cursor, unsigned op, uint32_t value)
{
    static const unsigned strides[14] = {0,9,9,1,1,1,1,17,17,13,13,9,5,17};
    uint8_t *at = streams[i] + *cursor; at[0] = op;
    for (unsigned j = 0; j < 4; ++j) ship_asset_put32(at + 1 + j * 4, value + j * 17);
    *cursor += strides[op];
}
static void capture_scene(int count)
{
    ShipEventRenderState *states = scene.states;
    ScriptValue *sources = scene.sources;
    ShipEventEmitter *emitters = scene.emitters.entries;
    word((uint16_t)scene.source_count); word((uint16_t)scene.emitters.count);
    for (int i = 0; i < count; ++i) {
        word((uint16_t)states[i].index); word((uint16_t)states[i].slot); word(states[i].flags);
        word(states[i].flags & 2 ? identity(3, states[i].target.section)
                                 : identity(4, states[i].target.object));
    }
    for (unsigned i = 0; i < 20; ++i) {
        word(identity(0, sources[i].script)); word(sources[i].value);
    }
    for (unsigned i = 0; i < 16; ++i) {
        word(emitters[i].kind); word(identity(0, emitters[i].script));
        raw(emitters[i].offset, sizeof emitters[i].offset); word(emitters[i].unknown_14);
    }
    raw(spatial.slot, sizeof spatial.slot);
    raw(spatial.source, sizeof spatial.source);
    for (unsigned i = 0; i < 32; ++i) { word(gte_read_data(gte_state(), i)); word(gte_read_ctrl(gte_state(), i)); }
}
static void nearest_cases(void)
{
    static const int16_t counts[] = {-1,0,1,4};
    static const int32_t positions[][3] = {{0,0,0}, {INT32_MIN,0,0},
        {INT32_MAX,INT32_MIN,INT32_MIN}, {19999,0,19999}, {20000,0,0},
        {-19999,INT32_MAX,0}, {0,INT32_MIN,-20000}};
    geometry(0);
    for (unsigned c = 0; c < sizeof counts / sizeof *counts; ++c)
        for (unsigned p = 0; p < sizeof positions / sizeof *positions; ++p) {
            if (counts[c] <= 0 && p) continue;
            sections[0].object_count = counts[c]; indices[0][0] = 3;
            indices[0][1] = 2; indices[0][2] = 1; indices[0][3] = 0;
            TrackObject *found;
            found = ship_circuit_nearest_object(&circuit, positions[p], &sections[0]);
            word(identity(4, found)); ++operations;
        }
}
static void scene_cases(void)
{
    static const int counts[] = {0,1,6,20};
    for (unsigned variant = 0; variant < 4; ++variant)
        for (unsigned mode = 0; mode < 4; ++mode)
            for (unsigned c = 0; c < sizeof counts / sizeof *counts; ++c) {
                int count = counts[c];
                if (!count && (variant || mode)) continue;
                reset_heap(); geometry(variant);
                for (int i = 0; i < count; ++i) {
                    unsigned cursor = 0, kind = mode == 0 ? (unsigned)i % 6 : mode == 1 ? 3 : mode == 2 ? 1 : 4;
                    if (kind == 1 || kind == 5) opcode(i, &cursor, 8, 20);
                    if (kind == 2 || kind == 3 || kind == 5) opcode(i, &cursor, 12, kind == 2 ? 20 : 21u + (unsigned)i * 31);
                    if (kind == 4 || kind == 5) opcode(i, &cursor, 13, 1u + (unsigned)i % 3);
                    if (cursor) { opcode(i, &cursor, 3, 0); scripts[i].active[0] = (int16_t)cursor; }
                }
                EventScript before[COUNT]; memcpy(before, scripts, sizeof before);
                uint8_t immutable_streams[COUNT][64]; memcpy(immutable_streams, streams, sizeof immutable_streams);
                memset(&scene, 0x5b, sizeof scene); memset(&spatial, 0x5b, sizeof spatial);
                for (unsigned i = 0; i < 16; ++i) scene.emitters.entries[i].script = NULL;
                animations.scripts = scripts; animations.count = (int16_t)count;
                const void *previous = NULL;
                for (unsigned visit = 0; visit < 2; ++visit) {
                    ship_event_scene_build(&scene, &animations, &circuit, &spatial, &native_gte, temp);
                    const void *table = scene.states;
                    assert(scene.states && (uintptr_t)scene.states % _Alignof(ShipEventRenderState) == 0);
#if UINTPTR_MAX > UINT32_MAX
                    assert((uintptr_t)scene.states > UINT32_MAX);
#endif
                    assert(table && table != previous); previous = table;
                    ++operations; capture_scene(count);
                    assert(!memcmp(before, scripts, sizeof before));
                    assert(!memcmp(immutable_streams, streams, sizeof immutable_streams));
                }
            }
}
static void capture_backdrop(void)
{
    raw(backdrop, 7 * 4);
    for (unsigned i = 0; i < 4; ++i) { assert(!backdrop->sprites[i] && !backdrop->objects[i]); }
    raw(backdrop->groups, sizeof backdrop->groups); raw(backdrop->flags, sizeof backdrop->flags);
}
static void fountain_geometry(unsigned kind, unsigned leading, unsigned variant)
{
    static const uint8_t strides[9] = {0,12,24,12,24,20,28,24,36};
    for (unsigned i = 0; i < COUNT; ++i) {
        uint8_t *record = primitives[i];
        for (unsigned type = 1; type <= leading; ++type) {
            record[0] = type; record[1] = 0; record += strides[type];
        }
        record[0] = kind; record[1] = 2;
        unsigned offset = kind == 3 || kind == 7 ? 4 : 16;
        for (unsigned j = 0; j < 4; ++j) record[offset + j] = (uint8_t)((j * 2 + variant) % 8);
        objects[i].list.count = (int16_t)(leading + 1);
        objects[i].list.records = (VariableRecord *)primitives[i]; objects[i].list.table = tables[i];
        for (unsigned j = 0; j < 8; ++j) {
            tables[i][j].component_0_or_depth = (int16_t)(0x8000u + j * 777u + i);
            tables[i][j].component_1_or_tpage = (int16_t)(0x7fffu - j * 431u - i);
            tables[i][j].component_2_or_clut = (int16_t)(j * 43u - 171u - i);
        }
        transforms[i].local_tx = variant & 2 ? INT32_MAX - 30 : 1000 + (int32_t)i;
        transforms[i].local_ty = variant & 2 ? INT32_MIN + 40 : -2000 - (int32_t)i;
        transforms[i].local_tz = 3000 + (int32_t)i;
    }
}
static void reset_backdrop(unsigned count)
{
    memset(backdrop, 0x5b, sizeof *backdrop); backdrop->group_count = (int32_t)count;
    for (unsigned i = 0; i < 4; ++i) { backdrop->sprites[i] = NULL; backdrop->objects[i] = NULL; }
}
static void fountain_cases(void)
{
    static const unsigned kinds[] = {3,4,7,8};
    for (unsigned k = 0; k < 4; ++k) for (unsigned lead = 0; lead < 8; ++lead)
        for (unsigned variant = 0; variant < 4; ++variant) {
            geometry(0); fountain_geometry(kinds[k], lead, variant);
            ObjectHeader objects_before[COUNT]; memcpy(objects_before, objects, sizeof objects_before);
            VariableRecordTableEntry tables_before[COUNT][8]; memcpy(tables_before, tables, sizeof tables_before);
            uint8_t primitives_before[COUNT][RECORD_BYTES]; memcpy(primitives_before, primitives, sizeof primitives_before);
            for (unsigned count = 0; count < 4; ++count) {
                reset_backdrop(count);
                ship_effect_fountain_register(backdrop, &objects[variant]);
                ++operations; capture_backdrop();
                assert(!memcmp(objects_before, objects, sizeof objects_before));
                assert(!memcmp(tables_before, tables, sizeof tables_before));
                assert(!memcmp(primitives_before, primitives, sizeof primitives_before));
            }
        }
}
static void lookup_cases(void)
{
    static const char *const names[6] = {"FX10", "FX1", "FX2", "FX10_EXTRA", "FX", "fx"};
    static const char *const queries[] = {"", "FX", "FX1", "FX10", "FX10_EXTRA", "FX100", "FX2", "fx", "Fx", "\xff"};
    for (unsigned reversed = 0; reversed < 2; ++reversed) {
        geometry(0);
        for (unsigned i = 0; i < 6; ++i) {
            strcpy(objects[i].list.name, names[i]);
            objects[i].next = reversed ? (i ? link(1, i - 1) : NULL) : (i < 5 ? link(1, i + 1) : NULL);
        }
        ObjectHeader before[COUNT]; memcpy(before, objects, sizeof before);
        for (unsigned head = 0; head <= 6; ++head) for (unsigned q = 0; q < sizeof queries / sizeof *queries; ++q) {
            if (head == 6 && q) continue;
            const char *query = head == 6 ? NULL : queries[q]; ObjectHeader *found;
            found = ship_object_prefix_find(head == 6 ? NULL : &objects[head], query);
            word(identity(1, found)); ++operations;
            assert(!memcmp(before, objects, sizeof before));
        }
    }
}
static void register_cases(void)
{
    for (unsigned mask = 0; mask < 16; ++mask) {
        geometry(0); fountain_geometry(4, 3, mask % 4);
        for (unsigned i = 0; i < 4; ++i) {
            snprintf(objects[i].list.name, 16, mask & (1u << i) ? "FOUNTAIN_%u" : "MISSING_%u", i + 4);
        }
        strcpy(objects[4].list.name, mask & 1 ? "FOUNTAIN_4X" : "OTHER");
        strcpy(objects[5].list.name, "fountain_5");
        for (unsigned existing = 0; existing <= (mask != 15); ++existing) {
            reset_backdrop(existing);
            ship_effect_fountains_register(backdrop, scripts, 6);
            ++operations; capture_backdrop();
        }
    }
    reset_backdrop(2);
    ship_effect_fountains_register(backdrop, NULL, 0);
    ++operations; capture_backdrop();
}
int main(int argc, char **argv)
{
    assert(argc == 2); output = fopen(argv[1], "wb"); assert(output);
    scripts = malloc(COUNT * sizeof *scripts); objects = malloc(COUNT * sizeof *objects);
    transforms = malloc(COUNT * sizeof *transforms); sections = malloc(SECTION_COUNT * sizeof *sections);
    tracks = malloc(SECTION_COUNT * sizeof *tracks); indices = malloc(SECTION_COUNT * sizeof *indices);
    tables = malloc(COUNT * sizeof *tables); primitives = malloc(COUNT * sizeof *primitives);
    streams = malloc(COUNT * sizeof *streams); backdrop = malloc(sizeof *backdrop);
    temp = malloc(0x20000); main_heap = malloc(0x20000);
    assert(scripts && objects && transforms && sections && tracks && indices && tables && primitives && streams && backdrop && temp && main_heap);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)scripts > UINT32_MAX && (uintptr_t)objects > UINT32_MAX && (uintptr_t)backdrop > UINT32_MAX);
#endif
    nearest_cases(); scene_cases(); fountain_cases(); lookup_cases(); register_cases();
    printf("event scene: %u original/native operations; native section/object ownership, real heap/spatial state, full GTE, fountain geometry and prefix lookup\n", operations);
    assert(fclose(output) == 0);
    free(main_heap); free(temp); free(backdrop); free(streams); free(primitives); free(tables);
    free(indices); free(tracks); free(sections); free(transforms); free(objects); free(scripts);
    return 0;
}
