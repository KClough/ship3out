/* Independent original EXE execution, no native bindings. Canonical captures
 * omit pointer bytes/new host padding, not game scalar fields or GTE state. */
#include "backdrop_simulation.h"
#include "model_geometry.h"
#include "asset.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t random_state;
static Gte native_gte;
static BackdropState *state;
static BackdropSprite (*sprites)[5];
static BackdropObject (*objects)[3];
static ViewObject *camera;
static ObjectHeader *model;
static TransformObject *transform;
static VariableRecordTableEntry *table;
static uint8_t *records;
static SVECTOR *vertices, *center;
static FILE *output;
static unsigned calls, respawns, updates, extractions, bounds;
static void word(uint32_t value)
{
    uint8_t bytes[4]; ship_asset_put32(bytes, value); assert(fwrite(bytes, 4, 1, output) == 1);
}
static void raw(const void *data, size_t bytes)
{
    assert(fwrite(data, bytes, 1, output) == 1);
}
static void seed(uint32_t value)
{
    random_state = value;
}
static Gte *gte_state(void)
{
    return &native_gte;
}
static void capture(void)
{
    raw(state, 7 * 4); raw(state->groups, sizeof state->groups); raw(state->flags, sizeof state->flags);
    raw(sprites, 4 * sizeof *sprites); raw(objects, 4 * sizeof *objects);
    word(random_state);
    ++calls;
}
static void reset(unsigned pattern)
{
    memset(state, pattern, sizeof *state); memset(sprites, pattern, 4 * sizeof *sprites);
    memset(objects, pattern, 4 * sizeof *objects); memset(camera, 0, sizeof *camera);
    state->sprite_count = 5; state->object_count = 3; state->group_count = 4;
    for (unsigned g = 0; g < 4; ++g) {
        state->sprites[g] = sprites[g]; state->objects[g] = objects[g];
        state->groups[g].origin = (VECTOR){(int32_t)g * 100, -(int32_t)g * 100, 0, (int32_t)0x97a8b9c0};
        for (unsigned i = 0; i < 4; ++i) {
            state->groups[g].position[i] = (VECTOR){(int32_t)(0x7ffffff0u + g * 127 + i * 143),
                (int32_t)(0x80000000u + g * 73 + i * 197), -(int32_t)i * 317, (int32_t)(0x62738900u + i)};
            state->groups[g].delta[i] = (VECTOR){(int32_t)(0x60000000u + i * 321u),
                (int32_t)(0x80000000u - i * 751u), (int32_t)i * -1771, (int32_t)(0xb6a58700u + i)};
        }
        for (unsigned i = 0; i < 5; ++i) {
            sprites[g][i].x = (int32_t)(0x7ffffffcu + i * 3u);
            sprites[g][i].y = (int32_t)(0x80000001u - i * 3u);
            sprites[g][i].z = -(int32_t)i * 177;
            sprites[g][i].vx = (int16_t)(0x7fffu - i);
            sprites[g][i].vy = (int16_t)(0x7ffdu + i);
            sprites[g][i].vz = (int16_t)(0x8000u + i);
            sprites[g][i].life = (uint8_t[]){0,1,2,16,255}[i];
        }
        for (unsigned i = 0; i < 3; ++i) {
            objects[g][i].variant = (int32_t)i;
            objects[g][i].vx = INT32_MAX; objects[g][i].vy = INT32_MAX - 1;
            objects[g][i].vz = INT32_MIN;
            objects[g][i].life = (int32_t[]){0,1,17}[i];
        }
    }
}
static void spawn_cases(void)
{
    static const uint32_t seeds[] = {0,1,2,3,7,8,9,31,127,255,0x9432abcd,0x80000000,0xffffffff};
    for (unsigned s = 0; s < sizeof seeds / sizeof *seeds; ++s)
        for (unsigned g = 0; g < 4; ++g) {
            reset(s & 1 ? 0xff : 0x5b); seed(seeds[s]);
            BackdropGroup geometry[4]; memcpy(geometry, state->groups, sizeof geometry);
            for (unsigned i = 0; i < 5; ++i) {
                ship_backdrop_sprite_respawn(state, &random_state, g, i);
                ++respawns; capture();
            }
            for (unsigned i = 0; i < 3; ++i) {
                ship_backdrop_object_respawn(state, &random_state, g, i);
                ++respawns; capture();
            }
            assert(!memcmp(geometry, state->groups, sizeof geometry));
        }
}
static void update(void)
{
    ship_backdrop_update(state, &random_state, camera, NULL);
    ++updates; capture();
}
static void update_cases(void)
{
    static const int32_t edges[] = {-32769,-32768,-1,0,32767,32768,INT32_MIN,INT32_MAX};
    for (unsigned axis = 0; axis < 3; ++axis) for (unsigned edge = 0; edge < 8; ++edge) {
        reset(0x5b); seed(0x9432abcd);
        for (unsigned g = 0; g < 4; ++g) {
            VECTOR *p = &state->groups[g].origin;
            p->vx = p->vy = p->vz = 0;
            int32_t value = (int32_t)((uint32_t)edges[edge] + g - 1u);
            if (axis == 0) p->vx = value;
            else if (axis == 1) p->vy = value;
            else p->vz = value;
        }
        if (edge >= 6) camera->x = camera->y = camera->z = INT32_MIN;
        ViewObject before = *camera;
        for (unsigned frame = 0; frame < 42; ++frame) update();
        assert(!memcmp(&before, camera, sizeof before));
    }
    for (int32_t count = -1; count <= 0; ++count) {
        reset(0x5b); seed(0x19abc237);
        state->sprite_count = state->object_count = count;
        for (unsigned group = 0; group < 4; ++group) {
            state->sprites[group] = NULL; state->objects[group] = NULL;
        }
        update();
    }
    reset(0x5b); seed(0x7b329801);
    for (unsigned g = 0; g < 4; ++g) {
        objects[g][0].life = INT32_MIN;
        objects[g][1].life = -1; objects[g][2].life = 16;
    }
    for (unsigned frame = 0; frame < 18; ++frame) update();
    for (unsigned negative = 0; negative < 2; ++negative) {
        reset(0xff); seed(0x198234ab); state->group_count = -(int32_t)negative;
        update();
    }
}
static void reset_model(unsigned variant)
{
    memset(model, 0x5b, sizeof *model); memset(transform, 0x6b, sizeof *transform);
    memset(records, 0, 640);
    model->transform = transform; model->list.table = table; model->list.records = (VariableRecord *)records;
    for (unsigned i = 0; i < 8; ++i) {
        table[i].component_0_or_depth = (int16_t)(0x8000u + i * 1237u + variant * 13u);
        table[i].component_1_or_tpage = (int16_t)(0x7fffu - i * 997u - variant * 17u);
        table[i].component_2_or_clut = (int16_t)(i * 473u - variant * 1781u);
    }
    if (variant == 3) {
        for (unsigned i = 0; i < 8; ++i)
            table[i] = (VariableRecordTableEntry){i & 1 ? INT16_MAX : INT16_MIN,
                                                 i & 1 ? INT16_MAX : INT16_MIN,
                                                 i & 1 ? INT16_MAX : INT16_MIN};
    }
    transform->local_tx = variant & 1 ? INT32_MIN : INT32_MAX;
    transform->local_ty = variant & 1 ? INT32_MAX : INT32_MIN;
    transform->local_tz = -12345;
    Gte *g = gte_state(); memset(g, 0, sizeof *g);
    for (unsigned i = 0; i < 32; ++i) {
        gte_write_data(g, i, 0x59128400u + i * 0x15643u);
        gte_write_ctrl(g, i, 0x91745600u + i * 0x17ab3u);
    }
}
static void geometry_cases(void)
{
    static const uint8_t stride[9] = {0,12,24,12,24,20,28,24,36};
    static const uint8_t offset[9] = {0,4,16,4,16,4,12,4,16};
    for (unsigned kind = 1; kind <= 8; ++kind) for (unsigned leading = 0; leading <= 8; ++leading)
        for (unsigned variant = 0; variant < 4; ++variant) {
            reset_model(variant); uint8_t *at = records;
            for (unsigned i = 1; i <= leading; ++i) { at[0] = i; at[1] = 0x80; at += stride[i]; }
            at[0] = kind; at[1] = 2;
            for (unsigned i = 0; i < 4; ++i) at[offset[kind] + i] = (uint8_t)((i * 2 + variant) % 8);
            at += stride[kind]; at[0] = 8; at[1] = 2;
            for (unsigned i = 0; i < 4; ++i) at[16 + i] = (uint8_t)(7 - i);
            model->list.count = (int16_t)(leading + 2);
            memset(vertices, 0x5b, 4 * sizeof *vertices); memset(center, 0x6b, sizeof *center);
            uint8_t before[640]; memcpy(before, records, sizeof before);
            ship_model_vertices(&model->list, 2, vertices, center);
            ++extractions; ++calls; raw(vertices, 4 * sizeof *vertices); raw(center, sizeof *center);
            assert(!memcmp(before, records, sizeof before));
        }
    for (int count = -1; count <= 1; ++count) {
        reset_model(0); model->list.count = (int16_t)count;
        records[0] = 4; records[1] = 0x80;
        memset(vertices, 0x5b, 4 * sizeof *vertices); memset(center, 0x6b, sizeof *center);
        ship_model_vertices(&model->list, 2, vertices, center);
        ++extractions; ++calls; raw(vertices, 4 * sizeof *vertices); raw(center, sizeof *center);
    }
    for (unsigned kind = 1; kind <= 8; ++kind) for (unsigned variant = 0; variant < 4; ++variant)
        for (unsigned vertex = 0; vertex < 4; ++vertex) {
            reset_model(variant); uint8_t *at = records, *selected[2] = {0};
            for (unsigned i = 0; i < 9; ++i) {
                unsigned type = i == 0 || i == 6 ? kind : i % 8 + 1;
                at[0] = type; at[1] = i == 2 || i == 5 ? 0x80 : 2;
                if (i == 0) selected[0] = at;
                if (i == 6) selected[1] = at;
                at += stride[type];
            }
            selected[0][16 + vertex] = (uint8_t)(variant == 3 ? 0 : variant);
            selected[1][16 + vertex] = (uint8_t)(variant == 3 ? 1 : 7 - variant);
            model->list.count = 9;
            VECTOR position = {0,0,0,(int32_t)0x879abcde}; uint32_t radius;
            uint8_t before[640]; memcpy(before, records, sizeof before);
            radius = ship_model_bounds(model, 2, &position, vertex, &native_gte);
            ++bounds; ++calls; word(radius); raw(&position, sizeof position);
            for (unsigned i = 0; i < 32; ++i) { word(gte_read_data(gte_state(), i)); word(gte_read_ctrl(gte_state(), i)); }
            assert(!memcmp(before, records, sizeof before));
        }
}
int main(int argc, char **argv)
{
    assert(argc == 2); output = fopen(argv[1], "wb"); assert(output);
    state = malloc(sizeof *state); sprites = malloc(4 * sizeof *sprites); objects = malloc(4 * sizeof *objects);
    camera = malloc(sizeof *camera); model = malloc(sizeof *model); transform = malloc(sizeof *transform);
    table = malloc(8 * sizeof *table); records = malloc(640);
    vertices = malloc(4 * sizeof *vertices); center = malloc(sizeof *center);
    assert(state && sprites && objects && camera && model && transform && table && records && vertices && center);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)state > UINT32_MAX && (uintptr_t)model > UINT32_MAX && (uintptr_t)records > UINT32_MAX);
#endif
    spawn_cases(); update_cases(); geometry_cases();
    printf("backdrop: %u original/native calls; %u respawns, %u updates, %u vertex extractions, %u bounds; full scalar owners/RNG and GTE\n",
           calls, respawns, updates, extractions, bounds);
    assert(fclose(output) == 0);
    free(center); free(vertices); free(records); free(table); free(transform); free(model);
    free(camera); free(objects); free(sprites); free(state);
    return 0;
}
