/* Retail/native64 scene submission: repeated ring cuts, real transform
 * hierarchy/GTE effects and actual SDK packet submission to the rasterizer. */
#define _POSIX_C_SOURCE 200809L
#include "scene_submit.h"
#include "wipe/gpu.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define LIVE(x) (x)

static TransformObject *transforms;
static GridPrimitiveSet *record;
static ShipOrderingTag *head;
static TILE *previous;
static u16 *texture;
static u8 *colors;
static Gte *gte;
static FILE *capture;
static unsigned words;
static u16 vram[VRAM_W * VRAM_H];
static u8 rgb[320 * 240 * 3];
static TransformObject native_transforms[3];
static ShipOrderingTag native_head;
static TILE native_previous;
static u16 native_texture[3];
static u8 native_colors[1536];
static Gte native_gte;
void __real_gpu_gp0_list(const uint32_t *, int);
void __wrap_gpu_gp0_list(const uint32_t *list, int count)
{
    if (capture) { assert(fwrite(list, 4, count, capture) == (size_t)count); words += count; }
    __real_gpu_gp0_list(list, count);
}
static void initialize(void)
{
    transforms = native_transforms; head = &native_head; previous = &native_previous;
    texture = native_texture; colors = native_colors; gte = &native_gte;
    record = scene_grid_primitives;
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)record > UINT32_MAX && (uintptr_t)transforms > UINT32_MAX);
#endif
    ResetGraph(0);
}
static void matrix_seed(TransformObject *t, unsigned seed)
{
    memset(t, 0x5a, sizeof *t);
    MATRIX *m = (MATRIX *)t;
    for (unsigned y = 0; y < 3; ++y)
        for (unsigned x = 0; x < 3; ++x) m->m[y][x] = x == y ? 4096 : (s16)(seed * 31 + y * 17 - x * 29);
    m->t[0] = 111 + seed * 7; m->t[1] = -222 + seed * 19; m->t[2] = 3000 + seed * 23;
    memcpy(t->cached_transform, m, 32);
    t->transform_dirty = 1; t->parent = NULL;
}
static void parent(TransformObject *node, TransformObject *owner)
{
    node->parent = owner;
}
static void write_state(FILE *out)
{
    u32 registers[64];
    for (unsigned i = 0; i < 32; ++i) {
        registers[i] = gte_read_data(gte, i); registers[i + 32] = gte_read_ctrl(gte, i);
    }
    assert(fwrite(registers, sizeof registers, 1, out) == 1);
    /* Parent pointers differ by ABI; every scalar/cache byte is preserved. */
    for (unsigned i = 0; i < 3; ++i) {
        assert(fwrite(&transforms[i], 0x44, 1, out) == 1);
        assert(fwrite(&transforms[i].unknown_48, 8, 1, out) == 1);
    }
}
static void transform_cases(FILE *out)
{
    const s32 factors[] = {0, 1, 192, 256, 320, -256, 65536};
    for (unsigned hierarchy = 0; hierarchy < 4; ++hierarchy)
        for (unsigned dirty = 0; dirty < 4; ++dirty)
            for (unsigned factor = 0; factor < 7; ++factor) {
                for (unsigned i = 0; i < 3; ++i) matrix_seed(&transforms[i], hierarchy * 7 + i);
                if (hierarchy) parent(&transforms[0], &transforms[1]);
                if (hierarchy >= 2) parent(&transforms[1], &transforms[2]);
                transforms[0].transform_dirty = dirty & 1;
                transforms[1].transform_dirty = dirty & 2;
                if (hierarchy == 3) {
                    transforms[0].local_tx = INT32_MAX;
                    transforms[0].local_ty = INT32_MIN;
                    transforms[1].local_m00 = INT16_MIN;
                    transforms[1].local_m11 = INT16_MAX;
                }
                gte_reset(gte);
                MATRIX *resolved = ship_scene_resolve_transform(gte, transforms);
                assert(resolved == (MATRIX *)(hierarchy ? transforms[0].cached_transform : (u8 *)transforms));
                ship_scene_scale_transform(gte, transforms, factors[factor], -3456);
                write_state(out);
            }
}
static void packet(FILE *out, const void *p, unsigned count)
{
    const void *data = (const OT_TYPE *)p + 1;
    assert(fwrite(data, 4, count, out) == count);
}
static void draw(void)
{
    DrawOTag(head); DrawSync(0);
}
static void setup_gpu(unsigned mode)
{
    gpu_set_colour((ColourMode)mode); gpu_gp1(0); gpu_gp1(0x03000000);
    gpu_gp1(0x08000009); gpu_gp1(0x0703c000);
    gpu_gp0(0x02000000); gpu_gp0(0); gpu_gp0(0x02000400);
    gpu_gp0(0xe1000200); gpu_gp0(0xe2000000); gpu_gp0(0xe3000000);
    gpu_gp0(0xe407ffff); gpu_gp0(0xe5000000); gpu_gp0(0xe6000000);
    gpu_gp0(0xa0000000); gpu_gp0(256); gpu_gp0(0x01000080);
    for (unsigned i = 0; i < 16384; ++i) gpu_gp0(0x03e0001f ^ ((i & 8) ? 0x7fff7fff : 0));
}
int main(int argc, char **argv)
{
    assert(argc == 2); FILE *out = fopen(argv[1], "wb"); assert(out);
    initialize(); transform_cases(out);
    const s16 angles[][3] = {{0,0,0}, {63,64,-128}, {64,1024,512}, {4095,-1024,2048},
        {-1,2048,-4096}, {-32768,32767,-32768}, {32767,-32768,32767}, {2559,400,700},
        {2560,400,700}, {4032,0,0}, {1,0,0}, {-64,0,0}};
    unsigned scenarios = 0;
    for (unsigned output = 0; output < 3; ++output)
        for (unsigned hierarchy = 0; hierarchy < 3; ++hierarchy)
            for (unsigned factor = 0; factor < 3; ++factor) {
                memset(record, 0, sizeof *record);
                memset(&LIVE(race_speed_class), 0, sizeof(SpeedClass));
                LIVE(race_speed_class).sky_center_y = 123;
                LIVE(race_speed_class).sky_edge_drop = 57;
                LIVE(race_speed_class).sky_row_spacing = 85;
                LIVE(race_speed_class).grid_azimuth_offset = -31;
                texture[0] = 0; texture[1] = 0x104; texture[2] = 0;
                for (unsigned i = 0; i < 1536; ++i) colors[i] = i * 17 + 3;
                ship_backdrop_setup(colors, 1); ship_grid_primitives_init(record, texture);
                for (unsigned step = 0; step < 64 + sizeof angles / sizeof *angles; ++step) {
                    s16 rotation[3] = {(s16)(step * 64 + 31), 128, -256};
                    if (step >= 64) memcpy(rotation, angles[step - 64], sizeof rotation);
                    setup_gpu(output);
                    for (unsigned i = 0; i < 3; ++i) matrix_seed(&transforms[i], i);
                    if (hierarchy) parent(&transforms[0], &transforms[1]);
                    if (hierarchy == 2) parent(&transforms[1], &transforms[2]);
                    transforms[1].transform_dirty = step & 1;
                    TransformObject saved = transforms[0];
                    gte_reset(gte); gte->ofx = 160 * 65536 + 13; gte->ofy = 120 * 65536 - 29;
                    gte->h = 160; gte->dqa = -123; gte->dqb = 765432;
                    memset(previous, 0, sizeof *previous); setTile(previous);
                    previous->r0 = 25; previous->g0 = 50; previous->b0 = 75;
                    previous->x0 = 4; previous->y0 = 8; previous->w = 16; previous->h = 32;
                    head->tag = (uintptr_t)previous; head->len = 0; termPrim(previous);
                    ShipSkyProjection sky = {0};
                    ShipRenderer renderer = {.gte = gte, .ot = head, .defer_sky = step & 1 ? &sky : NULL};
                    ship_scene_submit(&renderer, record, transforms, rotation, 192 + factor * 64, 333);
                    assert(memcmp(&saved, transforms, sizeof saved) == 0);
                    assert(LIVE(frame_clear_red) == LIVE(scene_clear_red));
                    assert(LIVE(frame_clear_green) == LIVE(scene_clear_green) && LIVE(frame_clear_blue) == LIVE(scene_clear_blue));
                    write_state(out);
                    if (renderer.defer_sky) {
                        assert(sky.pending);
                        ship_sky_materialize(&sky, record);
                    }
                    unsigned start = ((rotation[0] + LIVE(scene_grid_azimuth_offset)) >> 6) & 63;
                    assert(head->tag == (uintptr_t)&record->grid[0][0] && head->len == 0);
                    assert(record->strip_last == &record->strip[(start + 24) & 63]);
                    assert(record->strip_first == &record->strip[(start + 25) & 63]);
                    assert(record->strip_last->tag == (uintptr_t)previous);
                    for (unsigned y = 0; y < 25; ++y)
                        for (unsigned x = 0; x < 7; ++x) packet(out, &record->grid[y][x], 8);
                    for (unsigned i = 0; i < 64; ++i) packet(out, &record->strip[i], 9);
                    words = 0; capture = out; draw(); capture = NULL;
                    assert(words == 175 * 8 + 25 * 9 + 3);
                    gpu_copy_vram(vram); gpu_scanout(); gpu_copy_display(rgb, 320 * 3);
                    /* Full GPU outputs hashed to keep the repeated-frame gate compact. */
                    uint64_t hash[2] = {1469598103934665603ull,1469598103934665603ull};
                    for (unsigned i = 0; i < sizeof vram; ++i) hash[0] = (hash[0] ^ ((u8 *)vram)[i]) * 1099511628211ull;
                    for (unsigned i = 0; i < sizeof rgb; ++i) hash[1] = (hash[1] ^ rgb[i]) * 1099511628211ull;
                    assert(fwrite(hash, sizeof hash, 1, out) == 1);
                    ++scenarios;
                }
            }
    assert(fclose(out) == 0);
    printf("scene submit: pointers=%zu; %u repeated-cut scenes (800 RTPS each), 112 transform/cache/overflow cases, all GTE registers, 1628 GP0 words per scene, VRAM/RGB hashes\n", sizeof(void *), scenarios);
    return 0;
}
