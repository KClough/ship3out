/* Independent original instructions versus native owners. No native bindings,
 * shadow calls, replaced actions or timing/parity-policy changes. */
#include "event_lifecycle.h"
#include "event_data.h"
#include "asset.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { COUNT = 6, STREAM_BYTES = 65664, CENTER = 32784, TAIL_BYTES = 96 };
typedef struct { ObjectHeader object; uint8_t tail[TAIL_BYTES]; } Model;
static EventScript *scripts;
static Model *objects, *saved;
static TransformObject *transforms;
static uint8_t *materials, *streams;
static ShipAnimationAssets assets;
static ShipAnimationCopy copies[COUNT];
static EventScript saved_states[COUNT];
static ShipEventEmitters emitters;
static ShipSoundSpatial spatial;
static ShipSoundGeometry geometry;
static ScriptValue sources[20];
static FILE *output;
static unsigned operations, captures;

static void word(uint32_t value)
{
    uint8_t bytes[4]; ship_asset_put32(bytes, value);
    assert(fwrite(bytes, sizeof bytes, 1, output) == 1);
}
static void bytes(const void *data, size_t size)
{
    assert(fwrite(data, size, 1, output) == 1);
}
static EventScript *script_link(unsigned i)
{
    return &scripts[i];
}
static ObjectHeader *object_link(unsigned i)
{
    return &objects[i].object;
}
static unsigned identity(const void *pointer, unsigned kind)
{
    if (!pointer) return 0;
    for (unsigned i = 0; i < COUNT; ++i) {
        const void *at = kind == 0 ? (const void *)&scripts[i]
                       : kind == 1 ? (const void *)&objects[i]
                       : kind == 2 ? (const void *)&transforms[i] : materials + i * 64;
        if (pointer == at) return i + 1;
    }
    abort();
}
static void prepare_scripts(void)
{
    memset(scripts, 0xa5, COUNT * sizeof *scripts);
    memset(streams, 1, COUNT * STREAM_BYTES);
    for (unsigned i = 0; i < COUNT; ++i) {
        scripts[i].obj = object_link(i);
        for (unsigned channel = 0; channel < 6; ++channel) {
            scripts[i].active[channel] = 0;
            scripts[i].stream[channel] = streams + channel * STREAM_BYTES + CENTER;
        }
    }
}
static void opcode(unsigned channel, int position, uint8_t op, uint32_t value)
{
    uint8_t *at = streams + channel * STREAM_BYTES + CENTER + position;
    *at = op;
    ship_asset_put32(at + 1, value);
    ship_asset_put32(at + 5, value ^ 0x80000000u);
    ship_asset_put32(at + 9, value ^ 0x7fffffffu);
    ship_asset_put32(at + 13, value ^ 0xffffffffu);
}
static void emitter_begin(int16_t count)
{
    memset(&emitters, 0x5b, sizeof emitters);
    emitters.count = count;
    for (unsigned i = 0; i < 16; ++i) emitters.entries[i].script = i % 3 ? script_link(i % COUNT) : NULL;
}
static void emitter_capture(void)
{
    word((uint16_t)emitters.count);
    const ShipEventEmitter *table = emitters.entries;
    for (unsigned i = 0; i < 16; ++i) {
        word(table[i].kind); word(identity(table[i].script, 0));
        for (unsigned axis = 0; axis < 3; ++axis) word(table[i].offset[axis]);
        word(table[i].unknown_14);
    }
    ++captures;
}
static void scans(void)
{
    static const uint32_t values[] = {0, 20, 21, 255, 256, 0x7fffffff, 0x80000000, 0xffffffff};
    for (unsigned channel = 0; channel < 6; ++channel)
        for (unsigned value = 0; value < sizeof values / sizeof *values; ++value)
            for (unsigned term = 0; term < 5; ++term) {
                prepare_scripts();
                for (unsigned c = 0; c < 6; ++c) scripts[0].active[c] = c == channel ? 64 : (c & 1 ? -1 : 0);
                opcode(channel, 0, 12, values[value]);
                opcode(channel, 5, term ? (uint8_t)(term + 2) : 8, 0x12345678);
                opcode(channel, term ? 6 : 22, 13, 3);
                opcode(channel, term ? 23 : 39, 12, 28);
                opcode(channel, term ? 28 : 44, 3, 0);
                uint8_t before[64];
                memcpy(before, streams + channel * STREAM_BYTES + CENTER, sizeof before);
                word((uint32_t)ship_event_sound_slot(&scripts[0]));
                word(ship_event_classify(&scripts[0]));
                operations += 2; captures += 2;
                assert(memcmp(before, streams + channel * STREAM_BYTES + CENTER, sizeof before) == 0);
            }
    /* Cross-channel first match and combined flags, with negative/zero channels. */
    prepare_scripts();
    scripts[0].active[0] = -1;
    for (unsigned c = 1; c < 6; ++c) {
        scripts[0].active[c] = 18;
        opcode(c, 0, c == 1 ? 8 : c == 2 ? 13 : 12, c == 3 ? 20 : 99);
        opcode(c, c <= 2 ? 17 : 5, 3, 0);
    }
    word((uint32_t)ship_event_sound_slot(&scripts[0])); word(ship_event_classify(&scripts[0]));
    operations += 2; captures += 2;
}
static void emitter_cases(void)
{
    static const int16_t counts[] = {0, 14, 15, 16, 17, INT16_MAX};
    for (unsigned initial = 0; initial < sizeof counts / sizeof *counts; ++initial) {
        prepare_scripts(); emitter_begin(counts[initial]);
        for (unsigned c = 0; c < 6; ++c) {
            scripts[0].active[c] = c % 3 == 0 ? 35 : c % 3 == 1 ? -1 : 0;
            opcode(c, 0, 13, c == 0 ? 0 : 0xffffffff);
            opcode(c, 17, 13, c + 1); opcode(c, 34, 3, 0);
        }
        ship_event_emitters_register(&emitters, &scripts[0]);
        ++operations; emitter_capture();
    }
    /* Only registration advances a terminator past the bound. At 32767 this
     * wraps to -32768, discovers a real emitter, then eventually exits at 32767. */
    prepare_scripts(); emitter_begin(0);
    scripts[0].active[0] = INT16_MAX;
    uint8_t *stream = streams + CENTER;
    stream[0] = 3;
    opcode(0, INT16_MIN, 13, 0x87654321);
    int position = INT16_MIN + 17;
    for (unsigned i = 0; i < 5; ++i) { opcode(0, position, 12, 20); position += 5; }
    for (unsigned i = 0; i < 7277; ++i) { stream[position] = 1; position += 9; }
    assert(position == INT16_MAX);
    ship_event_emitters_register(&emitters, &scripts[0]);
    ++operations; emitter_capture();
}
static void model_prepare(unsigned i)
{
    memset(&objects[i], 0x5b, sizeof objects[i]);
    memset(&saved[i], 0xa5, sizeof saved[i]);
    ObjectHeader *live = &objects[i].object, *copy = &saved[i].object;
    snprintf(live->list.name, sizeof live->list.name, "FX%u", i);
    snprintf(copy->list.name, sizeof copy->list.name, "SAVE%u", i);
    live->list.count = copy->list.count = 1;
    live->list.table = copy->list.table = NULL;
    live->list.records = (VariableRecord *)(materials + ((i + 1) % COUNT) * 64);
    copy->list.records = (VariableRecord *)(materials + i * 64);
    live->transform = &transforms[(i + 1) % COUNT]; copy->transform = &transforms[i];
    live->next = copy->next = object_link((i + 1) % COUNT);
    memset(materials + i * 64, 0x5b, 64);
    materials[i * 64] = (uint8_t[]){1, 2, 3, 4, 5, 8}[i];
    memset(&transforms[i], 0x6b, sizeof transforms[i]);
    transforms[i].local_tx = 1000 + i * 17;
    transforms[i].local_ty = -2000 - (int32_t)i * 19;
    transforms[i].local_tz = 3000 + i * 23;
    transforms[i].parent = NULL;
}
static void script_capture(const EventScript *script)
{
    bytes(script, 4); word(identity(script->obj, 1));
    bytes(script->matrix, sizeof script->matrix); bytes(&script->base, sizeof script->base);
    /* Retail +0x68..+0x6f, retired in M: the 0xa5 the scripts were prepared with. */
    uint8_t retired[8]; memset(retired, 0xa5, sizeof retired);
    bytes(retired, sizeof retired); word((uint32_t)script->unknown_70);
    bytes(script->active, sizeof script->active); bytes(script->pos, sizeof script->pos);
    bytes(script->counter, sizeof script->counter); bytes(script->counter_pad, sizeof script->counter_pad);
    bytes(script->last, sizeof script->last); bytes(script->pending, sizeof script->pending);
    bytes(script->pending_pad, sizeof script->pending_pad);
}
static void restore_capture(void)
{
    word(event_updates_active); word(assets.pending);
    for (unsigned i = 0; i < COUNT; ++i) {
        script_capture(&scripts[i]);
        ObjectHeader *object = &objects[i].object;
        bytes(object->list.name, sizeof object->list.name);
        word(object->list.vertex_count); word(object->list.unknown_11);
        word((uint16_t)object->list.count); word((uint32_t)object->list.xz_radius);
        assert(object->list.table == NULL);
        word(identity(object->list.records, 3)); word(identity(object->transform, 2));
        word(identity(object->next, 1)); bytes(objects[i].tail, sizeof objects[i].tail);
        bytes(&transforms[i], offsetof(TransformObject, dirty_pad) + sizeof transforms[i].dirty_pad);
        assert(transforms[i].parent == NULL);
        word((uint32_t)transforms[i].unknown_48); word((uint32_t)transforms[i].unknown_4c);
        bytes(materials + i * 64, 64);
    }
    for (unsigned row = 0; row < 32; ++row) {
        word((uint32_t)spatial.source[row].sample); word((uint32_t)spatial.source[row].gain);
        bytes(&geometry.positions[row], sizeof geometry.positions[row]);
    }
    ++captures;
}
static void restore_cases(void)
{
    static const uint8_t updates[] = {0, 1, 2, 255};
    static const int16_t counts[] = {-1, 0, 1, 3, COUNT};
    static const int16_t source_counts[] = {-1, 0, 6, 20};
    for (unsigned update = 0; update < sizeof updates; ++update)
        for (unsigned count = 0; count < sizeof counts / sizeof *counts; ++count)
            for (unsigned source_count = 0; source_count < sizeof source_counts / sizeof *source_counts; ++source_count)
                for (unsigned mode = 0; mode < 2; ++mode)
                    for(unsigned span=0;span<3;++span) {
                    prepare_scripts();
                    for (unsigned i = 0; i < COUNT; ++i) {
                        model_prepare(i);
                        scripts[i].flags = (uint8_t[]){0, 1, 2, 255, 1, 0}[i];
                        for (unsigned c = 0; c < 6; ++c) scripts[i].active[c] = (int16_t[]){0, 1, -1, 7, INT16_MIN, INT16_MAX}[c];
                        memset(&copies[i], 0xa5, sizeof copies[i]);
                        copies[i].state = &saved_states[i];
                        *copies[i].state = scripts[i];
                        copies[i].state->obj = &saved[span==1?COUNT-1:i];
                        memset(copies[i].state->matrix, 0x3c, sizeof copies[i].state->matrix);
                        memset(&copies[i].state->base, 0x4d, sizeof copies[i].state->base);
                        copies[i].native_bytes = sizeof(Model);
                        copies[i].wire_bytes = 136;
                        copies[i].state->last[0] = (s32[]){136,20,0}[span];
                    }
                    memset(&spatial, 0x5b, sizeof spatial); memset(&geometry, 0x6b, sizeof geometry);
                    uint8_t configuration[6] = {0, 0, 0, 0, 0, mode ? 8 : 3};
                    for (unsigned i = 0; i < 20; ++i) sources[i] = (ScriptValue){script_link(i % COUNT), (uint8_t)(i * 13)};
                    assets = (ShipAnimationAssets){.scripts = scripts, .copies = copies,
                        .copy_count = COUNT, .count = counts[count], .pending = 0xa5};
                    event_updates_active = updates[update];
                    Model saved_before[COUNT];
                    memcpy(saved_before, saved, sizeof saved_before);
                    ShipAnimationCopy copies_before[COUNT];
                    EventScript states_before[COUNT];
                    memcpy(copies_before, copies, sizeof copies_before);
                    memcpy(states_before, saved_states, sizeof states_before);
                    for (unsigned visit = 0; visit < 2; ++visit) {
                        ship_animations_restore(&assets, &spatial, &geometry,
                            source_counts[source_count] > 0 ? sources : NULL, source_counts[source_count],
                            source_counts[source_count] > 0 ? configuration : NULL);
                        assert(memcmp(saved_before, saved, sizeof saved_before) == 0);
                        assert(memcmp(copies_before, copies, sizeof copies_before) == 0);
                        assert(memcmp(states_before, saved_states, sizeof states_before) == 0);
                        ++operations; restore_capture();
                    }
                }
}
static void find_cases(void)
{
    static const char *const names[] = {"FX10", "FX1", "FX2", "FX10_EXTRA", "FX", "fx"};
    static const char *const queries[] = {"", "FX", "FX1", "FX10", "FX10_EXTRA", "FX100", "FX2", "fx", "Fx", "\xff"};
    static const int16_t counts[] = {-1, 0, 1, COUNT};
    prepare_scripts();
    for (unsigned i = 0; i < COUNT; ++i) strcpy(objects[i].object.list.name, names[i]);
    for (unsigned count = 0; count < sizeof counts / sizeof *counts; ++count)
        for (unsigned query = 0; query < sizeof queries / sizeof *queries; ++query) {
            ObjectHeader *result = ship_event_object_find(counts[count] > 0 ? scripts : NULL,
                counts[count], counts[count] > 0 ? queries[query] : NULL);
            word(identity(result, 1)); ++operations; ++captures;
        }
}
int main(int argc, char **argv)
{
    assert(argc == 2); output = fopen(argv[1], "wb"); assert(output);
    scripts = malloc(COUNT * sizeof *scripts); objects = malloc(COUNT * sizeof *objects);
    saved = malloc(COUNT * sizeof *saved); transforms = malloc(COUNT * sizeof *transforms);
    materials = malloc(COUNT * 64); streams = malloc(COUNT * STREAM_BYTES);
    assert(scripts && objects && saved && transforms && materials && streams);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)scripts > UINT32_MAX && (uintptr_t)objects > UINT32_MAX && (uintptr_t)saved > UINT32_MAX);
#endif
    scans(); emitter_cases(); restore_cases(); find_cases();
    assert(fclose(output) == 0);
    printf("event lifecycle: %u original/native operations, %u canonical captures; scan termination/wrap, native emitter owners, restoration and source registration, prefix lookup\n", operations, captures);
    free(streams); free(materials); free(transforms); free(saved); free(objects); free(scripts);
    return 0;
}
