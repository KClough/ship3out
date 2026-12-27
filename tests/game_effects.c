/* Native effect packets, GTE state and scanout for the retail capture check. */
#define _POSIX_C_SOURCE 200809L
#include "effects.h"
#include "effect_projection.h"
#include "effect_simulation.h"
#include "asset.h"
#include "heap.h"
#include "text.h"
#include "hud_blink.h"
#include "speed_class.h"
#include "lap_slot.h"
#include "ship_scan.h"
#include "hud_widgets.h"
#include "expanding_burst.h"
#include "weapon_dispatch.h"
#include "scene_record.h"
#include "wipe/gpu.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define OT_COUNT 2048
static ShipOrderingTag *ot;
static uint8_t *packets, *aux;
static ViewCamera *camera;
static ViewObject *view;
static QuadTextureResource *textures;
static ParticlePoolRecord *particles;
static EventRec48 *events;
static POLY_FT4 *templates;
static Gte *gte;
static FILE *capture;
static unsigned cases;
static Gte native_gte;
static ShipRenderer renderer;
static ShipEffects effects;
void __real_gpu_gp0_list(const uint32_t *list, int count);
void __wrap_gpu_gp0_list(const uint32_t *list, int count)
{
    static unsigned offset, words, code;
    for (int i = 0; capture && i < count; ++i) {
        const uint32_t value = list[i];
        if (!offset) {
            code = value >> 24;
            words = 1;
            switch (code & 0xfc) {
            case 0x20:
                words = 4;
                break;
            case 0x24:
                words = 7;
                break;
            case 0x2c:
                words = 9;
                break;
            case 0x28:
                words = 5;
                break;
            case 0x30:
                words = 6;
                break;
            case 0x38:
                words = 8;
                break;
            case 0x40:
                words = 3;
                break;
            case 0x50:
                words = 4;
                break;
            case 0x5c:
                words = 9;
                break;
            case 0x60:
                words = 3;
                break;
            case 0x68:
                words = 2;
                break;
            }
        }
        /* GP0 ignores the upper halves of UV2/UV3 and the high byte of later
         * Gouraud colors. Retail copies unwritten stack padding into these slots.
         * Compare every device-defined bit; production masks are unchanged. */
        uint32_t semantic = value;
        unsigned type = code & 0xfc;
        if (((type == 0x24 || type == 0x2c) && offset == 6) || (type == 0x2c && offset == 8))
            semantic &= 0xffff;
        if ((type == 0x30 || type == 0x38 || type == 0x50 || type == 0x5c) && offset &&
            !(offset & 1) && offset < 8)
            semantic &= 0xffffff;
        assert(fwrite(&semantic, 4, 1, capture) == 1);
        if (++offset == words)
            offset = 0;
    }
    __real_gpu_gp0_list(list, count);
}
static void word(FILE *out, uint32_t value)
{
    assert(fwrite(&value, 4, 1, out) == 1);
}
static void initialize(void)
{
    ot = calloc(OT_COUNT, sizeof *ot);
    packets = malloc(65536);
    aux = calloc(1, 65536);
    camera = calloc(1, sizeof *camera);
    view = calloc(1, sizeof *view);
    textures = calloc(8, sizeof *textures);
    particles = calloc(31, sizeof *particles);
    events = calloc(255, sizeof *events);
    templates = calloc(32, sizeof *templates);
    camera->object = view;
    gte = &native_gte;
    renderer.gte = gte;
    renderer.ot = ot;
    effects.renderer = &renderer;
    effects.camera = camera;
    effects.particles = particles;
    effects.events = events;
    static const uint32_t event_mask = 255;
    effects.event_mask = &event_mask;
    effects.particle_texture = &textures[0];
    effects.event_texture = &textures[1];
    effects.event_texture_two = &textures[2];
    effects.particle_templates[0] = templates;
    effects.particle_templates[1] = templates + 16;
    ResetGraph(0);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)ot > UINT32_MAX && (uintptr_t)packets > UINT32_MAX);
#endif
    for (unsigned i = 0; i < 8; ++i) {
        memset(&textures[i], 0, sizeof textures[i]);
        textures[i].header.component_0_or_depth = 2;
        textures[i].header.component_1_or_tpage = 0x104;
        textures[i].pixel_x = 256;
        textures[i].pixel_width = 8;
        textures[i].pixel_height = 9;
        textures[i].u_top_left[0] = i;
        textures[i].u_top_right[0] = 31;
        textures[i].v_bottom_left[0] = 31;
        textures[i].u_bottom_right[0] = 31;
        textures[i].v_bottom_right[0] = 31;
    }
    memset(templates, 0, 24 * sizeof *templates);
    for (unsigned i = 0; i < 24; ++i) {
        templates[i].u0 = i;
        templates[i].u1 = i + 3;
        templates[i].u2 = i + 5;
        templates[i].u3 = i + 7;
        templates[i].tpage = 0x104;
        templates[i].v2 = templates[i].v3 = 31;
    }
}
static void reset(unsigned geometry)
{
    memset(packets, 0xa5, 65536);
    memset(particles, 0, 31 * sizeof *particles);
    memset(events, 0, 255 * sizeof *events);
    gte_reset(gte);
    gte->rt[0][0] = gte->rt[1][1] = gte->rt[2][2] = 4096;
    gte->h = 160;
    gte->ofx = 160 * 65536 + 13;
    gte->ofy = 120 * 65536 - 29;
    gte->dqa = -50;
    gte->dqb = 0x1400000;
    gte->zsf3 = 0x155;
    gte->zsf4 = 0x100;
    view->x = geometry == 5 ? -65553 : 17;
    view->y = geometry == 4 ? -65521 : -15;
    view->z = geometry == 3 ? 65536 : 0;
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t value = i % 3 == 0 ? 0xfffff801u : i % 3 == 1 ? 4096 : 1024;
        effects.scratch[i] = value;
    }
    for (unsigned i = 0; i < OT_COUNT; ++i) {
        ot[i].len = 0;
        ot[i].tag = i ? (uintptr_t)&ot[i - 1] : (uintptr_t)0xffffff;
    }
    renderer.packets = packets;
    effects.dither = geometry & 1;
    gpu_set_colour(COLOUR_TRUNCATE);
    gpu_gp1(0);
    gpu_gp1(0x03000000);
    gpu_gp1(0x08000009);
    gpu_gp1(0x0703c000);
    gpu_gp0(0x02000000);
    gpu_gp0(0);
    gpu_gp0(0x02000400);
    gpu_gp0(0xe1000200);
    gpu_gp0(0xe2000000);
    gpu_gp0(0xe3000000);
    gpu_gp0(0xe407ffff);
    gpu_gp0(0xe5000000);
    gpu_gp0(0xe6000000);
    gpu_gp0(0xa0000000);
    gpu_gp0(0);
    gpu_gp0(0x00010010);
    for (unsigned i = 0; i < 8; ++i)
        gpu_gp0((0x001f + i * 0x421) | ((0x7c00 - i * 0x421) << 16));
    gpu_gp0(0xa0000000);
    gpu_gp0(256);
    gpu_gp0(0x00200020);
    for (unsigned i = 0; i < 512; ++i)
        gpu_gp0(0x03e0001f ^ ((i & 8) ? 0x7fff7fff : 0));
}
static int32_t z_value(unsigned geometry)
{
    return geometry == 0   ? 4096
           : geometry == 1 ? 128
           : geometry == 2 ? -4096
           : geometry == 3 ? 32767
                           : 8192;
}
static void snapshot(FILE *out)
{
    word(out, 0xeffe0000u + cases);
    for (unsigned i = 0; i < 32; ++i) {
        uint32_t value = gte_read_data(gte, i);
        /* RGB-only snapshot for these registers: CODE is observable
         * pass-through state, so this does not establish full raw GTE
         * parity or safe future CODE consumption (audit task 01.12). */
        if (i == 6 || i == 20 || i == 21 || i == 22)
            value &= 0xffffff;
        word(out, value);
        word(out, gte_read_ctrl(gte, i));
    }
    capture = out;
    DrawOTag(&ot[OT_COUNT - 1]);
    DrawSync(0);
    capture = NULL;
    static uint16_t vram[VRAM_W * VRAM_H];
    gpu_copy_vram(vram);
    uint64_t hash = 1469598103934665603ull;
    for (unsigned i = 0; i < sizeof vram; ++i)
        hash = (hash ^ ((uint8_t *)vram)[i]) * 1099511628211ull;
    assert(fwrite(&hash, 8, 1, out) == 1);
    ++cases;
}
static void particle_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned id = 0; id < 5; ++id)
            for (unsigned slot = 0; slot < 31; ++slot) {
                reset(geometry);
                ParticleRecord *r = &particles[slot].body;
                r->active = 1;
                r->id = id;
                r->kind = slot % (id == 4 ? 8 : 16);
                r->data0 = slot * 7 - 100;
                r->data1 = slot * 3 - 50;
                r->data2 = z_value(geometry);
                r->src_word = 0x7fe379a1;
                r->progress = slot * 137;
                r->stack_arg0 = slot + 9;
                r->rotation = slot * 339;
                ship_effect_particles(&effects);
                snapshot(out);
            }
}

static void particle_scene_size(void)
{
    const unsigned slot = 7;
    const uint32_t scratch[] = {4096, 0x80080000u}; /* retail sizes: 64, 16384 */
    const int32_t depths[] = {256, 1024, 4096}, widths[] = {12, 32, 64};
    Section section = {.face_count = 1};
    TrackFace floor = {.flags = 1, .normal.vy = -4096};
    TrackPoint point = {.vy = 123};
    const Circuit circuit = {.faces = &floor, .points = &point};
    const uint16_t lifetimes[31] = {[7] = 3};
    effects.circuit = &circuit;
    effects.particle_lifetimes = lifetimes;
    ship_scene_on = true;
    for (unsigned i = 0; i < sizeof depths / sizeof *depths; ++i) {
        for (unsigned j = 0; j < sizeof scratch / sizeof *scratch; ++j) {
            reset(0);
            effects.scratch[3 + slot] = scratch[j];
            particles[slot].body = (ParticleRecord){.active = 1, .id = 3, .kind = 15,
                .data2 = depths[i], .stack_arg0 = 64, .section = &section};
            ship_scene_step_begin(1);
            ship_scene_step_view(0, &(const ShipSceneCamera){0});
            ship_effect_particles(&effects);
            ship_scene_step_end();

            size_t bytes;
            const uint8_t *block = ship_scene_step_block(1, &bytes);
            /* A particle's floor belongs to its substep, even before the
             * first effect camera. The next PAL scene must stay empty. */
            SceneContact contact;
            const size_t at = sizeof(SceneStepView) + sizeof contact + sizeof(SceneEffectCamera);
            SceneEffect draw;
            assert(block && bytes == at + sizeof draw);
            memcpy(&contact, block + sizeof(SceneStepView), sizeof contact);
            assert(contact.head.type == SCENE_CONTACT && contact.plane.point[1] == 123);
            memcpy(&draw, block + at, sizeof draw);
            assert(contact.key == draw.motion_key && contact.key == (SCENE_EFFECT_KEY_PARTICLE | slot << 16 | 3));
            assert(draw.space & SCENE_EFFECT_PARTICLE);
            assert(draw.sprite.offset[1][0] - draw.sprite.offset[0][0] == widths[i]);
            assert(draw.sprite.offset[2][1] - draw.sprite.offset[0][1] == widths[i]);
        }
    }
    effects.circuit = NULL;
    effects.particle_lifetimes = NULL;
    ship_scene_on = false;
}

static void event_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned id = 0; id < 7; ++id)
            for (unsigned line = 0; line < 2; ++line) {
                reset(geometry);
                EventRec48 *r = &events[254];
                r->active = 1;
                r->id = id;
                r->pad_2c = line;
                r->stack_arg2 = 19;
                r->data[0] = geometry == 4 ? 32768 : 17;
                r->data[1] = -25;
                r->data[2] = z_value(geometry);
                r->src_word = 0x7fe379a1;
                r->word_24 = 1729;
                ship_effect_events(&effects, NULL);
                assert(r->pad_2c == line);
                if (line) {
                    Gte driving = *gte;
                    ship_effect_consume_spark(&driving, effects.camera->object, r);
                }
                word(out, r->pad_2c);
                snapshot(out);
            }
}
static void stepped_smoke(void)
{
    reset(0);
    const uint16_t lifetimes[255] = {2, 2, 2};
    ShipEffectBirths births = {.event_seen = {2, 2, 1}, .event = {0, 5, 5}};
    effects.event_lifetimes = lifetimes;
    for (unsigned i = 0; i < 3; ++i)
        events[i] = (EventRec48){.active = 1, .id = 4, .data = {0, 0, 4096},
            .stack_arg2 = 40, .src_word = 0x040405, .word_24 = i == 2 ? 0 : 2048};
    /* A reused slot emitted after the PAL update must not inherit phase 5.
     * R still sees all three puffs with their divided, faded tint. */
    ship_scene_on = true;
    ship_scene_step_begin(1);
    ship_scene_step_view(0, &(const ShipSceneCamera){0});
    ship_effect_events(&effects, &births);
    ship_scene_step_end();
    const POLY_FT4 *fresh = nextPrim(ot + 64), *older = nextPrim(fresh);
    assert(fresh->r0 == 32 && fresh->g0 == 24 && fresh->b0 == 24);
    assert(older->r0 == 16 && older->g0 == 12 && older->b0 == 12);
    assert(nextPrim(older) == (void *)(ot + 63));
    size_t bytes;
    const uint8_t *block = ship_scene_step_block(1, &bytes);
    const size_t at = sizeof(SceneStepView) + sizeof(SceneEffectCamera);
    assert(block && bytes == at + 3 * SCENE_EFFECT_BASE_BYTES);
    for (unsigned i = 0; i < 3; ++i) {
        SceneEffect draw;
        memcpy(&draw, block + at + i * SCENE_EFFECT_BASE_BYTES, SCENE_EFFECT_BASE_BYTES);
        assert(draw.color[0][0] == (i == 2 ? 5 : 2) && draw.color[0][1] == (i == 2 ? 4 : 2));
    }
    ship_scene_on = false;
    effects.event_lifetimes = NULL;
}
/* All three native passes reject z=40000; a second particle wraps forward
 * to 2048. Neither decision may control or duplicate a Full scene record. */
static void world_effects(void)
{
    static const uint32_t modes[] = {SCENE_DRAW_ORIGINAL, SCENE_DRAW_ALL, SCENE_DRAW_CLASSIC_FULL};
    const uint16_t lifetimes[255] = {7, 8};
    const SceneWallPlane wall[31] = {{.normal = {0, 4096, 0}, .point = {3, 4, 5}}};
    DebrisRecord records[2] = {
        {.position = {0, 0, 4096}, .velocity = {40, 0, 0}, .lifecycle = {1}},
        {.position = {40, 0, 40000}, .velocity = {0, 3, 0}, .tail_rgb = {8, 10, 12}, .lifecycle = {1}},
    };
    LINE_G2 lines[2] = {0};
    ShipDebrisEffects debris = {.debris = {.records = records, .mask = 3, .lifetimes = {3, 4}}, .lines = lines};
    effects.event_lifetimes = effects.particle_lifetimes = lifetimes;
    effects.particle_walls = wall;
    Gte original;
    uint32_t scratch[256];
    uint8_t native[512];
    size_t used = 0;
    for (unsigned m = 0; m < sizeof modes / sizeof *modes; ++m) {
        reset(0);
        events[0] = (EventRec48){.active = 1, .id = 4, .pad_2c = 1, .data = {80, 0, 40000},
                                 .stack_arg2 = 40, .src_word = 0x203040, .word_24 = 2048};
        events[1] = (EventRec48){.active = 1, .id = 1, .data = {0, 0, 4096}, .stack_arg2 = 19};
        particles[0].body = (ParticleRecord){.active = 1, .id = 4, .kind = 3, .data2 = 40000,
                                              .stack_arg0 = 32, .src_word = 0x1080ff};
        particles[1].body = (ParticleRecord){.active = 1, .id = 2, .data2 = 65536 + 2048,
                                              .stack_arg0 = 96, .rotation = 1024};
        ship_scene_enable(modes[m]);
        ship_scene_step_begin(1);
        ship_scene_step_view(0, &(const ShipSceneCamera){0});
        ship_effect_debris(&effects, &debris, 0);
        ship_effect_events(&effects, NULL);
        ship_effect_particles(&effects);
        /* Same slots and lifetimes in the private pool, with no packet
         * memory or OT. A second eye must still see the one-shot spark. */
        ShipRenderer observer = {.gte = gte};
        ShipEffects extra = effects;
        extra.renderer = &observer;
        ShipDebrisEffects full = {.debris = debris.debris, .trails_enabled = true,
            .trails = {.records = records, .mask = 2, .lifetimes = {3}}};
        ship_full_lines(&extra, &full);
        ship_full_sprites(&extra);
        assert(!observer.packets);
        ship_scene_step_end();
        assert(events[0].pad_2c == 1 && !lines[0].code);
        size_t bytes;
        const uint8_t *block = ship_scene_step_block(1, &bytes);
        size_t at = sizeof(SceneStepView) + sizeof(SceneEffectCamera);
        if (!m) {
            assert(bytes == at + 2 * SCENE_EFFECT_BASE_BYTES);
            used = renderer.packets - packets;
            assert(used <= sizeof native);
            memcpy(native, packets, used);
            original = *gte;
            memcpy(scratch, effects.scratch, sizeof scratch);
            continue;
        }
        assert(renderer.packets == packets + used && !memcmp(native, packets, used));
        assert(!memcmp(&original, gte, sizeof original) && !memcmp(scratch, effects.scratch, sizeof scratch));
        SceneEffect draw[7] = {0};
        for (unsigned i = 0; i < 7; ++i) {
            const size_t n = i == 5 ? sizeof(SceneEffect) : SCENE_EFFECT_BASE_BYTES;
            assert(at + n <= bytes);
            memcpy(&draw[i], block + at, n);
            assert(draw[i].head.type == SCENE_EFFECT && draw[i].head.bytes == n);
            at += n;
        }
        for (unsigned i = 0; i < 8; ++i) {
            SceneEffect other = {0};
            const size_t n = i == 6 ? sizeof other : SCENE_EFFECT_BASE_BYTES;
            assert(at + n <= bytes);
            memcpy(&other, block + at, n);
            at += n;
            if (i == 2) {
                assert(other.motion_key == (SCENE_EFFECT_KEY_DEBRIS | SCENE_EFFECT_PRIVATE | (1u << 23) | 3));
                assert(other.corners == 4 && other.xyz[2][2] == 40000 && other.color[3][2] == 12);
            } else {
                const SceneEffect *expected = &draw[i - (i > 2)];
                uint32_t key = i == 4 ? SCENE_EFFECT_KEY_SPARK : expected->motion_key;
                assert(other.motion_key == (key | SCENE_EFFECT_PRIVATE));
                assert(other.kind == expected->kind && other.space == expected->space);
                assert(!memcmp(other.color, expected->color, other.corners * sizeof other.color[0]));
                if (i < 2) {
                    assert(!memcmp(other.xyz, expected->xyz, 2 * sizeof other.xyz[0]));
                } else {
                    assert(!memcmp(other.sprite.anchor, expected->sprite.anchor, sizeof other.sprite.anchor));
                    assert(other.tpage == expected->tpage && other.clut == expected->clut);
                    if (other.kind == SCENE_EFFECT_SIZED) {
                        assert(other.sprite.scale.mode == expected->sprite.scale.mode);
                        assert(other.sprite.scale.size == expected->sprite.scale.size);
                    }
                }
            }
        }
        assert(at == bytes);
        assert(draw[0].motion_key == (SCENE_EFFECT_KEY_DEBRIS | 3));
        assert(draw[1].xyz[1][2] == 40000 && draw[1].xyz[1][1] == -12 && draw[1].color[1][2] == 12);
        assert(draw[2].kind == SCENE_EFFECT_SIZED && draw[2].sprite.scale.mode == SCENE_SIZE_SMOKE);
        assert(draw[2].sprite.anchor[0] == 97 && draw[2].sprite.scale.dqa == -50 && draw[2].color[0][0] == 32);
        assert(draw[3].motion_key == (m == 2 ? SCENE_EFFECT_KEY_SPARK : 0) && draw[3].sprite.offset[3][1] == 1);
        assert(draw[4].tpage == 64 && draw[4].sprite.offset[0][0] == -9);
        assert(draw[5].sprite.anchor[2] == 40000 && draw[5].uv[0] == 19 && draw[5].wall.point[1] == 4);
        assert(draw[5].shrink_depth == 12288 && draw[5].motion_key == (SCENE_EFFECT_KEY_PARTICLE | 7));
        assert(draw[6].sprite.anchor[2] == 67584 && draw[6].sprite.scale.mode == SCENE_SIZE_PERSPECTIVE);
        assert(draw[6].sprite.scale.axis[0][1] == 4096);
    }
    ship_scene_enable(0);
    effects.event_lifetimes = effects.particle_lifetimes = NULL;
    effects.particle_walls = NULL;
}

static void hull_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned kind = 0; kind < 5; ++kind) {
            reset(geometry);
            memset(aux, 0, 65536);
            ViewObject *transform = (void *)aux;
            MATRIX light = {0};
            light.m[0][0] = light.m[1][1] = light.m[2][2] = 4096;
            int16_t *vertices = (void *)(aux + 256);
            uint8_t *section = aux + 512, *color = aux + 1024;
            int16_t coordinates[12] = {-128, -128, 4096, 4096, 128, -128,
                                       -128, 128,  4096, 4096, 128, 128};
            memcpy(vertices, coordinates, sizeof coordinates);
            transform->x = 37;
            transform->y = -25;
            transform->z = geometry == 2 ? -8192 : 0;
            section[0] = kind;
            ship_asset_put16(section + 4, 0);
            ship_asset_put16(section + 6, 0x104);
            section[10] = section[14] = 31;
            section[13] = section[15] = 31;
            section[16] = 0;
            section[17] = 2;
            section[18] = 1;
            section[19] = 3;
            color[0] = 189;
            color[1] = 93;
            color[2] = 217;
            SVECTOR workspace[4] = {{0}};
            ShipHull hull = {.vertices = vertices,
                             .sections = section,
                             .transform = transform,
                             .light = &light,
                             .vertex_last = 3,
                             .section_count = 1,
                             .workspace = workspace};
            ship_effect_hull(&renderer, &hull, camera, color);
            for (unsigned i = 0; i < 4; ++i) {
                word(out, (uint16_t)workspace[i].vx);
                word(out, (uint16_t)workspace[i].vy);
                word(out, (uint16_t)workspace[i].vz);
            }
            snapshot(out);
        }
}

static void debris_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned update = 0; update < 2; ++update)
            for (unsigned trails = 0; trails < 2; ++trails) {
                reset(geometry);
                memset(aux, 0, 65536);
                DebrisRecord *records = (void *)aux, *trail = (void *)(aux + 1024);
                Ship *ships = (void *)(aux + 2048);
                VariableRecordTableEntry *directions = (void *)(aux + 4352);
                ViewObject *objects = (void *)(aux + 4608);
                LINE_G2 *lines = (void *)(aux + 8192);
                LINE_G4 *trail_lines = (void *)(aux + 10240);
                uint32_t seed = 0xdeadbeef;
                for (unsigned i = 0; i < 12; ++i) {
                    DebrisRecord *r = i < 4 ? &records[i] : &trail[i - 4];
                    r->position[0] = i * 17 - 67;
                    r->position[1] = i * 11 - 31;
                    r->position[2] = z_value(geometry);
                    r->velocity[0] = 31;
                    r->velocity[1] = 27;
                    r->velocity[2] = 5;
                    r->lifecycle[0] = i % 4 != 2;
                    r->lifecycle[1] = i % 3 == 0 ? 1 : 5;
                    r->lifecycle[2] = i < 4 ? (i & 1 ? 2 : 0) : 3;
                    r->fade_span_or_direction = i < 4 ? 9 : i & 3;
                    r->head_rgb[0] = i < 4 ? 177 : i & 1;
                    r->head_rgb[1] = 77;
                    r->head_rgb[2] = 221;
                    r->head_color_high = 0x56;
                    r->tail_rgb[0] = 63;
                    r->tail_rgb[1] = 199;
                    r->tail_rgb[2] = 31;
                    r->tail_color_high = 0x48;
                }
                for (unsigned i = 0; i < 8; ++i) {
                    setLineG2(&lines[i]);
                    setSemiTrans(&lines[i], 1);
                    setLineG4(&trail_lines[i]);
                    setSemiTrans(&trail_lines[i], 1);
                }
                for (unsigned i = 0; i < 4; ++i)
                    directions[i] = (VariableRecordTableEntry){i * 17 + 1, i * 13 + 3, i * 11 + 7};
                for (unsigned i = 0; i < 2; ++i) {
                    ships[i].angle[0] = i * 500 + 123;
                    ships[i].angle[1] = i * 311 - 233;
                    ships[i].angle[2] = i * 179 + 367;
                    ships[i].pos.vx = 19 + i * 17;
                    ships[i].pos.vy = -21;
                    ships[i].pos.vz = z_value(geometry);
                }
                ObjectHeader models[2] = {0};
                ObjectHeader *model_refs[2] = {&models[0], &models[1]};
                for (unsigned i = 0; i < 2; ++i) {
                    MATRIX *light = (MATRIX *)(void *)&objects[i];
                    light->m[0][0] = light->m[1][1] = light->m[2][2] = 4096;
                    models[i].list.table = directions;
                    models[i].transform = (TransformObject *)(void *)&objects[i];
                }
                ShipDebrisEffects state = {.debris = {.mask = 4, .records = records},
                                           .trails = {.mask = 4, .records = trail},
                                           .models = model_refs,
                                           .ships = ships,
                                           .lines = lines,
                                           .trail_lines = trail_lines,
                                           .trails_enabled = trails,
                                           .random_state = &seed};
                if (update)
                    ship_effect_debris_update(gte, &state);
                else
                    ship_effect_debris(&effects, &state, 0);
                word(out, seed);
                for (unsigned i = 0; i < 12; ++i) {
                    const DebrisRecord *r = i < 4 ? &records[i] : &trail[i - 4];
                    assert(fwrite(r, 39, 1, out) == 1);
                    assert(fwrite((const uint8_t *)r + 40, 8, 1, out) == 1);
                }
                snapshot(out);
            }
}

static void backdrop_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned enabled = 0; enabled < 4; ++enabled) {
            reset(geometry);
            memset(aux, 0, 65536);
            BackdropState *state = (void *)aux;
            BackdropSprite *sprites = (void *)(aux + 4096);
            BackdropObject *objects = (void *)(aux + 8192);
            TILE *tiles = (void *)(aux + 16384);
            POLY_G4 *quads = (void *)(aux + 24576);
            state->sprite_count = 7;
            state->object_count = 2;
            state->group_count = 2;
            for (unsigned i = 0; i < 2; ++i) {
                state->flags[i] = (enabled >> i) & 1;
                state->sprites[i] = &sprites[i * 7];
                state->objects[i] = &objects[i * 2];
            }
            for (unsigned i = 0; i < 14; ++i) {
                sprites[i].x = i * 17 - 64;
                sprites[i].y = i * 9 - 31;
                sprites[i].z = z_value(geometry);
                setTile(&tiles[i]);
                setSemiTrans(&tiles[i], 1);
                tiles[i].r0 = i * 7;
                tiles[i].g0 = 133;
                tiles[i].b0 = 91;
                tiles[i].w = 2;
                tiles[i].h = 3;
            }
            for (unsigned i = 0; i < 4; ++i) {
                objects[i].start =
                    (VECTOR){-128, geometry == 4 ? -65536 : 64, z_value(geometry), 0};
                objects[i].end = (VECTOR){128, 64, z_value(geometry), 0};
                objects[i].p0 = (VECTOR){-128, 128, z_value(geometry), 0};
                objects[i].p1 = (VECTOR){128, 128, z_value(geometry), 0};
                objects[i].flag_50 = i & 1;
                objects[i].flag_54 = (i >> 1) & 1;
                objects[i].fade = i + 1;
                setPolyG4(&quads[i]);
                setSemiTrans(&quads[i], 1);
                quads[i].r2 = quads[i].r3 = 11;
                quads[i].g2 = quads[i].g3 = 29;
                quads[i].b2 = quads[i].b3 = 47;
            }
            ShipBackdropEffects backdrop = {.state = state, .tiles = tiles, .quads = quads};
            ship_effect_backdrop(&effects, &backdrop);
            snapshot(out);
        }
}

static void fan_cases(FILE *out)
{
    const int32_t counts[] = {-2, 1, 3, 8};
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned effect = 0; effect < 3; ++effect)
            for (unsigned n = 0; n < 4; ++n) {
                reset(geometry);
                memset(aux, 0, 65536);
                VECTOR *position = (void *)aux, *a = (void *)(aux + 64), *b = (void *)(aux + 80);
                *position = (VECTOR){17, -29, z_value(geometry), 0};
                *a = (VECTOR){1, 0, 0, 0};
                *b = (VECTOR){0, 1, 0, 0};
                CVECTOR edge = {173, 93, 219, 0}, center = {19, 211, 87, 0};
                if (effect == 0)
                    ship_effect_flare(&effects, position, 48, edge, 193, SHIP_FLARE_CLASSIC);
                else if (effect == 1)
                    ship_effect_screen_fan(&effects, position, 48, counts[n], edge, center, 193, SHIP_FLARE_CLASSIC);
                else
                    ship_effect_axis_fan(&effects, position, a, b, 48, counts[n], edge, center,
                                         193);
                snapshot(out);
            }
}
static void trail_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned length = 0; length < 10; ++length) {
            int32_t count = length == 8 ? 0 : length == 9 ? -1 : 7;
            reset(geometry);
            memset(aux, 0, 65536);
            Ship *ship = (void *)aux;
            RacerResetBlock *records = (void *)(aux + 1024);
            ship->rate[0] = -13;
            ship->yaw_rate_limit = 17;
            records->value = 0;
            for (unsigned i = 0; i < 7; ++i) {
                RacerResetEntry *entry = &records->entries[i];
                entry->flag = i < length;
                entry->axis_a = (VECTOR){4096, 0, 0, 0};
                entry->axis_b = (VECTOR){0, 4096, 0, 0};
                entry->center = (VECTOR){(int32_t)i * 71 - 120, (int32_t)i * 31 - 50,
                                         z_value(geometry) + (int32_t)i * 77, 0};
                entry->color[0] = 199 - i * 11;
                entry->color[1] = 51 + i * 7;
                entry->color[2] = 93 + i * 13;
            }
            uint32_t counter = 0;
            ship_effect_ship_trail(&effects, ship, records, count, 193, &counter);
            word(out, counter);
            snapshot(out);
        }
}
static void marker_cases(FILE *out)
{
    const int32_t energies[] = {-9, 0, 51, 100, 101, 255};
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned mode = 0; mode < 2; ++mode)
            for (unsigned energy = 0; energy < 6; ++energy) {
                reset(geometry);
                memset(aux, 0, 65536);
                Ship *ship = (void *)aux;
                ship->pos = (VECTOR){17, -29, z_value(geometry), 0};
                ship->up_axis[0] = 23;
                ship->up_axis[1] = -47;
                int16_t phase = energy * 17 - 19;
                const QuadTextureResource *table[8];
                for (unsigned i = 0; i < 8; ++i)
                    table[i] = &textures[i];
                ShipMarkerEffects marker = {table, &phase, &energies[energy], 0, 0, 0};
                ShipMarkerSample sample;
                ship_marker_sample(&sample, &marker, ship, 0, mode);
                ship_effect_marker(&effects, &sample);
                snapshot(out);
            }
}
static void basis_cases(FILE *out)
{
    for (unsigned variant = 0; variant < 12; ++variant) {
        reset(0);
        memset(aux, 0, 65536);
        int16_t *matrix = (void *)aux;
        TrackPoint *points = (void *)(aux + 256);
        TrackFace *face = (void *)(aux + 512);
        points[1] = (TrackPoint){-8192, -4096, 4096};
        points[2] = (TrackPoint){8192, variant * 311, variant * 177};
        points[3] = (TrackPoint){1024, 8192, variant * 233 - 4096};
        for (unsigned i = 0; i < 4; ++i)
            face->point[i] = i;
        ship_effect_face_basis(gte, matrix, points, face);
        for (unsigned i = 0; i < 9; ++i)
            word(out, (uint16_t)matrix[i]);
        snapshot(out);
    }
}

static void primitive_cases(FILE *out)
{
    for (unsigned kind = 0; kind < 4; ++kind)
        for (unsigned semi = 0; semi < 3; ++semi) {
            reset(0);
            int16_t xy[4][2] = {{-13, 17}, {211, 31}, {27, 193}, {251, 171}};
            CVECTOR color = {139, 73, 211, 0};
            if (kind < 2) {
                POLY_F4 *packet = ship_effect_flat_quad(&renderer, xy, color, semi);
                addPrim(&ot[0], packet);
            } else if (kind == 2) {
                POLY_F3 *packet = ship_effect_flat_triangle(&renderer, xy, color, semi);
                addPrim(&ot[0], packet);
            } else
                ship_effect_flat_line(&renderer, xy, 128, color, semi);
            snapshot(out);
        }
}
static void shadow_cases(FILE *out, heap_blk *heap, unsigned alternate)
{
    Ship *ships = (void *)aux;
    memset(aux, 0, 65536);
    for (unsigned i = 0; i < 15; ++i)
        ships[i].cls = i % 8;
    ShipShadow *shadows = ship_effect_shadow_init(heap, ships, &textures[0], alternate);
    for (unsigned i = 0; i < 15; ++i) {
        word(out, shadows[i].intensity);
        for (unsigned bank = 0; bank < 3; ++bank)
            for (unsigned q = 0; q < 16; ++q) {
                const POLY_FT4 *p = &shadows[i].quads[bank][q];
                word(out, p->code);
                word(out, p->r0 | (p->g0 << 8) | (p->b0 << 16));
                word(out, p->u0 | (p->v0 << 8) | (p->clut << 16));
                word(out, p->u1 | (p->v1 << 8) | (p->tpage << 16));
                word(out, p->u2 | (p->v2 << 8));
                word(out, p->u3 | (p->v3 << 8));
            }
    }
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned variant = 0; variant < 8; ++variant) {
            reset(geometry);
            TrackPoint *points = (void *)(aux + 8192);
            TrackFace *face = (void *)(aux + 8448);
            Circuit *circuit = (void *)(aux + 9000);
            Section *section = (void *)(aux + 9600);
            Racer *racers = (void *)(aux + 10000);
            int16_t *order = (void *)(aux + 14000), *phase = (void *)(aux + 14100);
            order[0] = 0;
            order[1] = 2;
            order[2] = 1;
            phase[0] = variant * 17 - 19;
            racers[0].ship_index = 0;
            racers[0].local_view_slot = variant & 1;
            memset(face, 0, sizeof *face);
            face->flags = 1;
            face->normal.vy = variant == 7 ? 0 : -4096;
            memset(points, 0, 4 * sizeof *points);
            section->face = 0;
            for (unsigned i = 0; i < 3; ++i) {
                ships[i].pos = (VECTOR){(int32_t)i * 91, 512, z_value(geometry), 0};
                ships[i].dir[2] = 4096;
                ships[i].lateral_x = 4096;
                ships[i].view_mask = variant == 6 ? 0 : 34;
                ships[i].flags_ec = variant == 0   ? 0
                                    : variant == 1 ? 0x10000
                                    : variant == 2 ? 0x2000
                                    : variant == 3 ? 0x8000
                                                   : 0;
                ships[i].flags = variant == 4 ? 0x10004 : variant == 5 ? 0x10 : 0;
                ships[i].section = section;
            }
            circuit->points = points;
            circuit->faces = face;
            circuit->sections = section;
            ShipShadowEffects state = {.circuit = circuit, .racers = racers,
                .active = &racers[0], .order = order, .phase = phase, .count = 3};
            ShipShadowFrame frame;
            ship_shadow_publish(&frame, &state, ships);
            ship_effect_shadows(&effects, &frame, circuit, shadows, variant & 1);
            word(out, shadows[0].intensity);
            snapshot(out);
        }
}
static void owner_cases(FILE *out)
{
    for (unsigned trails = 0; trails < 2; ++trails) {
        reset(0);
        void *temp = malloc(0x20000), *main_heap = malloc(0x20000);
        assert(temp && main_heap);
        memset(temp, 0xa5, 0x20000);
        memset(main_heap, 0xa5, 0x20000);
        ship_heap_init(temp, 0x20000, main_heap, 0x20000);
        ShipDebrisEffects debris = {.trails_enabled = trails};
        ship_effect_debris_init(&debris, ship_temp_heap);
        DebrisRecord *records = debris.debris.records, *trail_records = debris.trails.records;
        word(out, debris.debris.mask);
        word(out, debris.debris.index);
        word(out, 0); /* Retired retail +0x08, cleared by the debris init. */
        for (unsigned i = 0; i < 381; ++i) {
            word(out, debris.lines[i].len);
            word(out, debris.lines[i].code);
        }
        for (unsigned i = 0; i < 128; ++i) {
            word(out, records[i].lifecycle[0]);
            word(out, records[i].lifecycle[2]);
        }
        if (trails) {
            for (unsigned i = 0; i < 62; ++i) {
                word(out, trail_records[i].lifecycle[0]);
                word(out, trail_records[i].lifecycle[2]);
            }
        }
        const QuadTextureResource *table[24];
        for (unsigned i = 0; i < 24; ++i)
            table[i] = &textures[i % 8];
        ShipParticleStorage storage;
        memset(&storage, 0xa5, sizeof storage);
        ship_effect_particle_init(&storage, ship_temp_heap, table);
        ParticlePoolRecord *fresh = storage.records;
        word(out, storage.index);
        POLY_FT4 *bank = storage.templates;
        for (unsigned i = 0; i < 31; ++i) {
            assert(fresh[i].body.active == 0);
            word(out, fresh[i].body.active);
        }
        for (unsigned i = 0; i < 24; ++i) {
            word(out, bank[i].code);
            word(out, bank[i].u0 | (bank[i].v0 << 8) | (bank[i].clut << 16));
            word(out, bank[i].u1 | (bank[i].v1 << 8) | (bank[i].tpage << 16));
            word(out, bank[i].u2 | (bank[i].v2 << 8));
            word(out, bank[i].u3 | (bank[i].v3 << 8));
        }
        memset(&fresh[30].body, 0, sizeof fresh[30].body);
        fresh[30].body.active = 1;
        fresh[30].body.id = 4;
        fresh[30].body.kind = 7;
        fresh[30].body.data2 = 4096;
        fresh[30].body.src_word = 0x7f997733;
        effects.particles = fresh;
        effects.particle_templates[0] = bank;
        effects.particle_templates[1] = bank + 16;
        ship_effect_particles(&effects);
        snapshot(out);
        effects.particles = particles;
        effects.particle_templates[0] = templates;
        effects.particle_templates[1] = templates + 16;
        shadow_cases(out, ship_temp_heap, trails);
        free(temp);
        free(main_heap);
    }
}
static void screen_cases(FILE *out)
{
    for (unsigned seed = 0; seed < 32; ++seed) {
        reset(0);
        memset(aux, 0, 65536);
        DRAWENV *viewport = (void *)aux;
        viewport->clip.w = 319;
        viewport->clip.h = 240;
        uint32_t state = 0x9234abcd + seed * 1337;
        CVECTOR color = {177, 91, 217, 0};
        CVECTOR corners[4];
        ship_effect_lightning(&state, color, corners);
        ship_effect_screen_shade(&renderer, viewport, corners);
        word(out, state);
        snapshot(out);
    }
    for (unsigned fade = 0; fade < 6; ++fade) {
        reset(0);
        ship_effect_screen_sprite(&effects, 65536 + 160, -65536 + 120, 4096, 67,
                                  (CVECTOR){211, 131, 67, 0}, fade * 63 - 9, NULL);
        snapshot(out);
    }
    for (unsigned semi = 0; semi < 2; ++semi)
        for (unsigned blend = 0; blend < 4; ++blend)
            for (unsigned flat = 0; flat < 2; ++flat) {
                reset(0);
                POLY_FT4 *packet =
                    ship_effect_texture_rect(&renderer, &textures[0], 65536 + 81, -65536 + 43,
                                             65536 + 103, 97, semi, blend, flat);
                addPrim(&ot[0], packet);
                snapshot(out);
            }
}
static void semi_text_cases(FILE *out)
{
    for (int32_t mode = 0; mode < 20; ++mode) {
        reset(0);
        Glyph fonts[4][8];
        memset(fonts, 0, sizeof fonts);
        for (unsigned font = 0; font < 4; ++font)
            for (unsigned code = 0; code < 8; ++code)
                fonts[font][code] = (Glyph){font * 5 + code, code * 2, font + code + 3};
        const QuadTextureResource *table[24];
        for (unsigned i = 0; i < 24; ++i)
            table[i] = &textures[i % 8];
        ShipTextRenderer text = {.fonts = {fonts[0], fonts[1], fonts[2], fonts[3]},
                                 .textures = table,
                                 .texture_base = 1,
                                 .next = (void *)packets,
                                 .head = ot};
        word(out, ship_text_semi(&text, 7, 103, 41, mode, 219));
        snapshot(out);
    }
}
/* First point is behind the eye. Native weather accepts the whole triple
 * by the third point's depth, including its bucket and depth cue. */
static void stepped_weather(void)
{
    reset(0);
    LaneSlot slots[30] = {0};
    slots[0].in_view_range = 1;
    LaneTable table = {.params = {360, 3, 3}, .lane_count = 1};
    table.slots[0] = slots;
    TILE tiles[6] = {0};
    TILE_1 dots[3] = {0};
    for (unsigned i = 0; i < 6; ++i) tiles[i].w = tiles[i].h = 2;
    uint32_t random = 0;
    ship_scene_on = ship_scene_classic = true;
    for (unsigned phase = 1; phase <= 3; ++phase) {
        memset(ot, 0, OT_COUNT * sizeof *ot);
        ship_asset_put32(slots[0].particles + 12, -512);
        ship_asset_put32(slots[0].particles + 60, phase == 3 ? 0 : 512);
        view->x = phase == 1 ? 17 : -15;
        ship_scene_step_begin(phase);
        ship_scene_step_view(0, &(const ShipSceneCamera){0});
        const ShipWeatherEffects weather = {&table, tiles, dots, 0, ship_effect_random(&random) & 3};
        ship_effect_weather(&effects, &weather);
        ship_scene_classic_runs(ot, SCENE_CLASSIC_POOL);
        ship_scene_step_end();
        size_t bytes;
        const uint8_t *block = ship_scene_step_block(phase, &bytes);
        assert(block);
        if (phase == 3) {
            assert(bytes == sizeof(SceneStepView));
            continue;
        }
        struct { SceneStepView step; SceneHeader run; uint32_t tile[3][4]; } sample;
        assert(bytes == sizeof sample);
        memcpy(&sample, block, bytes);
        assert(sample.run.type == SCENE_CLASSIC_RUN && sample.run.flags == ((SCENE_CLASSIC_POOL << 11) | 8));
        assert(sample.tile[0][0] == 3 && sample.tile[0][1] >> 24 == 0x62);
        assert((int16_t)sample.tile[0][2] == (phase == 1 ? 164 : 154));
        assert(sample.tile[0][3] == 0x00020002 && sample.tile[0][1] == sample.tile[2][1]);
    }
    ship_scene_on = ship_scene_classic = false;
}

static void weather_cases(FILE *out)
{
    const int32_t budgets[] = {0, 1, 3, 5, 12, 200};
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned budget = 0; budget < 6; ++budget)
            for (unsigned buffer = 0; buffer < 2; ++buffer) {
                reset(geometry);
                memset(aux, 0, 65536);
                LaneSlot *slots[2] = {(void *)aux, (void *)(aux + 16384)};
                TILE *tiles = (void *)(aux + 32768);
                TILE_1 *dots = (void *)(aux + 49152);
                LaneTable table = {.params = {720, budgets[budget], budgets[budget]},
                                   .lane_count = 2};
                uint32_t state = 0x9432abcd + geometry * 991 + budget;
                for (unsigned i = 0; i < 512; ++i) {
                    tiles[i].w = 3 + i % 4;
                    tiles[i].h = 2 + i % 3;
                }
                for (unsigned lane = 0; lane < 2; ++lane) {
                    table.slots[lane] = slots[lane];
                    for (unsigned row = 0; row < 30; ++row) {
                        LaneSlot *slot = &slots[lane][row];
                        slot->in_view_range = row == 0 || row == 1 || row == 29;
                        for (unsigned p = 0; p < 12; ++p) {
                            uint8_t *point = slot->particles + p * 24 + 4;
                            ship_asset_put32(point, (int32_t)p * 27 - 150);
                            ship_asset_put32(point + 4, (int32_t)row * 3 - 50);
                            int32_t depth = p / 3 == 0   ? 4096
                                            : p / 3 == 1 ? 16384
                                            : p / 3 == 2 ? 64
                                                         : 32767;
                            ship_asset_put32(point + 8, geometry == 2 ? -depth : depth);
                        }
                    }
                }
                ShipWeatherEffects weather = {&table, tiles, dots, buffer, ship_effect_random(&state) & 3};
                ship_effect_weather(&effects, &weather);
                word(out, state);
                snapshot(out);
            }
}
/* Fifteen ring sections over one flat face set at z_value(geometry); branch
 * selects section flags and (nonzero) a branch from section 4 to 10. Zeroes
 * aux first; the retail build also publishes the circuit at 801985d4. */
static Circuit *glow_ring(unsigned geometry, unsigned branch)
{
    memset(aux, 0, 65536);
    Section *sections = (void *)aux;
    TrackPoint *points = (void *)(aux + 8192);
    TrackFace *faces = (void *)(aux + 8448);
    Circuit *circuit = (void *)(aux + 10000);
    points[0] = (TrackPoint){-8192, 0, z_value(geometry) - 4096};
    points[1] = (TrackPoint){8192, 0, z_value(geometry) - 4096};
    points[2] = (TrackPoint){8192, 0, z_value(geometry) + 4096};
    points[3] = (TrackPoint){-8192, 0, z_value(geometry) + 4096};
    for (unsigned i = 0; i < 15; ++i) {
        sections[i].face = i;
        sections[i].pos[0] = (int32_t)i * 371 - 1000;
        sections[i].pos[2] = z_value(geometry);
        sections[i].flags = branch == 1 ? 16 : branch == 2 ? 4 : 8;
        faces[i].flags = 1;
        faces[i].normal = (Normal){i * 17, -4096, (i % 3) * 23};
        for (unsigned p = 0; p < 4; ++p)
            faces[i].point[p] = p;
        sections[i].prev = &sections[(i + 14) % 15];
        sections[i].next = &sections[(i + 1) % 15];
        sections[i].branch = branch && i == 4 ? &sections[10] : NULL;
    }
    circuit->points = points;
    circuit->faces = faces;
    return circuit;
}
static void glow_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned branch = 0; branch < 4; ++branch) {
            reset(geometry);
            Circuit *circuit = glow_ring(geometry, branch);
            Section *sections = (void *)aux;
            VECTOR *position = (void *)(aux + 11000);
            *position = (VECTOR){137, -51, z_value(geometry), 0};
            word(out, ship_effect_near_section(&sections[3], *position) - sections);
            const TrackFace *face = ship_effect_surface_anchor(effects.renderer->gte, circuit, &sections[3], position);
            ship_effect_surface_glow(&effects, circuit, face, position,
                                     (CVECTOR){231, 141, 79, 0}, true, 0);
            word(out, position->vx);
            word(out, position->vy);
            word(out, position->vz);
            snapshot(out);
        }
}
/* 800f639c over glow_ring: camera and ship sections, ship height (the glow
 * weight), and the primary ship's spark, start-handler and countdown-camera
 * bits. Primary index 2 exercises the retail DAT_8019be44 addressing. */
static void track_glow_cases(FILE *out)
{
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned height = 0; height < 4; ++height)
            for (unsigned bits = 0; bits < 8; ++bits) {
                reset(geometry);
                Circuit *circuit = glow_ring(geometry, height);
                Section *sections = (void *)aux;
                VECTOR *position = (void *)(aux + 11000);
                *position = (VECTOR){137 + (int32_t)bits * 211, -51 - (int32_t)height * 900,
                                     z_value(geometry) + 333, 0};
                const uint32_t seed = 0x5eed1234u + geometry * 77 + height * 13 + bits;
                Section *section = &sections[height + 2], *viewed = &sections[(geometry + bits) % 15];
                camera->section = viewed;
                uint32_t state = seed;
                const ShipTrackGlow in = {
                    .circuit = circuit, .random = &state, .sparks = bits & 1,
                    .starting = bits & 2, .countdown_camera = bits & 4};
                ship_effect_track_glow(&effects, &in, section, position, (CVECTOR){201, 117, 63, 0});
                word(out, state);
                word(out, position->vx);
                word(out, position->vy);
                word(out, position->vz);
                snapshot(out);
            }
}
static Glyph hud_fonts[4][64];
static ShipHudResources hud_resources;
static const QuadTextureResource *hud_textures[80];
static ShipTextRenderer hud_text;
static ShipHudWidgets hud;
static void hud_setup(int32_t mode)
{
    reset(0);
    memset(aux, 0, 65536);
    for (unsigned font = 0; font < 4; ++font)
        for (unsigned code = 0; code < 64; ++code)
            hud_fonts[font][code] =
                (Glyph){(code * 3 + font) % 24, (code * 2 + font) % 24, 3 + code % 5};
    memset(&hud_resources, 0, sizeof hud_resources);
    static ShipHudQuads packets;
    hud_resources.quads = &packets;
    for (unsigned i = 0; i < 80; ++i)
        hud_textures[i] = &textures[i % 8];
    hud_text = (ShipTextRenderer){.fonts = {hud_fonts[0], hud_fonts[1], hud_fonts[2], hud_fonts[3]},
                                  .textures = hud_textures,
                                  .texture_base = 1};
    hud_resources.full_bar_textures[0] = &textures[0];
    hud_resources.full_thrust_textures[0] = &textures[2];
    hud_resources.compact_bar_textures[0] = &textures[3];
    hud_resources.compact_thrust_textures[0] = &textures[4];
    hud_resources.full_energy_textures[0] = &textures[6];
    hud_resources.full_energy_textures[1] = &textures[5];
    hud_resources.compact_energy_textures[0] = &textures[7];
    hud_resources.compact_energy_textures[1] = &textures[1];
    hud_resources.compact_hud_icon_texture_base = 24;
    hud = (ShipHudWidgets){.renderer = &renderer,
                           .text = &hud_text,
                           .resources = &hud_resources,
                           .textures = hud_textures,
                           .layout = &ship_hud_retail_layout,
                           .mode = mode,
                           .dither = mode & 1,
                           .shade = 193,
                           .speed_scale = 32};
}
/* A scene without a compatibility consumer has no packet storage. Make sure
 * a four-digit speed, a zero-width bar, its moving cap and the static energy
 * glyphs all survive that path, in the same order as on a feedback page. */
static void hud_scene_only(void)
{
    uint8_t reference[2048];
    size_t size = 0;
    ship_scene_enable(SCENE_DRAW_ALL);
    ship_scene_discard();
    for (unsigned pass = 0; pass < 2; ++pass) {
        hud_setup(0);
        ShipRenderer scratch = {.scratch_only = true};
        if (pass) hud.renderer = &scratch;
        hud.speed_scale = 2;
        Ship ship = {.update_displacement = 2084, .base_max_thrust = 100};
        HudBlink blink = {.timer = -1};
        ship_scene_camera(&(ShipSceneCamera){.aspect = 256, .screen = 256});
        ship_hud_energy(&hud, &ship, &(Racer){0}, 100, 0, &blink);
        ship_hud_pulse(&hud, &ship, 0);
        ship_scene_view(&(DRAWENV){0}, (uint8_t[3]){0}, true, false);
        const uint32_t serial = ship_scene_close(&(DISPENV){0});
        SceneField field;
        const uint8_t *records;
        size_t bytes;
        bool skipped;
        char detail[256];
        assert(serial && ship_scene_take(serial, 0, &field, &records, &bytes, &skipped, detail, sizeof detail));
        size_t used = 0;
        unsigned gauges = 0, glyphs = 0, speeds = 0;
        for (size_t at = 0; at < bytes;) {
            const SceneHeader *head = (const void *)(records + at);
            assert(head->bytes && head->bytes <= bytes - at);
            at += head->bytes;
            if (head->type == SCENE_HUD_DIGITS) {
                const SceneHudDigits *digits = (const void *)head;
                assert(digits->source == SCENE_HUD_SPEED && digits->value == 100032);
                ++speeds;
            } else if (head->type == SCENE_OVERLAY) {
                const SceneOverlay *draw = (const void *)head;
                if (draw->space & SCENE_OVERLAY_GAUGE) {
                    if (draw->gauge.index == SCENE_GAUGE_ENERGY) assert(draw->xy[0][0] == draw->xy[1][0]);
                    if (draw->gauge.index == SCENE_GAUGE_ENERGY + SCENE_GAUGES)
                        assert(draw->xy[1][0] - draw->xy[0][0] == 16);
                    gauges |= 1u << draw->gauge.index;
                } else ++glyphs;
            } else continue;
            assert(used + head->bytes <= sizeof reference);
            if (!pass) memcpy(reference + used, head, head->bytes);
            else assert(used + head->bytes <= size && !memcmp(reference + used, head, head->bytes));
            used += head->bytes;
        }
        assert(gauges == (1u << (2 * SCENE_GAUGES)) - 1 && speeds == 1 && glyphs);
        if (!pass) size = used;
        else assert(used == size);
    }
    ship_scene_enable(0);
}

static void hud_cases(FILE *out)
{
    const int32_t thrust[] = {0, 29, 100, 173};
    for (unsigned mode = 0; mode < 5; ++mode)
        for (unsigned control = 0; control < 4; ++control)
            for (unsigned level = 0; level < 4; ++level) {
                hud_setup(mode);
                Ship *ship = (void *)aux;
                ship->update_displacement = level * 5917;
                ship->base_max_thrust = 100;
                ship->thrust_scalar = thrust[level];
                ship_hud_pulse(&hud, ship, control);
                snapshot(out);
            }
    const int32_t energies[] = {0, 1, 74, 75, 99, 100};
    for (unsigned mode = 0; mode < 5; ++mode)
        for (unsigned e = 0; e < 6; ++e)
            for (unsigned variant = 0; variant < 8; ++variant) {
                hud_setup(mode);
                Ship *ship = (void *)aux;
                Racer *racer = (void *)(aux + 2048);
                racer->flags_0c = variant == 4 ? 0 : 0x200;
                ship->autopilot_time_left = variant == 5;
                ship->flags = variant == 6 ? 1 : 0;
                HudBlink blink = {variant == 0   ? -1
                                  : variant == 1 ? 1
                                  : variant == 2 ? 2
                                  : variant == 7 ? 0
                                                 : 4,
                                  variant & 1};
                int32_t fraction = variant & 1 ? 437 : 0;
                ship_hud_energy(&hud, ship, racer, energies[e], fraction, &blink);
                word(out, blink.timer);
                word(out, blink.on);
                snapshot(out);
            }
    const int32_t timer[] = {0, 1, 60, 120};
    for (unsigned mode = 0; mode < 5; ++mode)
        for (unsigned screen = 0; screen < 2; ++screen)
            for (unsigned variant = 0; variant < 8; ++variant)
                for (unsigned t = 0; t < ((variant >= 3 && variant <= 5) || variant == 7 ? 4u : 1u);
                     ++t) {
                    hud_setup(mode);
                    Ship *ship = (void *)aux;
                    ship->autopilot_time_left = variant == 0 ? 100 : variant == 1 || variant == 2 ? 32 : 0;
                    ship->flags =
                        variant == 3 || variant == 4 || variant == 5 || variant == 7 ? 4 : 0;
                    ship->flags |= variant == 4 || variant == 7 ? 0x4000 : 0;
                    ship->flags_ec = variant == 3 || variant == 7 ? 0x10000
                                     : variant == 5               ? 0x20000
                                                                  : 0;
                    int32_t phase = t * 19 + 11, tick = variant == 2 ? 9 : 3,
                            disabled = variant == 1 ? 1 : 0;
                    hud.screen_mode = screen;
                    hud.phase = phase;
                    hud.tick = tick;
                    hud.disabled = disabled;
                    word(out, ship_hud_icon(&hud, ship, timer[t], timer[3 - t]));
                    snapshot(out);
                }
    for (unsigned mode = 0; mode < 5; ++mode) {
        hud_setup(mode);
        ship_hud_border(&renderer, mode);
        snapshot(out);
    }
}
static void extra_pool_cases(FILE *out)
{
    reset(0);
    memset(aux, 0, 65536);
    ShipSpawnEffects *spawn = (void *)aux;
    for (unsigned bank = 0; bank < 3; ++bank)
        for (unsigned slot = 0; slot < 4; ++slot)
            for (unsigned buffer = 0; buffer < 3; ++buffer) {
                POLY_FT4 *packet = &spawn->packets[bank][slot][buffer];
                memset(packet, 0xa5, sizeof *packet);
                packet->r0 = 113 + bank * 39;
                packet->g0 = 79 + slot * 13;
                packet->b0 = 201 - buffer * 19;
                packet->clut = textures[bank].header.component_2_or_clut;
                packet->x0 = packet->x2 = slot * 41 + bank * 3;
                packet->x1 = packet->x3 = slot * 41 + 29;
                packet->y0 = packet->y1 = buffer * 39 + 17;
                packet->y2 = packet->y3 = buffer * 39 + 46;
            }
    const QuadTextureResource *source[] = {&textures[0], &textures[1], &textures[2]};
    ship_effect_spawn_init(spawn, source);
    SpawnRecord *records = spawn->records;
    for (unsigned slot = 0; slot < 4; ++slot) {
        SpawnRecord *r = &records[slot];
        word(out, r->x);
        word(out, r->y);
        word(out, r->z);
        word(out, r->active | (r->tint_rgb[0] << 8) | (r->tint_rgb[1] << 16) |
                      ((uint32_t)r->tint_rgb[2] << 24));
        word(out, (uint16_t)r->enabled | ((uint32_t)(uint16_t)r->count << 16));
        word(out, (uint16_t)r->life | ((uint32_t)(uint16_t)r->owner << 16));
    }
    for (unsigned bank = 0; bank < 3; ++bank)
        for (unsigned slot = 0; slot < 4; ++slot)
            for (unsigned buffer = 0; buffer < 3; ++buffer) {
                ship_renderer_link(ot, &spawn->packets[bank][slot][buffer]);
            }
    snapshot(out);
    const int32_t weights[] = {-3, 0, 1, 2, 12, 13};
    for (unsigned variant = 0; variant < 9; ++variant)
        for (unsigned w = 0; w < 6; ++w) {
            reset(0);
            memset(aux, 0, 65536);
            Ship *ship = (void *)aux;
            ShipLockOn *lock = (void *)(aux + 4096);
            ship->pickup = variant == 1 ? 6 : 7;
            ship->flags = variant == 4 ? 0 : 0x40;
            ship->target[0] = variant == 6 ? -1 : 2;
            ship->target[1] = 1;
            for (unsigned slot = 0; slot < 2; ++slot) {
                lock->weight[slot] = weights[w];
                lock->phase[slot] = slot ? 17 : 65500;
                lock->visible[slot] = variant == 5 && !slot ? 0 : variant == 8 && !slot ? 2 : 1;
                lock->blocked[slot] = variant == 7 && !slot;
                for (unsigned v = 0; v < 4; ++v)
                    lock->vertices[slot][v] =
                        (VECTOR){65536 + 31 + slot * 90 + v * 19, -65536 + 29 + v * 13, 99, 0};
            }
            for (unsigned tick = 0; tick < 2; ++tick) {
                ship_effect_lock_on(&renderer, ship, lock, &textures[0], variant == 2 ? 2 : 0,
                                    variant == 3, NULL);
                for (unsigned slot = 0; slot < 2; ++slot) {
                    word(out, lock->weight[slot]);
                    word(out, lock->phase[slot]);
                }
                snapshot(out);
            }
        }
}
static void hud_plate_cases(FILE *out)
{
    for (unsigned mode = 0; mode < 5; ++mode)
        for (unsigned variant = 0; variant < 3; ++variant) {
            hud_setup(mode);
            for (unsigned i = 5; i < 8; ++i) {
                QuadTextureResource *texture = &textures[i];
                texture->pixel_x = 256 + variant * 64;
                texture->pixel_y = variant;
                texture->header.component_2_or_clut = 0x7c00 + i * 16 + variant;
                texture->u_top_left[0] = i * 8 + variant;
                texture->v_top_left[0] = variant * 9;
                texture->u_top_right[0] = 40 + i + variant;
                texture->v_top_right[0] = variant * 3;
                texture->u_bottom_left[0] = i;
                texture->v_bottom_left[0] = variant == 2 ? 255 : 20 + i;
                texture->u_bottom_right[0] = 50 + variant;
                texture->v_bottom_right[0] = variant == 2 ? 255 : 30 + i;
            }
            hud_resources.frame_textures[2] = &textures[5];
            hud_resources.split_frame_textures[0] = &textures[6];
            hud_resources.split_border_texture = &textures[7];
            ship_hud_plate(&hud);
            ship_hud_split_border(&hud);
            snapshot(out);
        }
}
static uint32_t route_seed = 0x2468ace1u;
static uint32_t route_random(void)
{
    route_seed ^= route_seed << 13;
    route_seed ^= route_seed >> 17;
    route_seed ^= route_seed << 5;
    return route_seed;
}
static void route_icon_case(FILE *out, unsigned n)
{
    uint32_t r = route_random(), s = route_random();
    unsigned mode = n < 105 ? n % 5 : r % 5, index = (r >> 3) % 3 == 1 ? 2 : (r >> 3) % 3 ? 1 : 0;
    unsigned phase = n < 105 ? n / 5 : (r >> 5) % 21, buffer = (r >> 10) & 1;
    hud_setup(mode);
    Ship *ships = (void *)aux, *ship = &ships[index];
    Section *sections = (void *)(aux + 8192);
    TrackFace *faces = (void *)(aux + 16384);
    Circuit *circuit = (void *)(aux + 20480);
    memset(sections, 0, 40 * sizeof *sections);
    for (unsigned i = 0; i < 40; ++i) {
        sections[i].next = &sections[(i + 1) % 40];
        sections[i].prev = &sections[(i + 39) % 40];
        sections[i].route = (int16_t)(i * 7 + 100);
        sections[i].face = (int16_t)(i * 2);
    }
    for (unsigned i = 0; i < 82; ++i)
        faces[i].flags = (s >> (i % 24)) & 1 ? 0x40 : (uint8_t)(i & 0xbf);
    unsigned at = 20, distance = (s >> 3) % 30;
    Section *start = &sections[at];
    start->flags = (s & 7) == 0 ? 0x10 : (uint8_t)(s & 0xef);
    int ahead = (r >> 12) & 1;
    ship->flags = (ahead ? 8 : 0) | (r & 0xfff0);
    unsigned target = ahead ? (at + distance) % 40 : (at + 40 - distance) % 40;
    SpeedClass speed;
    memset(&speed, 0, sizeof speed);
    uint16_t route = (r >> 14) % 9 == 0 ? 0xffff : (uint16_t)(target * 7 + 100);
    if ((r >> 14) % 9 == 0)
        sections[target].route = -1;
    if ((s >> 8) % 13 == 0)
        route = 999;
    speed.route = ahead ? route : (uint16_t)((s >> 16) | 0x4000);
    speed.backward_warning_route_bytes[0] = (uint8_t)(ahead ? s >> 16 : route);
    speed.backward_warning_route_bytes[1] = (uint8_t)(ahead ? s >> 24 : route >> 8);
    if (!ahead && route == 999)
        speed.route = 999;
    speed.route_icon_sense = (int16_t)((s >> 20) & 1);
    uint8_t mirror = (uint8_t)((s >> 21) & 1);
    int32_t challenge = (s >> 9) % 17 == 0;
    Racer racer;
    memset(&racer, 0, sizeof racer);
    racer.ship_index = (uint8_t)index;
    racer.route_icon_running = (s >> 22) & 1 ? 1 + (r >> 30 == 3) : 0;
    racer.route_icon_closing = (s >> 23) & 1;
    racer.route_icon_substep = (s >> 24) % 3;
    racer.route_icon_phase = phase;
    static const int32_t timers[] = {-1, -1, 0, 1, 2, 5, 3, 4};
    HudBlink blink = {timers[(s >> 26) & 7], (int32_t)((s >> 29) % 6)};
    for (unsigned i = 3; i < 8; ++i) {
        textures[i].pixel_x = 320 + i * 64;
        textures[i].pixel_y = i & 1 ? 256 : 0;
        textures[i].header.component_2_or_clut = 0x7800 + i;
        uint8_t *uv = (uint8_t *)&textures[i] + offsetof(QuadTextureResource, u_top_left);
        for (unsigned b = 0; b < 16; ++b)
            uv[b] = (uint8_t)(i * 29 + b * 13 + (b & 1) * 0x80);
    }
    POLY_FT4 quads[3];
    for (unsigned i = 0; i < 3; ++i) {
        memset(&quads[i], 0x5c, sizeof quads[i]);
        setPolyFT4(&quads[i]);
    }
    memcpy(hud_resources.quads->route_icon_quads, quads, sizeof quads);
    for (unsigned i = 0; i < 5; ++i)
        hud_resources.direction_icon_textures[i] = &textures[3 + i];
    hud.buffer = buffer;
    hud.screen_mode = (r >> 16) % 3;
    hud.font_override = (r >> 18) & 1;
    circuit->faces = faces;
    ship->section = start;
    ShipHudRoute context = {circuit, &speed, challenge, mirror};
    ship_hud_route_icon(&hud, &context, ship, &racer, &blink);
    memcpy(quads, hud_resources.quads->route_icon_quads, sizeof quads);
    word(out, racer.route_icon_running);
    word(out, racer.route_icon_closing);
    word(out, racer.route_icon_substep);
    word(out, racer.route_icon_phase);
    word(out, blink.timer);
    word(out, blink.on);
    for (unsigned i = 0; i < 3; ++i)
        assert(fwrite(&quads[i].r0, 36, 1, out) == 1);
    snapshot(out);
}
static void route_icon_cases(FILE *out)
{
    for (unsigned n = 0; n < 600; ++n)
        route_icon_case(out, n);
}
static void rival_arrow_case(FILE *out, unsigned n)
{
    uint32_t r = route_random(), s = route_random();
    unsigned mode = n % 5, self = (r >> 2) & 3, buffer = (r >> 4) & 1;
    hud_setup(mode);
    Ship *ships = (void *)aux;
    Section *sections = (void *)(aux + 8192);
    TrackFace *faces = (void *)(aux + 16384);
    TrackPoint *points = (void *)(aux + 18432);
    Circuit *circuit = (void *)(aux + 20480);
    memset(sections, 0, 4 * sizeof *sections);
    for (unsigned i = 0; i < 8; ++i) {
        points[i].vx = (int32_t)(i * 4096 + (i & 1 ? 256 : 0));
        points[i].vy = (int32_t)(i * 33);
        points[i].vz = (int32_t)(i * 17);
    }
    for (unsigned i = 0; i < 12; ++i) {
        faces[i].point[0] = (int16_t)(i % 4 * 2 + 1);
        faces[i].point[3] = (int16_t)(i % 4 * 2);
        faces[i].flags = (i % 3 == 2) || ((s >> i) & 1) ? 1 : 0;
    }
    ShipListEntry order[4];
    unsigned permutation = r >> 8;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned pick = permutation % (4 - i);
        permutation /= 4 - i;
        unsigned k = 0;
        for (;; ++k)
            if (!(used >> k & 1) && pick-- == 0)
                break;
        used |= 1u << k;
        order[i] = (ShipListEntry){(int16_t)(i * 3), (int16_t)k};
    }
    int16_t count = (s >> 12) % 7 == 0 ? 1 : 4;
    LapSlot slots[4];
    memset(slots, 0, sizeof slots);
    int16_t lap_length = (s >> 15) & 1 ? 100 : 37;
    for (unsigned i = 0; i < 4; ++i) {
        Ship *ship = &ships[i];
        Section *section = &sections[i];
        section->face = (int16_t)(i * 3);
        section->pos[0] = (int32_t)(i * 4096 + 2048);
        section->pos[1] = 100;
        section->pos[2] = -40;
        ship->pos.vx = section->pos[0] + (int32_t)(route_random() % 32768) - 16384;
        ship->pos.vy = (int32_t)(route_random() % 512);
        ship->pos.vz = (int32_t)(route_random() % 512);
        ship->flags_ec = (route_random() % 9 == 0) ? 0x8000 : 0x10000;
        ship->lap_slot = (int16_t)(3 - i);
        slots[3 - i].pos = (int16_t)(route_random() % 60);
        ship->track_lateral_offset_bytes[0] = ship->track_lateral_offset_bytes[1] = 0x77;
    }
    if (n >= 800) {
        /* Boundary laterals: every rival sits `difference` from self, with
         * a 9..39 gap, so the angle buckets and the tie are exact. */
        static const int16_t differences[] = {0, 14, 15, 29, 30, 44, 45, -14, -15, -29, -30, -44, -45};
        int16_t difference = differences[n % 13], base = (int16_t)((int32_t)(r % 41) - 20);
        count = 4;
        for (unsigned i = 0; i < 4; ++i) {
            Ship *ship = &ships[i];
            int16_t lateral = i == self ? base : (int16_t)(base + difference);
            int32_t dx = -20000;
            while ((int16_t)((int32_t)(0u - (uint32_t)dx * 4352u) >> 16) != lateral)
                ++dx;
            ship->pos.vx = sections[i].pos[0] - dx;
            ship->pos.vy = sections[i].pos[1];
            ship->pos.vz = sections[i].pos[2];
            ship->flags_ec = 0x10000;
            slots[ship->lap_slot].pos = (int16_t)(i == self ? 50 : 50 - 9 - (int32_t)((s >> (i * 5)) % 31));
        }
    }
    Racer racer;
    memset(&racer, 0, sizeof racer);
    racer.ship_index = (uint8_t)self;
    racer.rival_arrow_frame = (int32_t)((s >> 16) % 16) - 1;
    racer.rival_arrow_target_frame = 99;
    racer.rival_arrow_step_ticks = (s >> 20) % 4;
    for (unsigned i = 3; i < 8; ++i) {
        textures[i].pixel_x = 448 + i * 64;
        textures[i].pixel_y = i & 2 ? 0x300 : 0x100;
        textures[i].header.component_2_or_clut = 0x7900 + i;
        uint8_t *uv = (uint8_t *)&textures[i] + offsetof(QuadTextureResource, u_top_left);
        for (unsigned b = 0; b < 16; ++b)
            uv[b] = (uint8_t)(i * 41 + b * 7 + (b & 1) * 0x80);
    }
    POLY_FT4 quads[3];
    for (unsigned i = 0; i < 3; ++i) {
        memset(&quads[i], 0x3c, sizeof quads[i]);
        setPolyFT4(&quads[i]);
    }
    for (unsigned i = 0; i < 4; ++i)
        ships[i].section = &sections[i];
    circuit->points = points;
    circuit->faces = faces;
    memcpy(hud_resources.quads->rival_arrow_quads, quads, sizeof quads);
    for (unsigned i = 0; i < 4; ++i)
        hud_resources.direction_icon_textures[i] = &textures[3 + i];
    hud_resources.pickup_and_rival_textures[3] = &textures[7];
    hud.buffer = buffer;
    ShipHudRival rival = {circuit, order, count, lap_length, slots};
    ship_hud_rival_arrow(&hud, &rival, ships, self, &racer);
    memcpy(quads, hud_resources.quads->rival_arrow_quads, sizeof quads);
    word(out, racer.rival_arrow_frame);
    word(out, racer.rival_arrow_target_frame);
    word(out, racer.rival_arrow_step_ticks);
    for (unsigned i = 0; i < 4; ++i)
        assert(fwrite(ships[i].track_lateral_offset_bytes, 2, 1, out) == 1);
    for (unsigned i = 0; i < 3; ++i)
        assert(fwrite(&quads[i].r0, 36, 1, out) == 1);
    snapshot(out);
}
static void rival_arrow_cases(FILE *out)
{
    for (unsigned n = 0; n < 930; ++n)
        rival_arrow_case(out, n);
}
static void bar_frame_cases(FILE *out)
{
    for (unsigned n = 0; n < 60; ++n) {
        unsigned mode = n % 5;
        hud_setup(mode);
        /* Rows 12..14 and 16..18; the first 10 cases keep the retail rows. */
        static const unsigned rows[6] = {12, 13, 14, 16, 17, 18};
        int32_t values[6][5], retail[6][5];
        const int32_t *const retail_rows[6] = {
            ship_hud_retail_layout.energy_x, ship_hud_retail_layout.energy_y,
            ship_hud_retail_layout.energy_right, ship_hud_retail_layout.thrust_x,
            ship_hud_retail_layout.thrust_y, ship_hud_retail_layout.thrust_right};
        for (unsigned row = 0; row < 6; ++row)
            for (unsigned m = 0; m < 5; ++m) {
                retail[row][m] = retail_rows[row][m];
                values[row][m] = retail[row][m];
                if (n >= 10)
                    values[row][m] = (int32_t)(route_random() % 0x30000) - 0x18000;
            }
        for (unsigned i = 3; i < 7; ++i) {
            textures[i].pixel_x = 512 + i * 64 + n;
            textures[i].pixel_y = n & 1 ? 0x100 : 0x200;
            textures[i].header.component_2_or_clut = 0x7a00 + i * 5 + n;
            uint8_t *uv = (uint8_t *)&textures[i] + offsetof(QuadTextureResource, u_top_left);
            for (unsigned b = 0; b < 16; ++b)
                uv[b] = (uint8_t)route_random();
        }
        ShipHudLayout layout = *hud.layout;
        layout.energy_x = values[0];
        layout.energy_y = values[1];
        layout.energy_right = values[2];
        layout.thrust_x = values[3];
        layout.thrust_y = values[4];
        layout.thrust_right = values[5];
        hud.layout = &layout;
        hud_resources.full_bar_textures[1] = &textures[3];
        hud_resources.full_energy_textures[2] = &textures[4];
        hud_resources.compact_bar_textures[1] = &textures[5];
        hud_resources.compact_energy_textures[2] = &textures[6];
        ship_hud_bar_frames(&hud);
        hud.layout = &ship_hud_retail_layout;
        (void)rows;
        snapshot(out);
    }
}
static void race_timer_cases(FILE *out)
{
    static const int32_t times[] = {-5, 0, 7, 99, 100, 5999, 6000, 12345, 59999, 60000, 1234567, INT32_MIN};
    static const int32_t phases[] = {0, 7, 1, 6, 8};
    for (unsigned n = 0; n < 120; ++n) {
        unsigned mode = n % 5, index = n % 3, link = n / 5 % 3;
        int32_t time = times[n % 12], phase = phases[n / 12 % 5];
        hud_setup(mode);
        Ship *ships = (void *)aux;
        ships[index].race_time = time;
        ships[(index + 1) % 3].race_time = 4321;
        for (unsigned i = 3; i < 5; ++i) {
            textures[i].pixel_x = 576 + i * 64 + n;
            textures[i].pixel_y = n & 1 ? 0x100 : 0x200;
            textures[i].header.component_2_or_clut = 0x7b00 + i * 3 + n;
            uint8_t *uv = (uint8_t *)&textures[i] + offsetof(QuadTextureResource, u_top_left);
            for (unsigned b = 0; b < 16; ++b)
                uv[b] = (uint8_t)route_random();
        }
        hud.screen_mode = link;
        hud_resources.pickup_and_rival_textures[2] = &textures[3];
        hud_resources.frame_textures[1] = &textures[4];
        ship_hud_race_timer(&hud, &ships[index], phase);
        snapshot(out);
    }
}
static void lap_times_cases(FILE *out)
{
    static const int16_t counters[] = {0, -3, 1, 9, 127, 128, 136, 137, 200, 255, 143, 144};
    for (unsigned n = 0; n < 480; ++n) {
        uint32_t r = route_random(), s = route_random();
        unsigned mode = n % 5, index = (r >> 10) % 3, link = (r >> 12) % 3;
        int32_t phase = (r & 1) ? 7 : (int32_t)((r >> 1) % 3);
        uint8_t laps = (uint8_t)((r >> 3) % 6), replay = (uint8_t)((r >> 9) & 1);
        int32_t lap = (r >> 22) % 3 == 0 ? 0 : (int32_t)((r >> 6) % 8) - 1;
        int16_t counter = counters[(r >> 14) % 12];
        int shown = counter > 0 && phase != 7 && (counter < 128 || (counter & 15) >= 9);
        if (mode != 0 && shown && (lap < 2 || lap > 6))
            lap = 2 + (int32_t)((r >> 6) % 5);
        hud_setup(mode);
        Ship *ships = (void *)aux;
        ships[index].lap_number = (int8_t)lap;
        for (unsigned i = 0; i < 5; ++i)
            ships[index].lap_times[i] = (s >> (i * 3)) & 1   ? 0
                                         : (s >> (i * 3 + 1)) & 1 ? -(int32_t)(route_random() % 5000) - 1
                                                                  : (int32_t)(route_random() % 70000);
        for (unsigned i = 3; i < 6; ++i) {
            textures[i].pixel_x = 640 + i * 64 + n;
            textures[i].pixel_y = n & 1 ? 0x100 : 0x200;
            textures[i].header.component_2_or_clut = 0x7d00 + i * 3 + n;
            uint8_t *uv = (uint8_t *)&textures[i] + offsetof(QuadTextureResource, u_top_left);
            for (unsigned b = 0; b < 16; ++b)
                uv[b] = (uint8_t)route_random();
        }
        Racer racer;
        memset(&racer, 0, sizeof racer);
        racer.ship_index = (uint8_t)index;
        racer.lap_banner_timer = counter;
        hud.screen_mode = link;
        hud.font_override = (r >> 20) & 1;
        for (unsigned i = 0; i < 3; ++i)
            hud_resources.lap_time_marker_textures[i] = &textures[3 + i];
        ShipHudLaps race = {phase, laps, replay};
        ship_hud_lap_times(&hud, &race, &ships[index], &racer);
        word(out, (uint32_t)racer.lap_banner_timer);
        snapshot(out);
    }
}
static void pickup_cases(FILE *out)
{
    static const int32_t flashes[] = {0, 8, 7, 23, 1, 15, -1, 16};
    for (unsigned n = 0; n < 400; ++n) {
        uint32_t r = route_random();
        unsigned mode = n % 5, index = (r >> 4) % 3, buffer = (r >> 6) & 1, link = (r >> 8) % 3;
        unsigned pickup = n < 80 ? n / 5 : (r >> 10) % 17;
        int32_t flash = flashes[(r >> 15) % 8];
        if (pickup > 14 && (flash == 0 || (flash & 15) >= 8))
            flash = 1;
        hud_setup(mode);
        Ship *ships = (void *)aux;
        ships[index].pickup = (uint8_t)pickup;
        ships[index].flags = (r >> 18) % 3 == 0 ? 0x4000 : 0x0bff;
        ships[index].flags_ec = (r >> 20) % 3 == 0 ? ((r >> 22) & 1 ? 0x10000 : 0x20000) : 0x8fff;
        for (unsigned i = 3; i < 8; ++i) {
            textures[i].pixel_x = 704 + i * 64 + n;
            textures[i].pixel_y = n & 1 ? 0x100 : 0x200;
            textures[i].header.component_2_or_clut = 0x7e00 + i * 3 + n;
            uint8_t *uv = (uint8_t *)&textures[i] + offsetof(QuadTextureResource, u_top_left);
            for (unsigned b = 0; b < 16; ++b)
                uv[b] = (uint8_t)route_random();
        }
        POLY_FT4 quads[3];
        for (unsigned i = 0; i < 3; ++i) {
            memset(&quads[i], 0x6d, sizeof quads[i]);
            setPolyFT4(&quads[i]);
        }
        Racer racer;
        memset(&racer, 0, sizeof racer);
        racer.ship_index = (uint8_t)index;
        racer.pickup_blink_timer = flash;
        hud.screen_mode = link;
        hud.font_override = (r >> 23) & 1;
        hud.buffer = buffer;
        for (unsigned i = 0; i < 14; ++i)
            hud_resources.pickup_icon_textures[i] = &textures[3 + (i + n) % 5];
        hud_resources.pickup_and_rival_textures[0] = &textures[3];
        hud_resources.pickup_and_rival_textures[1] = &textures[4];
        hud_resources.pickup_and_rival_textures[4] = &textures[5];
        hud_resources.frame_textures[0] = &textures[6];
        memcpy(hud_resources.quads->pickup_narrow_quads, quads, sizeof quads);
        ship_hud_pickup(&hud, &ships[index], &racer);
        memcpy(quads, hud_resources.quads->pickup_narrow_quads, sizeof quads);
        for (unsigned i = 0; i < 3; ++i)
            assert(fwrite(&quads[i].r0, 36, 1, out) == 1);
        snapshot(out);
    }
}
static void standing_cases(FILE *out)
{
    static const int32_t phases[] = {0, 6, 7, 8, 8, 1, 2};
    static const int16_t times[] = {0, 1000, 1550, 999, 500, 551, 550, 499, 26, 25, 76, -5, 32767, -32768};
    static const int32_t countdowns[] = {0, 5, -3, 3, 1};
    static Racer racers[15];
    for (unsigned n = 0; n < 600; ++n) {
        uint32_t r = route_random(), s = route_random();
        unsigned mode = n % 5, buffer = (r >> 3) & 1, link = (r >> 4) % 3, row = (r >> 6) % 15;
        hud_setup(mode);
        Ship *ships = (void *)aux;
        for (unsigned i = 0; i < 15; ++i)
            ships[i].flags_ec = (route_random() & 3) == 0 ? 0x8000 : 0x7fff;
        memset(racers, 0, sizeof racers);
        for (unsigned i = 0; i < 15; ++i) {
            uint32_t q = route_random();
            racers[i].control_type = (q & 3) == 0;
            racers[i].destroyed = (q >> 2) % 5 == 0;
            racers[i].place = (uint8_t)((q >> 5) % 16);
            racers[i].ship_index = (uint8_t)i;
        }
        Racer *racer = &racers[row];
        racer->ship_index = (uint8_t)((r >> 10) % 15);
        racer->checkpoint_time_remaining = times[(r >> 14) % 14];
        racer->lap_mark_flash_timer = countdowns[(r >> 18) % 5];
        racer->final_lap_flash_timer = countdowns[(r >> 21) % 5];
        if ((s & 7) == 0)
            racer->place = racers[(s >> 3) % 15].place;
        uint32_t scores[15];
        uint8_t tallies[0x1f];
        int32_t flashes[15];
        for (unsigned i = 0; i < 15; ++i) {
            scores[i] = route_random() % 100000 | ((s >> 6) & 1 ? 0x8000 : 0);
            uint32_t q = route_random();
            flashes[i] = q & 3 ? (int32_t)(q % 40) - 4 : 0;
        }
        for (unsigned i = 0; i < 0x1f; ++i)
            tallies[i] = (uint8_t)route_random();
        const int32_t phase = phases[(s >> 7) % 7], clock = (int32_t)route_random(),
                      target = (int32_t)((s >> 10) % 16);
        const uint8_t game_type = (uint8_t)((s >> 14) % 5), selection_mode = (uint8_t)((s >> 17) % 4),
                      checkpoints = (s >> 19) % 3 == 0;
        static const char wrong[] = "WRONGWAY", last[] = "LASTLAP";
        memcpy((char *)aux + 28672, wrong, sizeof wrong);
        memcpy((char *)aux + 28700, last, sizeof last);
        const uint8_t *messages[328] = {0};
        messages[205] = (const uint8_t *)aux + 28672;
        messages[327] = (const uint8_t *)aux + 28700;
        const ShipHudStanding race = {phase, clock, target, game_type, selection_mode, checkpoints,
                                      scores, tallies, messages};
        hud.screen_mode = link;
        hud.font_override = (s >> 21) & 1;
        hud.buffer = buffer;
        memcpy(hud_resources.standing_flash_timers, flashes, sizeof flashes);
        hud_resources.frame_textures[3] = &textures[3];
        hud_resources.frame_textures[4] = &textures[4];
        hud_resources.split_frame_textures[1] = &textures[5];
        hud_resources.split_frame_textures[2] = &textures[6];
        ship_hud_standing(&hud, &race, ships, racers, racer);
        word(out, (uint32_t)racer->lap_mark_flash_timer);
        word(out, (uint32_t)racer->final_lap_flash_timer);
        snapshot(out);
    }
}
/* Camera handler identities for the reverse-camera test; never called. */
static void reverse_identity(ViewCamera *camera, Racer *racer) { (void)camera, (void)racer; }
static void forward_identity(ViewCamera *camera, Racer *racer) { (void)camera, (void)racer; }
/* 8010d1b0 over every HUD widget. Sections form a 40-ring with pos/faces
 * for both the route scan and the rival laterals; fonts 8 side glyphs and
 * the [Demo] tag's own pool (8019beac) sit at their retail addresses. */
static void hud_draw_cases(FILE *out)
{
    static const int32_t energies[] = {0, 50, 99, 100, 150, 74};
    static const uint32_t counters[] = {0, 5, 20, 21, 40, 0xffffffffu};
    static Racer racers[15];
    /* Font 8 modes 6..9 read the 9-pixel table (801cdce0) past its 64 HUD
     * glyphs; the side table (801cdf38) follows it and ends below
     * DAT_801ce194. "[Demo]" draws no accent glyph. */
    static Glyph block[200];
    static POLY_FT4 pool[64];
    static const char wrong[] = "WRONGWAY", last[] = "LASTLAP";
    for (unsigned i = 0; i < 200; ++i)
        block[i] = (Glyph){(int16_t)(i * 5 % 200), (int16_t)(i * 3 % 180), (int16_t)(4 + i % 9)};
    for (unsigned n = 0; n < 360; ++n) {
        uint32_t r = route_random(), s = route_random(), q = route_random();
        unsigned link = r % 3, row = (r >> 2) % 15, index = (r >> 6) % 15, buffer = (r >> 10) & 1;
        int32_t demo = (r >> 11) % 4 == 0, disabled = (r >> 13) % 7 == 0;
        int32_t pause = (r >> 16) % 7 == 0 ? 0 : -1, view = (r >> 19) % 4 == 0 ? 2 : (int32_t)((r >> 21) & 1);
        int reverse = (r >> 22) % 6 == 0;
        int32_t target = (r >> 25) & 1 ? (int32_t)index : (int32_t)((index + 1) % 15);
        uint8_t control = (uint8_t)((s >> 0) & 3), laps = (uint8_t)((s >> 2) % 6);
        int32_t phase = (s >> 5) % 5 == 0 ? 7 : (int32_t)((s >> 8) % 3), shade = (s >> 10) & 1 ? 0 : 128;
        int32_t tick = (int32_t)route_random();
        hud_setup(0);
        memcpy(block, hud_fonts[2], sizeof hud_fonts[2]);
        Ship *ships = (void *)aux;
        Section *sections = (void *)(aux + 8192);
        TrackFace *faces = (void *)(aux + 16384);
        TrackPoint *points = (void *)(aux + 18432);
        Circuit *circuit = (void *)(aux + 20480);
        memset(sections, 0, 40 * sizeof *sections);
        for (unsigned i = 0; i < 8; ++i)
            points[i] = (TrackPoint){(int32_t)(i * 4096 + (i & 1 ? 256 : 0)), (int32_t)(i * 33), (int32_t)(i * 17)};
        for (unsigned i = 0; i < 82; ++i) {
            faces[i].point[0] = (int16_t)(i % 4 * 2 + 1);
            faces[i].point[3] = (int16_t)(i % 4 * 2);
            /* Odd faces end the flag-1 lateral scan inside each section. */
            faces[i].flags = (uint8_t)(((q >> (i % 24)) & 1 ? 0x40 : 0) | (i & 1));
        }
        int branched = (s >> 12) % 4;
        unsigned at = (s >> 14) % 40;
        for (unsigned i = 0; i < 40; ++i) {
            Section *section = &sections[i];
            section->route = (int16_t)(i * 7 + 100);
            section->face = (int16_t)(i * 2);
            section->pos[0] = (int32_t)(i * 4096 + 2048);
            section->pos[1] = 100;
            section->pos[2] = -40;
            section->flags = (s >> (i % 8 + 16)) & (i & 1) ? 0x10 : 0;
            int split = (branched == 1 && i == at) || (branched == 2 && i == (at + 1) % 40);
            section->next = &sections[(i + 1) % 40];
            section->prev = &sections[(i + 39) % 40];
            section->branch = split ? &sections[(i + 7) % 40] : NULL;
        }
        LapSlot slots[15];
        memset(slots, 0, sizeof slots);
        uint32_t scores[15];
        uint8_t tallies[0x1f];
        int32_t flashes[15], wrecks[15], energy[15], fraction[15], timers5[15], timers11[15];
        HudBlink route_blinks[15], energy_blinks[15];
        static const int32_t blink_timers[] = {-1, -1, 0, 1, 2, 5, 3, 4};
        for (unsigned i = 0; i < 15; ++i) {
            Ship *ship = &ships[i];
            unsigned k = i == index ? at : (at + 3 + i * 2) % 40;
            ship->section = &sections[k];
            ship->pos.vx = sections[k].pos[0] + (int32_t)(route_random() % 32768) - 16384;
            ship->pos.vy = (int32_t)(route_random() % 512);
            ship->pos.vz = (int32_t)(route_random() % 512);
            uint32_t v = route_random();
            ship->flags = (v & 3) == 0 ? 8 : (v >> 2) % 5 == 0 ? 0x4000 : (v >> 5) % 4 == 0 ? 1 : 0;
            ship->flags_ec = (v >> 8) % 7 == 0 ? 0x8000 : (v >> 11) % 5 == 0 ? 0x20000 : 0x10000;
            ship->flags |= (v >> 14) % 9 == 0 ? 4 : 0;
            ship->hud_warning_draw_count = counters[(v >> 17) % 6];
            ship->update_displacement = (int16_t)((v >> 20) % 4 * 5917);
            ship->base_max_thrust = 100;
            ship->thrust_scalar = (int16_t)((v >> 22) % 174);
            ship->race_time = (int32_t)(route_random() % 70000) - 100;
            ship->lap_number = (int8_t)((v >> 24) % 6);
            for (unsigned j = 0; j < 5; ++j)
                ship->lap_times[j] = (v >> (j + 25)) & 1 ? 0 : (int32_t)(route_random() % 70000);
            ship->pickup = (uint8_t)(route_random() % 15);
            ship->autopilot_time_left = (v >> 30) == 0 ? 0 : (v >> 30) == 1 ? 32 : 100;
            ship->lap_slot = (int16_t)(14 - i);
            ship->track_lateral_offset_bytes[0] = ship->track_lateral_offset_bytes[1] = 0x77;
            slots[14 - i].pos = (int16_t)(route_random() % 60);
            scores[i] = route_random() % 100000;
            uint32_t w = route_random();
            flashes[i] = w & 3 ? (int32_t)(w % 40) - 4 : 0;
            wrecks[i] = (w >> 6) % 6 == 0 ? (int32_t)((w >> 9) % 103) - 2 : -1;
            energy[i] = energies[(w >> 16) % 6];
            fraction[i] = (int32_t)((w >> 19) % 1000);
            timers5[i] = (int32_t)((w >> 22) % 121);
            timers11[i] = (int32_t)((w >> 25) % 121);
            route_blinks[i] = (HudBlink){blink_timers[(w >> 28) & 7], (int32_t)((w >> 29) & 1)};
            energy_blinks[i] = (HudBlink){blink_timers[(w >> 26) & 7], (int32_t)((w >> 31) & 1)};
        }
        if (n < 12)
            wrecks[index] = -1;
        for (unsigned i = 0; i < 0x1f; ++i)
            tallies[i] = (uint8_t)route_random();
        ShipListEntry order[15];
        for (unsigned i = 0; i < 15; ++i)
            order[i] = (ShipListEntry){(int16_t)(i * 3), (int16_t)((i * 7 + n) % 15)};
        int16_t order_count = (q >> 24) % 5 == 0 ? 1 : 15, lap_length = (q >> 27) & 1 ? 100 : 37;
        memset(racers, 0, sizeof racers);
        for (unsigned i = 0; i < 15; ++i) {
            uint32_t v = route_random();
            Racer *each = &racers[i];
            each->control_type = (v & 3) == 0;
            each->destroyed = (v >> 2) % 5 == 0;
            each->place = (uint8_t)((v >> 5) % 16);
            each->ship_index = (uint8_t)i;
            each->flags_0c = (v >> 9) & 1 ? 0x200 : 0;
            each->route_icon_running = (v >> 10) & 1 ? 1 + ((v >> 11) & 1) : 0;
            each->route_icon_closing = (v >> 12) & 1;
            each->route_icon_substep = (v >> 13) % 3;
            each->route_icon_phase = (v >> 15) % 21;
            each->rival_arrow_frame = (int32_t)((v >> 20) % 16) - 1;
            each->rival_arrow_target_frame = 99;
            each->rival_arrow_step_ticks = (v >> 24) % 4;
            each->checkpoint_time_remaining = (int16_t)((v >> 26) * 400);
            each->lap_mark_flash_timer = (int32_t)((v >> 27) & 3);
            each->final_lap_flash_timer = (int32_t)((v >> 29) & 3);
            each->pickup_blink_timer = (int32_t)(route_random() % 40) - 4;
        }
        Racer *racer = &racers[row];
        racer->ship_index = (uint8_t)index;
        SpeedClass speed;
        memset(&speed, 0, sizeof speed);
        speed.route = (q >> 3) % 5 == 0 ? 999 : (uint16_t)(sections[(at + 5) % 40].route);
        speed.backward_warning_route_bytes[0] = (uint8_t)(sections[(at + 35) % 40].route);
        speed.backward_warning_route_bytes[1] = (uint8_t)(sections[(at + 35) % 40].route >> 8);
        speed.route_icon_sense = (int16_t)((q >> 6) & 1);
        uint8_t mirror = (uint8_t)((q >> 7) & 1);
        int32_t challenge = (q >> 8) % 9 == 0;
        uint8_t game_type = (uint8_t)((q >> 11) % 5), selection_mode = (uint8_t)((q >> 14) % 4);
        uint8_t checkpoints = (q >> 16) % 3 == 0;
        int32_t standing_target = (int32_t)((q >> 18) % 16);
        memcpy((char *)aux + 28672, wrong, sizeof wrong);
        memcpy((char *)aux + 28700, last, sizeof last);
        for (unsigned i = 3; i < 8; ++i) {
            textures[i].pixel_x = 448 + i * 64 + n;
            textures[i].pixel_y = n & 1 ? 0x100 : 0x200;
            textures[i].header.component_2_or_clut = 0x7f00 + i * 3 + n;
            uint8_t *uv = (uint8_t *)&textures[i] + offsetof(QuadTextureResource, u_top_left);
            for (unsigned b = 0; b < 16; ++b)
                uv[b] = (uint8_t)route_random();
        }
        POLY_FT4 quads[9];
        for (unsigned i = 0; i < 9; ++i) {
            memset(&quads[i], 0x4b + i, sizeof quads[i]);
            setPolyFT4(&quads[i]);
        }
        memset(pool, 0xa5, sizeof pool);
        for (unsigned i = 0; i < 64; ++i) { /* 80104ac4 prepares the pool. */
            setPolyFT4(&pool[i]);
            setSemiTrans(&pool[i], i & 1);
        }
        uint32_t mode, final_shade, used, e8;
        ShipHudResources *res = &hud_resources;
        res->frame_textures[0] = &textures[6];
        res->frame_textures[1] = &textures[4];
        res->frame_textures[2] = &textures[5];
        res->frame_textures[3] = &textures[3];
        res->frame_textures[4] = &textures[4];
        res->split_frame_textures[0] = &textures[6];
        res->split_frame_textures[1] = &textures[5];
        res->split_frame_textures[2] = &textures[6];
        res->split_border_texture = &textures[7];
        res->full_bar_textures[1] = &textures[3];
        res->full_energy_textures[2] = &textures[4];
        res->compact_bar_textures[1] = &textures[5];
        res->compact_energy_textures[2] = &textures[6];
        for (unsigned i = 0; i < 6; ++i)
            res->pickup_and_rival_textures[i] = &textures[3 + i % 5];
        for (unsigned i = 0; i < 3; ++i)
            res->lap_time_marker_textures[i] = &textures[3 + i];
        for (unsigned i = 0; i < 14; ++i)
            res->pickup_icon_textures[i] = &textures[3 + (i + n) % 5];
        for (unsigned i = 0; i < 5; ++i)
            res->direction_icon_textures[i] = &textures[3 + i];
        memcpy(res->quads->pickup_narrow_quads, quads, 3 * sizeof *quads);
        memcpy(res->quads->rival_arrow_quads, quads + 3, 3 * sizeof *quads);
        memcpy(res->quads->route_icon_quads, quads + 6, 3 * sizeof *quads);
        memcpy(res->standing_flash_timers, flashes, sizeof flashes);
        memcpy(res->route_icon_blinks, route_blinks, sizeof route_blinks);
        memcpy(res->energy_icon_blinks, energy_blinks, sizeof energy_blinks);
        for (unsigned i = 0; i < 15; ++i)
            racers[i].f39c = forward_identity;
        if (reverse)
            racer->f39c = reverse_identity;
        circuit->points = points;
        circuit->faces = faces;
        const uint8_t *messages[328] = {0};
        messages[205] = (const uint8_t *)aux + 28672;
        messages[327] = (const uint8_t *)aux + 28700;
        static ShipExtendedTextRenderer extended;
        extended = (ShipExtendedTextRenderer){.base = hud_text, .font8_side = block + 100,
            .font18_textures = {0, 1, 2, 3}, .font8_textures = {5, 6, 7, 8, 9, 10},
            .side8_textures = {11, 12}, .side9_textures = {13, 14}, .font16_textures = {15, 16, 17, 18}};
        extended.base.fonts[2] = block;
        extended.base.next = pool;
        const ShipHudFrame frame = {
            .route = {circuit, &speed, challenge, mirror},
            .rival = {circuit, order, order_count, lap_length, slots},
            .laps = {phase, laps, (uint8_t)((q >> 22) & 1)},
            .standing = {phase, tick, standing_target, game_type, selection_mode, checkpoints, scores,
                         tallies, messages},
            .extended = &extended,
            .reverse_camera = reverse_identity,
            .wrecks = wrecks,
            .energies = energy,
            .fractions = fraction,
            .timers5 = timers5,
            .timers11 = timers11,
            .setup = &(RosterEntry){.speed_class = control},
            .link_target = target,
            .pause = pause,
            .view = view};
        hud.screen_mode = (int32_t)link;
        hud.font_override = (q >> 23) & 1;
        hud.buffer = (int32_t)buffer;
        hud.shade = shade;
        hud.tick = tick;
        hud.phase = (int32_t)((q >> 25) % 80);
        hud.disabled = disabled;
        ship_hud_draw(&hud, &frame, ships, racers, racer, demo);
        mode = (uint32_t)hud.mode;
        final_shade = (uint32_t)hud.shade;
        used = (uint32_t)(extended.base.next - pool);
        memcpy(quads, res->quads->pickup_narrow_quads, 3 * sizeof *quads);
        memcpy(quads + 3, res->quads->rival_arrow_quads, 3 * sizeof *quads);
        memcpy(quads + 6, res->quads->route_icon_quads, 3 * sizeof *quads);
        memcpy(route_blinks, res->route_icon_blinks, sizeof route_blinks);
        memcpy(energy_blinks, res->energy_icon_blinks, sizeof energy_blinks);
        (void)pool;
        e8 = ships[index].hud_warning_draw_count;
        word(out, mode);
        word(out, final_shade);
        word(out, used);
        word(out, e8);
        word(out, (uint32_t)racer->lap_mark_flash_timer);
        word(out, (uint32_t)racer->final_lap_flash_timer);
        word(out, (uint32_t)racer->lap_banner_timer);
        const Racer *own = &racers[index];
        word(out, (uint32_t)own->route_icon_running);
        word(out, (uint32_t)own->route_icon_closing);
        word(out, (uint32_t)own->route_icon_substep);
        word(out, (uint32_t)own->route_icon_phase);
        word(out, (uint32_t)own->rival_arrow_frame);
        word(out, (uint32_t)own->rival_arrow_target_frame);
        word(out, (uint32_t)own->rival_arrow_step_ticks);
        word(out, (uint32_t)route_blinks[index].timer);
        word(out, (uint32_t)route_blinks[index].on);
        word(out, (uint32_t)energy_blinks[index].timer);
        word(out, (uint32_t)energy_blinks[index].on);
        for (unsigned i = 0; i < 15; ++i)
            assert(fwrite(ships[i].track_lateral_offset_bytes, 2, 1, out) == 1);
        for (unsigned i = 0; i < 9; ++i)
            assert(fwrite(&quads[i].r0, 36, 1, out) == 1);
        for (unsigned i = 0; i < used && i < 64; ++i)
            assert(fwrite(&pool[i].r0, 36, 1, out) == 1);
        snapshot(out);
    }
}
/* Lock-on projection 801582ac/80157be0, appended after the HUD cases:
 * every player, target slots naming each ship, -1 and 20, pickup and flag
 * gates, camera translations, GTE rotations/translations reaching the FLAG
 * rejection and zero depth, aspects and weights wrapping the radii. */
static unsigned lock_on_calls, lock_on_projections, lock_on_rejections;
static uint32_t lock_seed = 0x13572468u;
static uint32_t lock_random(void)
{
    lock_seed = lock_seed * 1103515245u + 12345u;
    return lock_seed >> 8 ^ lock_seed << 13;
}
static void lock_on_target_cases(FILE *out)
{
    static const int32_t aspects[] = {160, 213, 128, -160, 0, 0x7fffffff, 1, 107};
    static const int32_t weights[] = {-3, 0, 1, 12, 13, 0x40000000, -0x40000001, 2};
    static const int32_t translations[] = {0, 500, 4000, -100, 60000, 1, 0x7fff, 30};
    static const int8_t targets[] = {-1, 20, 0, 3, 7, 14};
    for (unsigned n = 0; n < 1200; ++n) {
        reset(n % 6);
        memset(aux, 0, 65536);
        Ship *ships = (void *)aux;
        ShipLockOn *locks = (void *)(aux + 15 * sizeof(Ship));
        const uint8_t player = (uint8_t)(lock_random() % 15);
        const int32_t aspect = aspects[lock_random() % 8];
        for (unsigned i = 0; i < 15; ++i) {
            Ship *ship = &ships[i];
            const unsigned magnitude = lock_random() % 4;
            ship->pos.vx = (int32_t)(lock_random() % 2001) - 1000;
            ship->pos.vy = (int32_t)(lock_random() % 2001) - 1000;
            ship->pos.vz = (int32_t)(lock_random() % 6001) - 1000;
            if (magnitude == 3) {
                ship->pos.vx = (int32_t)lock_random(); ship->pos.vz = (int32_t)lock_random();
            }
            ship->pos.pad = (int32_t)lock_random();
            ship->pickup = lock_random() % 6 ? 7 : (uint8_t)(lock_random() % 14);
            ship->flags = lock_random() % 5 ? 0x40u | lock_random() : lock_random() & ~0x40u;
            for (unsigned slot = 0; slot < 2; ++slot)
                ship->target[slot] = lock_random() % 3 ? (int8_t)(lock_random() % 15) : targets[lock_random() % 6];
        }
        for (unsigned i = 0; i < 15; ++i) {
            for (unsigned b = 0; b < sizeof locks[i]; ++b) ((uint8_t *)&locks[i])[b] = (uint8_t)lock_random();
            for (unsigned slot = 0; slot < 2; ++slot) locks[i].weight[slot] = weights[lock_random() % 8];
        }
        view->x = (int32_t)(lock_random() % 801) - 400;
        view->y = (int32_t)(lock_random() % 801) - 400;
        view->z = n % 7 == 0 ? (int32_t)lock_random() : (int32_t)(lock_random() % 801) - 400;
        gte_write_ctrl(gte, 5, (uint32_t)(int32_t)((int32_t)(lock_random() % 401) - 200));
        gte_write_ctrl(gte, 6, (uint32_t)(int32_t)((int32_t)(lock_random() % 401) - 200));
        gte_write_ctrl(gte, 7, (uint32_t)translations[lock_random() % 8]);
        if (n % 3 == 1) {
            const int32_t c = (int32_t)(lock_random() % 8193) - 4096, s = (int32_t)(lock_random() % 8193) - 4096;
            gte_write_ctrl(gte, 0, (uint16_t)c | (uint32_t)(uint16_t)s << 16);
            gte_write_ctrl(gte, 1, (uint16_t)(-s) | (uint32_t)(uint16_t)c << 16);
            gte_write_ctrl(gte, 2, (uint32_t)(lock_random() & 0xffff0000u) | 0x0800u);
            gte_write_ctrl(gte, 3, lock_random());
            gte_write_ctrl(gte, 4, 4096);
        }
        ShipLockOn before[15];
        memcpy(before, locks, sizeof before);
        ship_lock_on_targets(locks, ships, player, camera, aspect, gte, NULL);
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *bytes = (const uint8_t *)&locks[i];
            for (unsigned b = 0; b < sizeof locks[i]; b += 4)
                word(out, (uint32_t)bytes[b] | (uint32_t)bytes[b + 1] << 8 | (uint32_t)bytes[b + 2] << 16 |
                              (uint32_t)bytes[b + 3] << 24);
            if (i != player) assert(!memcmp(&locks[i], &before[i], sizeof before[i]));
        }
        for (unsigned slot = 0; slot < 2; ++slot) {
            lock_on_projections += locks[player].visible[slot] == 1 && before[player].visible[slot] != 1;
            lock_on_rejections += locks[player].blocked[slot] == 1 && before[player].blocked[slot] != 1;
        }
        for (unsigned i = 0; i < 32; ++i) {
            word(out, gte_read_data(gte, i));
            word(out, gte_read_ctrl(gte, i));
        }
        ++lock_on_calls; ++cases;
    }
    assert(lock_on_projections && lock_on_rejections);
    printf("lock-on targets: %u calls, %u projections, %u rejections\n", lock_on_calls, lock_on_projections,
           lock_on_rejections);
}
/* Spawn pool 8011daa0/8011c598/8011cdcc, appended after the lock-on
 * targets. Emission covers free/occupied/full pools, counts whose low
 * halfword is 1 and random arguments; steps cover every enabled value,
 * state/kind gates and clamp bounds; rendering covers all three enabled
 * branches, owner ships, kind/state/duration countdowns, clipped, rejected and
 * visible projections, every buffer and assorted aspects. */
static unsigned spawn_emits, spawn_fills, spawn_steps, spawn_renders, spawn_drawn;
static void spawn_capture(FILE *out, const SpawnRecord *records, uint32_t state)
{
    for (unsigned slot = 0; slot < 4; ++slot) {
        const uint8_t *bytes = (const uint8_t *)&records[slot];
        for (unsigned b = 0; b < sizeof records[slot]; b += 4)
            word(out, (uint32_t)bytes[b] | (uint32_t)bytes[b + 1] << 8 | (uint32_t)bytes[b + 2] << 16 |
                          (uint32_t)bytes[b + 3] << 24);
    }
    word(out, state);
}
/* Retained packets by bank/slot/buffer. pad1/pad2 are never written by
 * retail and ignored by the GPU, so they stay out of the capture. */
static void spawn_packets(FILE *out, POLY_FT4 *const banks[3])
{
    for (unsigned bank = 0; bank < 3; ++bank)
        for (unsigned i = 0; i < 12; ++i) {
            const POLY_FT4 *p = &banks[bank][i];
            word(out, (uint32_t)p->r0 | (uint32_t)p->g0 << 8 | (uint32_t)p->b0 << 16 | (uint32_t)p->code << 24);
            word(out, (uint16_t)p->x0 | (uint32_t)(uint16_t)p->y0 << 16);
            word(out, (uint32_t)p->u0 | (uint32_t)p->v0 << 8 | (uint32_t)p->clut << 16);
            word(out, (uint16_t)p->x1 | (uint32_t)(uint16_t)p->y1 << 16);
            word(out, (uint32_t)p->u1 | (uint32_t)p->v1 << 8 | (uint32_t)p->tpage << 16);
            word(out, (uint16_t)p->x2 | (uint32_t)(uint16_t)p->y2 << 16);
            word(out, (uint32_t)p->u2 | (uint32_t)p->v2 << 8);
            word(out, (uint16_t)p->x3 | (uint32_t)(uint16_t)p->y3 << 16);
            word(out, (uint32_t)p->u3 | (uint32_t)p->v3 << 8);
        }
}
static void spawn_cases(FILE *out)
{
    _Static_assert(sizeof(SpawnRecord) == 0x74, "retail spawn record");
    static const int16_t lives[] = {-5, 0, 1, 7, -32768, 32767};
    static const int32_t counts[] = {1, 0, 2, 3, -1, 0x10001};
    static const int16_t enables[] = {0, 1, 2, 3, -1, 0x101};
    static const int32_t gates[] = {-1, 0, 1, 2};
    static const int32_t sizes[] = {-50, -1, 0, 4000, 4096, 4097, 5000, 0x7fffffff};
    static const int32_t aspects[] = {160, 213, 128, 1, -160, 0, 0x7fffffff, 107};
    reset(0);
    ShipSpawnEffects *spawn = calloc(1, sizeof *spawn);
    assert(spawn);
    const QuadTextureResource *source[] = {&textures[0], &textures[1], &textures[2]};
    ship_effect_spawn_init(spawn, source);
    SpawnRecord *records = spawn->records;
    POLY_FT4 *const banks[3] = {spawn->packets[0][0], spawn->packets[1][0], spawn->packets[2][0]};
    const QuadTextureResource *frames[16], *fades[8];
    for (unsigned i = 0; i < 16; ++i) frames[i] = &textures[i % 8];
    for (unsigned i = 0; i < 8; ++i) fades[i] = &textures[(i + 3) % 8];
    for (unsigned n = 0; n < 400; ++n) {
        for (unsigned b = 0; b < 4 * sizeof *records; ++b) ((uint8_t *)records)[b] = (uint8_t)lock_random();
        for (unsigned slot = 0; slot < 4; ++slot)
            records[slot].life = n % 9 == 0 ? (int16_t)(1 + slot) : lives[lock_random() % 6];
        uint32_t state = lock_random();
        const int32_t x = (int32_t)lock_random(), y = (int32_t)lock_random(), z = (int32_t)lock_random();
        const int32_t owner = (int32_t)lock_random(), kind = (int32_t)lock_random(), size = (int32_t)lock_random();
        const int32_t count = n % 3 ? counts[lock_random() % 6] : (int32_t)lock_random();
        VECTOR a = {(int32_t)lock_random(), (int32_t)lock_random(), (int32_t)lock_random(), (int32_t)lock_random()};
        VECTOR b = {(int32_t)lock_random(), (int32_t)lock_random(), (int32_t)lock_random(), (int32_t)lock_random()};
        bool free_slot = false;
        for (unsigned slot = 0; slot < 4; ++slot) free_slot |= records[slot].life <= 0;
        ship_effect_spawn(spawn, &state, x, y, z, owner, &a, &b, kind, size, count);
        spawn_capture(out, records, state);
        ++spawn_emits; spawn_fills += free_slot;
    }
    for (unsigned n = 0; n < 600; ++n) {
        for (unsigned b = 0; b < 4 * sizeof *records; ++b) ((uint8_t *)records)[b] = (uint8_t)lock_random();
        const unsigned slot = n % 4;
        SpawnRecord *r = &records[slot];
        r->enabled = enables[n / 4 % 6];
        r->state = gates[lock_random() % 4];
        r->kind = gates[lock_random() % 4];
        r->size = sizes[lock_random() % 8];
        r->random = n % 5 ? (int32_t)(lock_random() % 201) - 100 : (int32_t)lock_random();
        if (n % 7 == 0) { r->scale = (int32_t)(lock_random() % 100); r->decay = -(int32_t)(lock_random() % 200); }
        if (n % 13 == 0) { r->scale = 5; r->decay = -6; } /* scale lands exactly on -1 */
        uint32_t state = lock_random();
        ship_effect_spawn_step(r, &state);
        spawn_capture(out, records, state);
        ++spawn_steps;
    }
    for (unsigned n = 0; n < 900; ++n) {
        reset(n % 3);
        memset(aux, 0, 65536);
        Ship *ships = (void *)aux;
        for (unsigned i = 0; i < 15; ++i) {
            ships[i].pos.vx = (int32_t)(lock_random() % 2001) - 1000;
            ships[i].pos.vy = (int32_t)(lock_random() % 2001) - 1000;
            ships[i].pos.vz = (int32_t)(lock_random() % 4001) - 1000;
            if (lock_random() % 9 == 0) ships[i].pos.vx = (int32_t)lock_random();
        }
        view->x = (int32_t)(lock_random() % 801) - 400;
        view->y = (int32_t)(lock_random() % 801) - 400;
        view->z = n % 11 == 0 ? (int32_t)lock_random() : (int32_t)(lock_random() % 801) - 400;
        for (unsigned b = 0; b < 4 * sizeof *records; ++b) ((uint8_t *)records)[b] = (uint8_t)lock_random();
        for (unsigned slot = 0; slot < 4; ++slot) {
            SpawnRecord *r = &records[slot];
            const unsigned path = lock_random() % 8;
            r->enabled = path < 4 ? 1 : path < 6 ? 2 : path < 7 ? 0 : 3;
            r->life = lock_random() % 6 == 0 ? (int16_t)-(int16_t)(lock_random() % 3) : (int16_t)(1 + lock_random() % (r->enabled == 0 ? 15 : 12));
            r->owner = lock_random() % 4 ? -1 : lock_random() % 3 ? (int16_t)(lock_random() % 15) : (int16_t)(-2 - (int16_t)(lock_random() % 30000));
            r->kind = gates[lock_random() % 4];
            r->state = lock_random() % 3 ? gates[lock_random() % 4] : (int32_t)lock_random();
            r->initial_duration = (int16_t)(lock_random() % 3 ? lock_random() % 3 : lock_random());
            r->duration = (int16_t)lock_random();
            r->x = (int32_t)(lock_random() % 6001) - 3000;
            r->y = (int32_t)(lock_random() % 4001) - 2000;
            r->z = (int32_t)(lock_random() % 30001) - 500;
            if (lock_random() % 10 == 0) r->x = (int32_t)lock_random();
            if (lock_random() % 10 == 0) r->z = (int32_t)lock_random();
            r->a = (VECTOR){(int32_t)(lock_random() % 201) - 100, (int32_t)(lock_random() % 201) - 100,
                            (int32_t)(lock_random() % 201) - 100, (int32_t)lock_random()};
            r->b = (VECTOR){(int32_t)(lock_random() % 21) - 10 + 37, (int32_t)(lock_random() % 21) - 10,
                            (int32_t)(lock_random() % 21) - 10, (int32_t)lock_random()};
            r->size = lock_random() % 8 ? (int32_t)(lock_random() % 6000) : sizes[lock_random() % 8];
            r->scale = lock_random() % 6 ? (int32_t)(lock_random() % 0x100000) : (int32_t)lock_random();
            r->decay = (int32_t)(lock_random() % 20001) - 10000;
            r->random = (int32_t)(lock_random() % 61) - 30;
            r->angle = lock_random() % 9 ? (int32_t)(lock_random() % 8192) - 4096 : (int32_t)lock_random();
        }
        uint32_t state = lock_random();
        const unsigned buffer = n % 3;
        const int32_t aspect = aspects[lock_random() % 8];
        SpawnRecord before[4];
        memcpy(before, records, sizeof before);
        const ShipSpawnFrame frame = {frames, fades, &textures[5], aspect, buffer};
        ShipSpawnView projected;
        ship_effect_spawns_update(gte, view, records, ships, &state, &projected);
        ship_effect_spawns(&effects, spawn, &frame, &projected);
        for (unsigned slot = 0; slot < 4; ++slot)
            spawn_drawn += before[slot].life > 0 &&
                           records[slot].x != (int32_t)((uint32_t)before[slot].x + (uint32_t)before[slot].a.vx);
        spawn_capture(out, records, state);
        spawn_packets(out, banks);
        snapshot(out);
        ++spawn_renders;
    }
    /* Deterministic sweep, straight ahead with a = 0. Lives cycle 1..4 and
     * 5..8 on alternate renders. Segments: enabled 2 across the far fade band
     * (every adjust 0..50), enabled 2 across the near band (every adjust
     * 0..63), enabled 0/1 just inside depth 1024, IR3-only FLAG saturation
     * through TRZ, and |x|/|z| totals exactly at 32767/32768. */
    for (unsigned n = 0; n < 292; ++n) {
        reset(0);
        memset(aux, 0, 65536);
        Ship *ships = (void *)aux;
        view->x = 3; view->y = -5; view->z = 7;
        const int32_t k = (int32_t)n;
        const int32_t depth = n < 102 ? 4096 + 8 * (k / 2) + k % 8
                              : n < 230 ? 1023 - 16 * ((k - 102) / 2) - k % 3
                              : n < 254 ? 1000 + (k - 230)
                              : n < 276 ? 12000 + 1000 * (k - 254) : 30000;
        if (n >= 254 && n < 276) gte_write_ctrl(gte, 7, 20000);
        for (unsigned slot = 0; slot < 4; ++slot) {
            SpawnRecord *r = &records[slot];
            memset(r, 0, sizeof *r);
            r->enabled = n < 230 ? 2 : n < 254 ? (slot & 1 ? 0 : 1) : (int16_t)(slot % 3);
            r->life = (int16_t)(1 + (n * 4 + slot) % 8);
            r->state = 5; r->initial_duration = 3; r->duration = 9; r->owner = -1; r->count = (int16_t)slot;
            r->b.vx = 1; /* a drawn record advances twice: x + a + (a + b) */
            r->size = 4096; r->scale = (int32_t)(0x10000 + n * 0x1000 + slot * 0x300); r->angle = (int32_t)(n * 37 + slot * 500);
            r->tint_rgb[0] = (uint8_t)(n + 1); r->tint_rgb[1] = (uint8_t)(slot * 50); r->tint_rgb[2] = 200;
            r->x = (int32_t)(slot * 40) - 60 - view->x; r->y = -view->y; r->z = depth - view->z;
            if (n >= 276) {
                /* x or z totals land exactly on +-32767 or 32768. */
                const int32_t edge = (n & 1) ? 32767 : 32768;
                if (slot == 0) r->x = edge - view->x;
                if (slot == 1) r->x = -edge - view->x;
                if (slot == 2) { r->x = -view->x; r->z = edge - view->z; }
                if (slot == 3) r->z = 32767 - view->z;
            }
        }
        uint32_t state = 0x5a5a1234u + n;
        const unsigned buffer = n % 3;
        const int32_t aspect = 213;
        SpawnRecord before[4];
        memcpy(before, records, sizeof before);
        const ShipSpawnFrame frame = {frames, fades, &textures[5], aspect, buffer};
        ShipSpawnView projected;
        ship_effect_spawns_update(gte, view, records, ships, &state, &projected);
        ship_effect_spawns(&effects, spawn, &frame, &projected);
        for (unsigned slot = 0; slot < 4; ++slot)
            spawn_drawn += before[slot].life > 0 &&
                           records[slot].x != (int32_t)((uint32_t)before[slot].x + (uint32_t)before[slot].a.vx);
        spawn_capture(out, records, state);
        spawn_packets(out, banks);
        snapshot(out);
        ++spawn_renders;
    }
    assert(spawn_drawn);
    printf("spawn pool: %u emits (%u filled), %u steps, %u renders (%u records drawn)\n", spawn_emits,
           spawn_fills, spawn_steps, spawn_renders, spawn_drawn);
    /* A moving substep eye must reproject the last frame without expiring
     * it or applying either of the PAL position advances again. */
    memset(records, 0, sizeof spawn->records);
    records[0] = (SpawnRecord){.owner = -1, .life = 1, .state = 1, .initial_duration = 1,
                               .size = 4096, .x = -17, .y = 15, .z = 2048, .a.vx = 128};
    const ShipSpawnFrame frame = {frames, fades, &textures[5], 160, 0};
    for (int step = 0; step < 2; ++step) {
        reset(0);
        view->x += step * 1024;
        ShipSpawnView projected;
        ship_effect_spawns_update(gte, view, records, NULL, NULL, &projected);
        ship_effect_spawns(&effects, spawn, &frame, &projected);
        const POLY_FT4 *quad = nextPrim(ot + 32);
        assert(quad == &spawn->packets[0][0][0]);
        assert(quad->x0 == 128 + step * 80 && quad->u0 == 1);
        assert(records[0].x == -17 && records[0].life == 1);
    }
    free(spawn);
}
/* Corner builders 80148780/80148974, appended after the spawn cases: random
 * reset blocks, view positions, ship rows and scales (small, negative and
 * wrapping), outputs in permuted order with pads that must survive, and the
 * 801e5684 quad count wrapping past INT32_MAX. */
static unsigned corner_square_calls, corner_oriented_calls;
static uint32_t corner_seed = 0x2468ace1u;
static uint32_t corner_random(void)
{
    corner_seed = corner_seed * 1103515245u + 12345u;
    return corner_seed >> 7 ^ corner_seed << 15;
}
static int32_t corner_value(unsigned n)
{
    static const int32_t edges[] = {0, 1, -1, 4096, -4096, 0x7fffffff, INT32_MIN, 0x10000, 0xffff, 200};
    switch (corner_random() % 4) {
    case 0: return edges[(corner_random() + n) % 10];
    case 1: return (int32_t)(corner_random() % 8193) - 4096;
    case 2: return (int32_t)(corner_random() % 131073) - 65536;
    default: return (int32_t)corner_random();
    }
}
static void corner_cases(FILE *out)
{
    static const uint8_t orders[][4] = {{0, 1, 2, 3}, {0, 1, 3, 2}, {3, 2, 1, 0}, {1, 3, 0, 2}};
    RacerResetBlock *block = (RacerResetBlock *)aux;
    SVECTOR *points = (SVECTOR *)(aux + 0x1000);
    int32_t count = 0x7ffffff0;
    for (unsigned n = 0; n < 1200; ++n) {
        const bool oriented = n & 1;
        for (unsigned i = 0; i < sizeof *block; ++i) ((uint8_t *)block)[i] = (uint8_t)corner_random();
        const unsigned slot = corner_random() % 7;
        RacerResetEntry *entry = &block->entries[slot];
        /* Retail words: axis_b at +0x10, axis_a at +0x20, center at +0x30. */
        static const unsigned offsets[] = {0x30, 0x34, 0x38, 0x20, 0x24, 0x28, 0x10, 0x14, 0x18};
        for (unsigned i = 0; i < 9; ++i) {
            const int32_t value = corner_value(n);
            memcpy((uint8_t *)entry + offsets[i], &value, 4);
        }
        view->x = corner_value(n); view->y = corner_value(n); view->z = corner_value(n);
        for (unsigned i = 0; i < 4; ++i)
            points[i] = (SVECTOR){(int16_t)corner_random(), (int16_t)corner_random(), (int16_t)corner_random(),
                                  (int16_t)(0x5a00 + i)};
        Ship ship;
        memset(&ship, 0xa5, sizeof ship);
        for (unsigned i = 0; i < 3; ++i) { ship.dir[i] = corner_value(n); ship.up_axis[i] = corner_value(n); }
        ship.lateral_x = corner_value(n); ship.lateral_y = corner_value(n); ship.lateral_z = corner_value(n);
        const int32_t width = corner_value(n), length = corner_value(n);
        /* Unused argument words of 80148974 (the slot before each row). */
        const uint32_t unused[3] = {corner_random(), corner_random(), corner_random()};
        const uint8_t *order = orders[(n >> 1) % 4];
        SVECTOR *o[4] = {&points[order[0]], &points[order[1]], &points[order[2]], &points[order[3]]};
        (void)unused;
        if (oriented)
            ship_effect_oriented_points(camera, entry, &ship, width, length, o[0], o[1], o[2], o[3]);
        else
            ship_effect_square_points(camera, entry, width, &count, o[0], o[1], o[2], o[3]);
        for (unsigned i = 0; i < 4; ++i) assert((uint16_t)points[i].pad == 0x5a00 + i);
        assert(fwrite(points, 4 * sizeof *points, 1, out) == 1);
        word(out, (uint32_t)count);
        if (oriented) ++corner_oriented_calls; else ++corner_square_calls;
        ++cases;
    }
    assert(count < 0);
    printf("corner points: %u square, %u oriented\n", corner_square_calls, corner_oriented_calls);
}
/* 80149930: on-screen and wild record centers (relative to each reset's view
 * object), random oriented-point fields, every class, random trail states and
 * clocks, page selector 0, 1 or another halfword. The unused first, second
 * and fourth arguments are drawn in both builds. */
static unsigned glow_box_calls, glow_box_stamps, glow_box_shifts;
static uint32_t glow_box_value(unsigned n)
{
    return n % 4 ? (uint32_t)((int32_t)(corner_random() % 8193) - 4096) : (uint32_t)corner_value(n);
}
static void glow_box_cases(FILE *out)
{
    RacerResetBlock *blocks = (RacerResetBlock *)aux;
    static Ship ships[15];
    static RacerTrailState trail[15];
    for (unsigned n = 0; n < 1500; ++n) {
        reset(n % 6);
        const unsigned index = corner_random() % 15, player = corner_random() % 15;
        RacerResetBlock *block = &blocks[index];
        for (unsigned i = 0; i < sizeof *block; ++i) ((uint8_t *)block)[i] = (uint8_t)corner_random();
        block->value = (int32_t)(corner_random() % 7);
        uint8_t *entry = (uint8_t *)&block->entries[block->value];
        int32_t center[3];
        if (n % 4) {
            center[2] = (int32_t)(corner_random() % 7001) + 1500;
            center[0] = (int32_t)(corner_random() % (uint32_t)(2 * center[2])) - center[2] / 2;
            center[1] = (int32_t)(corner_random() % (uint32_t)center[2]) - center[2] / 2;
        } else
            for (unsigned i = 0; i < 3; ++i) center[i] = corner_value(n);
        memcpy(entry + 0x30, center, sizeof center);
        Ship *ship = &ships[index];
        /* Retail Ship is 0x16c bytes; the native layout differs, so both
         * builds draw exactly that many bytes. */
        for (unsigned i = 0; i < 0x16c; ++i) {
            const uint8_t byte = (uint8_t)corner_random();
            if (i < sizeof *ship) ((uint8_t *)ship)[i] = byte;
        }
        for (unsigned i = 0; i < 3; ++i) {
            ship->dir[i] = (int32_t)glow_box_value(n);
            ship->up_axis[i] = (int32_t)glow_box_value(n);
        }
        ship->lateral_x = (int32_t)glow_box_value(n);
        ship->lateral_y = (int32_t)glow_box_value(n);
        ship->lateral_z = (int32_t)glow_box_value(n);
        ship->cls = (uint8_t)(corner_random() % 8);
        RacerTrailState *state = &trail[index];
        for (unsigned i = 0; i < sizeof *state; ++i) ((uint8_t *)state)[i] = (uint8_t)corner_random();
        const int32_t clock = (int32_t)corner_random();
        const int16_t page = n % 3 == 0 ? 0 : n % 3 == 1 ? 1 : (int16_t)(corner_random() | 2);
        const uint32_t unused[3] = {corner_random(), corner_random(), corner_random()};
        (void)player; (void)unused;
        const RacerResetEntry *head = &block->entries[block->value];
        ship_effect_glow_fans(&effects, &head->center, ship);
        ship_effect_glow_box(gte, camera, head, ship, state, clock, page);
        if (state->glow_box_clock == clock) ++glow_box_stamps;
        else if (!page) ++glow_box_shifts;
        assert(fwrite(state, sizeof *state, 1, out) == 1);
        snapshot(out);
        ++glow_box_calls;
    }
    /* Exact edges: at depth 160 one unit is one pixel, side runs along x and
     * lift along y, so reset(0)'s view gives an 84x64 box at left = cx + 135,
     * top = cy + 72. Each edge is hit at -1, 0 and +1 with the other axis
     * centered, on both page selectors. */
    static const int32_t lefts[] = {-1, 0, 1, 426, 427, 428}, tops[] = {-1, 0, 1, 190, 191, 192};
    for (unsigned k = 0; k < 24; ++k) {
        reset(0);
        const unsigned index = k % 15, edge = k % 12;
        RacerResetBlock *block = &blocks[index];
        block->value = (int32_t)(k % 7);
        const int32_t center[3] = {(edge < 6 ? lefts[edge] : 200) - 135, (edge < 6 ? 100 : tops[edge - 6]) - 72, 160};
        memcpy((uint8_t *)&block->entries[block->value] + 0x30, center, sizeof center);
        Ship *ship = &ships[index];
        for (unsigned i = 0; i < 3; ++i) { ship->dir[i] = 0; ship->up_axis[i] = i ? 0 : 4096; }
        ship->lateral_x = 0; ship->lateral_y = 4096; ship->lateral_z = 0;
        ship->cls = (uint8_t)(k % 8);
        RacerTrailState *state = &trail[index];
        *state = (RacerTrailState){-7, 0, 0, 0, 0, 0};
        const int16_t page = (int16_t)(k / 12);
        const RacerResetEntry *head = &block->entries[block->value];
        ship_effect_glow_fans(&effects, &head->center, ship);
        ship_effect_glow_box(gte, camera, head, ship, state, 1000 + (int32_t)k, page);
        assert(state->glow_box_width == 84 && state->glow_box_height == 64);
        if (state->glow_box_clock == 1000 + (int32_t)k) ++glow_box_stamps;
        else if (!page) ++glow_box_shifts;
        assert(fwrite(state, sizeof *state, 1, out) == 1);
        snapshot(out);
        ++glow_box_calls;
    }
    printf("glow box: %u calls (%u stamped, %u page-shifted)\n", glow_box_calls, glow_box_stamps,
           glow_box_shifts);
}
/* 80145544: random trail states (stamp at clock, clock - 1 or elsewhere;
 * boxes inside VRAM with areas up to and past 0x1000, zero-width included,
 * and failing boxes reaching outside VRAM, whose VRAM is left as is),
 * racer type bytes, player destroyed bytes, previous readback words and the
 * VRAM box contents. Each case records the result, the state and an FNV-1a
 * hash of the whole 0x1000-word readback buffer after DrawSync. */
static unsigned glow_sample_calls, glow_sample_counted, glow_sample_lit;
static void glow_sample_cases(FILE *out)
{
    static RacerTrailState trail[15];
    static uint32_t pixels[0x1000];
    for (unsigned n = 0; n < 1200; ++n) {
        const unsigned index = corner_random() % 15;
        RacerTrailState *state = &trail[index];
        const int32_t clock = (int32_t)corner_random();
        const unsigned stamp = corner_random() % 5;
        state->glow_box_clock = stamp < 2 ? clock : stamp < 4 ? (int32_t)((uint32_t)clock - 1u) : (int32_t)corner_random();
        state->glow_brightness = n % 7 == 0 ? corner_value(n) : (int32_t)(corner_random() % 600) - 100;
        const unsigned shape = corner_random() % 8;
        /* Shapes 3 and 4 are the exact area limits 0x1000 (64x64) and 0x1001
         * (17x241). Shapes 5 and 6 are failing boxes still sampled under last
         * clock's stamp: left and top -1024..512 and one side up to 2047. */
        const bool failing = shape == 5 || shape == 6;
        const int32_t width = shape == 0 ? 0 : shape == 1 ? (int32_t)(corner_random() % 400) + 60
                            : shape == 3 ? 64 : shape == 4 ? 17 : shape == 5 ? (int32_t)(corner_random() % 2048)
                            : shape == 6 ? (int32_t)(corner_random() % 3) + 1 : (int32_t)(corner_random() % 90) + 1;
        const int32_t height = shape == 2 || shape == 5 ? (int32_t)(corner_random() % 3) + 1
                             : shape == 3 ? 64 : shape == 4 ? 241 : shape == 6 ? (int32_t)(corner_random() % 2048)
                             : (int32_t)(corner_random() % 70) + 1;
        state->glow_box_width = (int16_t)width;
        state->glow_box_height = (int16_t)height;
        if (failing) {
            state->glow_box_x = (int16_t)((int32_t)(corner_random() % 1537) - 1024);
            state->glow_box_y = (int16_t)((int32_t)(corner_random() % 1537) - 1024);
        } else {
            state->glow_box_x = (int16_t)(corner_random() % (uint32_t)(1025 - width));
            state->glow_box_y = (int16_t)(corner_random() % (uint32_t)(513 - height));
        }
        const uint8_t type = corner_random() % 3 ? 0 : (uint8_t)(corner_random() | 1);
        const uint8_t destroyed = corner_random() % 2 ? 0 : (uint8_t)(corner_random() | 1);
        for (unsigned i = 0; i < 0x1000; ++i) {
            const uint32_t r = corner_random();
            const uint32_t low = r % 3 == 0 ? 0x7fff : r % 3 == 1 ? (0x4210 | r >> 9) & 0xffff : r >> 11 & 0xffff;
            const uint32_t high = r % 5 == 0 ? 0xffff : r % 5 == 1 ? 0x4210 : r >> 16;
            pixels[i] = low | high << 16;
        }
        const unsigned area = (unsigned)(width * height), words = (area + 1) / 2;
        if (words && !failing) {
            gpu_gp0(0xa0000000);
            gpu_gp0((uint32_t)(uint16_t)state->glow_box_x | (uint32_t)(uint16_t)state->glow_box_y << 16);
            gpu_gp0((uint32_t)width | (uint32_t)height << 16);
            for (unsigned i = 0; i < words; ++i) {
                const uint32_t r = corner_random();
                gpu_gp0(r % 4 == 0 ? 0x7fff7fffu : r % 4 == 1 ? (0x42104210u | (r & 0x80008000u)) : r);
            }
        }
        const RacerTrailState before = *state;
        int32_t result;
        const uint16_t mask = type ? 0 : destroyed ? 0x4210 : 0x7fff;
        RECT read;
        result = ship_effect_glow_sample(state, mask, clock, pixels, &read);
        if (stamp < 4 && !type && area && area <= 0x1000) {
            assert(read.x == before.glow_box_x && read.y == before.glow_box_y);
            assert(read.w == before.glow_box_width && read.h == before.glow_box_height);
        } else {
            assert(!read.w && !read.h && before.glow_brightness == state->glow_brightness);
        }
        DrawSync(0);
        if (before.glow_brightness != state->glow_brightness) ++glow_sample_counted;
        if (result > 0) ++glow_sample_lit;
        word(out, (uint32_t)result);
        assert(fwrite(state, sizeof *state, 1, out) == 1);
        uint64_t hash = 1469598103934665603ull;
        for (unsigned i = 0; i < 0x4000; ++i) hash = (hash ^ ((uint8_t *)pixels)[i]) * 1099511628211ull;
        assert(fwrite(&hash, 8, 1, out) == 1);
        ++glow_sample_calls;
        ++cases;
    }
    printf("glow sample: %u calls (%u smoothed, %u visible)\n", glow_sample_calls, glow_sample_counted,
           glow_sample_lit);
}
/* 80155e40: type-zero and other racers; actives at and around start * 5,
 * spread past the particle range and at the halfword extremes; retail
 * scalars (10, 15) and other start/length pairs with positive and negative
 * nonzero d, plus d = 510 cases whose width quotient is 513 and 512;
 * random particle tables; alternation bytes 0, 1 and others;
 * billboard scenes whose loaded/count offsets reach the 64-record limit,
 * with preset flag-2 records and block bytes 1 (blocks) and 2 (does not).
 * Record positions lie over glow_ring's sections. Each case records the
 * record position, alternation byte, random state, billboard count and the
 * first 24 bytes of all 96 scene records, RGB0-2 with CODE after a particle
 * burst, then the effects snapshot. The unused first two arguments are
 * drawn in both builds. */
static unsigned burst_calls, burst_particles, burst_glows;
static void burst_cases(FILE *out)
{
    static CallbackRecord record_owner;
    static Racer racers[15];
    static RandomEntry entries[32];
    static uint8_t alternation;
    static uint32_t random_state;
    static QuadRecord quads[96];
    static ShipBillboards scene;
    CallbackRecord *record = &record_owner;
    for (unsigned n = 0; n < 900; ++n) {
        const unsigned geometry = n % 6;
        reset(geometry);
        Circuit *circuit = glow_ring(geometry, corner_random() % 4);
        Section *sections = (void *)aux;
        const bool retail = n % 4 != 0;
        int32_t start = 10, length = 15;
        if (!retail) {
            start = (int32_t)(corner_random() % 36) - 5;
            do length = (int32_t)(corner_random() % 46) - 5; while (length == start);
        }
        int32_t first = start * 5;
        const unsigned pick = corner_random() % 8;
        int32_t active = pick == 0 ? first : pick == 1 ? first + 1 : pick == 2 ? first - 1
                             : pick == 3 ? (corner_random() & 1 ? 32767 : -32768)
                             : pick == 4 ? length * 5 + (int32_t)(corner_random() % 40)
                             : first + (int32_t)(corner_random() % 41) - 10;
        memset(record, 0, sizeof *record);
        record->active = (int16_t)active;
        record->ship_index = (uint8_t)(corner_random() % 15);
        record->x = 137 + (int32_t)(corner_random() % 2001) - 1000;
        record->y = -51 + (int32_t)(corner_random() % 201) - 100;
        record->z = z_value(geometry) + (int32_t)(corner_random() % 2001) - 1000;
        record->pos_pad = (int32_t)corner_random();
        Section *section = &sections[corner_random() % 15];
        uint8_t type = corner_random() % 5 ? 0 : (uint8_t)(corner_random() | 1);
        for (unsigned k = 0; k < 32; ++k) {
            const uint32_t r = corner_random(), q = corner_random();
            entries[k] = (RandomEntry){(int16_t)r, (int16_t)(r >> 16), (int16_t)q,
                                       (int16_t)(q % 3 ? (q >> 16) % 300 : q >> 16)};
        }
        const unsigned alternation_pick = corner_random() % 5;
        const uint8_t alternation_byte = alternation_pick < 2 ? 0 : alternation_pick < 4 ? 1
                                                                   : (uint8_t)corner_random();
        const uint32_t seed = corner_random();
        const int16_t loaded = (int16_t)(corner_random() % 8);
        int16_t count = (int16_t)(loaded + (int32_t)(corner_random() % 70));
        const uint8_t block = n % 9 == 0 ? 1 : n % 9 == 1 ? 2 : 0;
        memset(quads, 0, 96 * (size_t)(sizeof *quads));
        for (unsigned k = 0; k < 96; ++k)
            if (corner_random() % 10 == 0) quads[k].flags = 2;
        const uint32_t unused[2] = {corner_random(), corner_random()};
        if (n == 4 || n == 8) {
            /* d = 510: (n << 9) / d is 513 (clamped) and 512 (not). */
            start = 0;
            length = 102;
            first = 0;
            active = n == 4 ? 511 : 510;
            record->active = (int16_t)active;
            type = 0;
            count = loaded;
        }
        (void)unused;
        record->section = section;
        racers[record->ship_index].control_type = type;
        alternation = alternation_byte;
        random_state = seed;
        scene = (ShipBillboards){.records = quads, .capacity = 96, .loaded = loaded, .count = count,
                                 .block_insertion = block == 1};
        const ShipExpandingBurst inputs = {.gte = gte, .circuit = circuit, .racers = racers,
            .alternation = &alternation, .random_state = &random_state, .start = start, .length = length};
        ShipWeaponOutput output = {0};
        const ShipWeapons weapons = {.burst = &inputs, .output = &output};
        ship_effect_expanding_burst(record, &weapons);
        assert(output.kind == (type ? SHIP_WEAPON_NONE : SHIP_WEAPON_BURST));
        const ShipWeaponView view = {.effects = &effects, .billboards = &scene, .entries = entries};
        ShipWeaponSample sample;
        ship_weapon_sample(&sample, &weapons, record, NULL);
        const int32_t saved_x = record->x;
        record->x = 0;
        alternation ^= 1;
        ship_weapon_emit(&view, &sample);
        alternation ^= 1;
        record->x = saved_x;
        word(out, (uint32_t)record->x);
        word(out, (uint32_t)record->y);
        word(out, (uint32_t)record->z);
        word(out, alternation);
        word(out, random_state);
        word(out, (uint16_t)scene.count);
        for (unsigned k = 0; k < 96; ++k)
            assert(fwrite(&quads[k], 24, 1, out) == 1);
        /* After a particle burst the last GTE work is its 32 DPCS steps, so
         * RGB0-2 including CODE (masked by snapshot) are this call's. */
        if (!type && first < (int16_t)active)
            for (unsigned r = 20; r < 23; ++r) word(out, gte_read_data(gte, r));
        snapshot(out);
        if (!type) {
            if (first < (int16_t)active) ++burst_particles;
            else ++burst_glows;
        }
        ++burst_calls;
    }
    printf("expanding burst: %u calls (%u particle bursts, %u surface glows)\n", burst_calls,
           burst_particles, burst_glows);
}
/* Drain notify 8015ba80, appended after the expanding burst: the mode-1
 * marker over targets 0, 7 and 14 (record kind_data[0]) for every
 * geometry and the energies around the fill bounds. Every ship has its own
 * position, phase and energy, so the target alone must be drawn. */
static void drain_marker_cases(FILE *out)
{
    static const int32_t energies[] = {-9, 0, 51, 100, 101, 255};
    static const unsigned targets[] = {0, 7, 14};
    for (unsigned geometry = 0; geometry < 6; ++geometry)
        for (unsigned t = 0; t < 3; ++t)
            for (unsigned energy = 0; energy < 6; ++energy) {
                reset(geometry);
                memset(aux, 0, 65536);
                const unsigned target = targets[t];
                Ship *ships = (void *)aux;
                int16_t phases[15];
                int32_t energy_values[15];
                for (unsigned i = 0; i < 15; ++i) {
                    ships[i].pos = (VECTOR){17 + ((int32_t)i - (int32_t)target) * 700, -29 + (int32_t)i * 13,
                                            z_value(geometry), 0};
                    ships[i].up_axis[0] = 23 + (int32_t)i;
                    ships[i].up_axis[1] = -47;
                    phases[i] = (int16_t)((int32_t)energy * 17 - 19 + (int32_t)i * 101);
                    energy_values[i] = energies[(energy + i) % 6];
                }
                energy_values[target] = energies[energy];
                const QuadTextureResource *table[8];
                for (unsigned i = 0; i < 8; ++i)
                    table[i] = &textures[i];
                const ShipMarkerEffects marker = {table, phases, energy_values, 0, 0, 0};
                const ShipWeaponView view = {.effects = &effects};
                CallbackRecord record = {.kind_data = {(uint8_t)target, 0x5a}};
                ShipWeaponOutput output = {0};
                const ShipWeapons weapons = {.ships = ships, .output = &output};
                ship_drain_draw(&record, &weapons);
                assert(output.kind == SHIP_WEAPON_DRAIN && output.target == target);
                ShipWeaponSample sample;
                ship_weapon_sample(&sample, &weapons, &record, &marker);
                ship_weapon_emit(&view, &sample);
                snapshot(out);
            }
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    initialize();
    particle_cases(out);
    particle_scene_size();
    event_cases(out);
    stepped_smoke();
    world_effects();
    stepped_weather();
    hull_cases(out);
    debris_cases(out);
    backdrop_cases(out);
    fan_cases(out);
    trail_cases(out);
    marker_cases(out);
    basis_cases(out);
    primitive_cases(out);
    glow_cases(out);
    track_glow_cases(out);
    weather_cases(out);
    screen_cases(out);
    semi_text_cases(out);
    hud_cases(out);
    extra_pool_cases(out);
    owner_cases(out);
    hud_plate_cases(out);
    route_icon_cases(out);
    rival_arrow_cases(out);
    bar_frame_cases(out);
    race_timer_cases(out);
    lap_times_cases(out);
    pickup_cases(out);
    standing_cases(out);
    hud_draw_cases(out);
    lock_on_target_cases(out);
    spawn_cases(out);
    corner_cases(out);
    glow_box_cases(out);
    glow_sample_cases(out);
    burst_cases(out);
    drain_marker_cases(out);
    assert(fclose(out) == 0);
    hud_scene_only();
    printf("effects: %u retail graphics/effect scenarios\n", cases);
    return 0;
}