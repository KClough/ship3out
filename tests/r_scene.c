#include "scene/scene.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void read_scene(DecodedScene *scene, const void *packet, size_t bytes)
{
    char error[160];
    if (!scene_read(scene, packet, bytes, 0, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        abort();
    }
}

static void sized_sprites(void)
{
    struct {
        SceneField field;
        SceneEffectCamera camera;
        SceneEffect particle;
        SceneContact floor;
        SceneEffect extra;
        uint8_t smoke[SCENE_EFFECT_BASE_BYTES];
        SceneView view;
    } packet = {
        .field = {.head = {SCENE_FIELD, SCENE_FIELD_FULL, sizeof(SceneField)}, .serial = 1,
                  .generation = 1, .views = 1, .display = {0, 0, 320, 240}},
        .camera = {.head = {SCENE_EFFECT_CAMERA, 0, sizeof(SceneEffectCamera)}, .screen = 160},
        .particle = {.head = {SCENE_EFFECT, 0, sizeof(SceneEffect)}, .kind = SCENE_EFFECT_SIZED,
            .corners = 4, .flags = SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI,
            .space = SCENE_EFFECT_VOLUME | SCENE_EFFECT_PARTICLE | SCENE_EFFECT_WALL,
            .motion_key = SCENE_EFFECT_KEY_PARTICLE | 3, .wall.normal = {4096, 0, 0},
            .sprite = {.anchor = {0, 0, 40000}, .scale = {.size = 64, .mode = SCENE_SIZE_GROW}}},
        .view = {.head = {SCENE_VIEW, 0, sizeof(SceneView)}, .screen = 160},
    };
    SceneEffect smoke = {.head = {SCENE_EFFECT, 0, SCENE_EFFECT_BASE_BYTES}, .kind = SCENE_EFFECT_SIZED,
        .corners = 4, .flags = SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI, .space = SCENE_EFFECT_VOLUME,
        .motion_key = SCENE_EFFECT_KEY_EVENT | 4,
        .sprite.scale = {.size = 40, .mode = SCENE_SIZE_SMOKE, .dqa = -50, .dqb = 0x1400000}};
    memcpy(packet.smoke, &smoke, sizeof packet.smoke);
    packet.extra = packet.particle;
    packet.extra.motion_key |= SCENE_EFFECT_PRIVATE;
    packet.extra.sprite.anchor[2] = 70000;
    packet.floor = (SceneContact){.head = {SCENE_CONTACT, 0, sizeof(SceneContact)},
        .key = packet.extra.motion_key, .plane.normal = {0, -4096, 0}};
    DecodedScene scene = {0};
    scene.vram = calloc(SCENE_VRAM_W * SCENE_VRAM_H, sizeof *scene.vram);
    assert(scene.vram);
    read_scene(&scene, &packet, sizeof packet);
    ++packet.field.serial;
    packet.particle.sprite.anchor[2] = 39000;
    read_scene(&scene, &packet, sizeof packet);
    const DecodedEffect *old = scene_previous_effect(&scene, 0, packet.particle.motion_key);
    assert(old && old->draw.sprite.anchor[2] == 40000 && old->draw.wall.normal[0] == 4096);
    old = scene_previous_effect(&scene, 0, packet.extra.motion_key);
    assert(old && old->draw.sprite.anchor[2] == 70000);
    assert(scene.effects[2].draw.sprite.scale.dqa == -50);
    assert(!scene.views[0].remastered.contact_count && scene.remastered.private_floors[0][0].count == 1);
    assert(scene.remastered.private_floors[0][0].planes[0].key == packet.extra.motion_key);
    char error[160];
    ++packet.field.serial;
    packet.particle.sprite.scale.mode = SCENE_SIZE_PERSPECTIVE; /* not a volume */
    assert(!scene_read(&scene, (void *)&packet, sizeof packet, 0, error, sizeof error));
    packet.particle.sprite.scale.mode = SCENE_SIZE_GROW;
    smoke.sprite.scale.mode = SCENE_SIZE_SMOKE + 1;
    memcpy(packet.smoke, &smoke, sizeof packet.smoke);
    assert(!scene_read(&scene, (void *)&packet, sizeof packet, 0, error, sizeof error));
    smoke.sprite.scale.mode = SCENE_SIZE_SMOKE;
    smoke.motion_key = SCENE_EFFECT_KEY_PARTICLE;
    memcpy(packet.smoke, &smoke, sizeof packet.smoke);
    assert(!scene_read(&scene, (void *)&packet, sizeof packet, 0, error, sizeof error));
    scene_free(&scene);
}

int main(void)
{
    sized_sprites();
    DecodedScene scene = {0};
    /* VRAM is already resident; these replies contain no texture updates. */
    scene.vram = calloc(SCENE_VRAM_W * SCENE_VRAM_H, sizeof *scene.vram);
    assert(scene.vram);
    const SceneField field = {.head = {SCENE_FIELD, 0, sizeof field}, .serial = 1,
                             .generation = 1, .views = 1, .display = {0, 0, 512, 384}};
    struct { SceneField field; SceneView view; } base = {
        field, {.head = {SCENE_VIEW, 0, sizeof(SceneView)}, .screen = 256, .aspect = 160,
                .rotation = {4096, 0, 0, 0, 4096, 0, 0, 0, 4096}},
    };
    read_scene(&scene, &base, sizeof base);

    const SceneEffectCamera camera = {.head = {SCENE_EFFECT_CAMERA, 0, sizeof camera}, .screen = 160};
    const SceneStepView step = {.head = {SCENE_STEP_VIEW, 0, sizeof step}, .phase = 1};
    SceneRaceMotion motion = {.head = {SCENE_RACE_MOTION, 0, sizeof motion}, .phase = 1, .steps = 4};
    const SceneEffect fire = {.head = {SCENE_EFFECT, 0, SCENE_EFFECT_BASE_BYTES},
        .kind = SCENE_EFFECT_PIXELS, .corners = 4, .flags = SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI,
        .clut = 17, .motion_key = SCENE_EFFECT_KEY_PARTICLE | 1};
    const SceneContact floor = {.head = {SCENE_CONTACT, 0, sizeof floor}, .key = fire.motion_key,
                                .plane = {.normal = {0, -4096, 0}}};
    SceneEffect glint = {.head = {SCENE_EFFECT, 0, SCENE_EFFECT_BASE_BYTES},
        .kind = SCENE_EFFECT_ROAD_GLINT, .corners = 4, .flags = SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI,
        .tpage = 1u << 5, .motion_key = SCENE_EFFECT_KEY_GLINT | (6 * SCENE_ROAD_GLINTS + 1),
        .glint = {.center = {0, 0, 1500}, .size_jitter = -1}};
    const SceneEffect glow = {.head = {SCENE_EFFECT, 0, SCENE_EFFECT_BASE_BYTES},
        .kind = SCENE_EFFECT_ROAD_GLOW, .road = {.ship = 6, .center = {0, 0, 1900}}};
    uint8_t packet[sizeof base + sizeof step + (R_KEYED_CONTACTS + 1) * sizeof floor +
                   sizeof camera + 3 * SCENE_EFFECT_BASE_BYTES + sizeof motion];
    size_t at = 0;
    memcpy(packet + at, &field, sizeof field); at += sizeof field;
    memcpy(packet + at, &step, sizeof step); at += sizeof step;
    /* Even with more planes than fit the shader, the native contact below
     * survives. The supplemental planes belong only to this step. */
    SceneContact extra = floor;
    extra.key |= SCENE_EFFECT_PRIVATE;
    for (unsigned i = 0; i < R_KEYED_CONTACTS; ++i) {
        extra.plane.point[1] = i;
        memcpy(packet + at, &extra, sizeof extra); at += sizeof extra;
    }
    memcpy(packet + at, &floor, sizeof floor); at += sizeof floor;
    memcpy(packet + at, &camera, sizeof camera); at += sizeof camera;
    memcpy(packet + at, &fire, SCENE_EFFECT_BASE_BYTES); at += SCENE_EFFECT_BASE_BYTES;
    memcpy(packet + at, &glint, SCENE_EFFECT_BASE_BYTES); at += SCENE_EFFECT_BASE_BYTES;
    memcpy(packet + at, &glow, SCENE_EFFECT_BASE_BYTES); at += SCENE_EFFECT_BASE_BYTES;
    memcpy(packet + at, &motion, sizeof motion);
    read_scene(&scene, packet, at + sizeof motion);

    /* This PAL field contains no new motion. The impact frame stays visible. */
    read_scene(&scene, &field, sizeof field);
    assert(scene.motion.phase == 1 && scene.step_phase == 1);
    assert(scene.step_end[0] - scene.step_first[0] == 3);
    assert(scene.step_effects[scene.step_first[0]].draw.clut == fire.clut);
    assert(!scene.views[0].remastered.contact_count && scene.remastered.step_contacts[0].count == 1);
    assert(scene.remastered.step_contacts[0].planes[0].key == fire.motion_key);
    assert(scene.remastered.private_floors[1][0].count == R_KEYED_CONTACTS);
    assert(scene.remastered.private_floors[1][0].planes[R_KEYED_CONTACTS-1].plane.point[1] == R_KEYED_CONTACTS-1);

    /* The next substep moves the reflection along the track but drops the
     * impact. A field-only reply must not lose either interpolation endpoint. */
    SceneStepView next = step;
    next.phase = motion.phase = 2;
    glint.glint.center[2] = 1610;
    motion.player[0] = (SceneRacePlayer){.view = 1, .camera = {0, 0, -1354},
        .camera_rotation = {4096, 0, 0, 0, 4096, 0, 0, 0, 4096}};
    /* A new visibility list must not make this a new PAL camera endpoint. */
    const uint32_t version = scene.draw_version;
    base.field.head.flags = SCENE_FIELD_WORLD;
    memcpy(packet, &base, sizeof base);
    base.field.head.flags = 0;
    at = sizeof base;
    memcpy(packet + at, &next, sizeof next); at += sizeof next;
    memcpy(packet + at, &camera, sizeof camera); at += sizeof camera;
    memcpy(packet + at, &glint, SCENE_EFFECT_BASE_BYTES); at += SCENE_EFFECT_BASE_BYTES;
    memcpy(packet + at, &motion, sizeof motion); at += sizeof motion;
    read_scene(&scene, packet, at);
    assert(!scene.previous && scene.draw_version != version);
    read_scene(&scene, &field, sizeof field);
    assert(scene.step_phase == 2 && scene.step_end[0] - scene.step_first[0] == 1);
    assert(!scene.remastered.step_contacts[0].count);
    assert(!scene.remastered.private_floors[1][0].count);
    assert(scene.remastered.road_previous);
    const RRoadSample *current = &scene.remastered.road_samples[scene.remastered.road_sample][0];
    const RRoadSample *prior = &scene.remastered.road_samples[scene.remastered.road_sample ^ 1u][0];
    assert(!(current->glows & (1u << 6)) && (prior->glows & (1u << 6)));
    assert((current->glints[1] & prior->glints[1]) == (1u << 6));
    assert(!current->glints[0] && !current->glints[2]);
    const unsigned key = glint.motion_key & 0x0fffffffu;
    assert(current->glint[key][2] - prior->glint[key][2] == 110);
    assert(prior->glint_pixels[key] == 2 && current->glint_pixels[key] == 4);

    base.field.serial++;
    read_scene(&scene, &base, sizeof base);
    assert(!scene.step_phase && !scene.motion.phase);
    assert(!scene.remastered.road_previous && !scene.remastered.road_samples[scene.remastered.road_sample][0].glints[1]);
    assert(scene.previous);
    base.field.serial++;
    base.view.aspect = 213;
    read_scene(&scene, &base, sizeof base);
    assert(!scene.previous);
    base.field.serial++;
    read_scene(&scene, &base, sizeof base);
    assert(scene.previous);

    /* A Full publication may be skipped. The next one refers to the
     * last delivered slots, including their transparent draw counts. */
    struct {
        SceneField field;
        SceneMesh mesh;
        SceneDraw draw;
        SceneModel model;
        int16_t vertices[10];
        SceneInstance object;
        SceneModelFace face;
        SceneView view;
    } full = {
        .field = base.field,
        .mesh = {.head = {SCENE_MESH, 0, sizeof(SceneMesh)}, .id = SCENE_MESH_BATCH,
                 .generation = 1, .revision = 1},
        .draw = {.head = {SCENE_TRACK, 0, sizeof(SceneDraw)}, .mesh = SCENE_MESH_BATCH,
                 .corners = 3, .flags = SCENE_DRAW_SEMI, .color = {{91}}},
        .model = {.head = {SCENE_MODEL, 0, sizeof(SceneModel) + 20}, .vertices = 3},
        .object = {.head = {SCENE_INSTANCE, 0, sizeof(SceneInstance) + sizeof(SceneModelFace)},
                   .owner = SCENE_OWNER_TRACK + 7, .mode = SCENE_MODEL_WORLD, .translation = {123}},
        .face = {.corners = 3, .indices = {0, 1, 2}, .flags = SCENE_DRAW_SEMI},
        .view = base.view,
    };
    full.field.head.flags = SCENE_FIELD_FULL;
    full.field.serial++;
    read_scene(&scene, &full, sizeof full);
    struct { SceneField field; SceneHeader repeat, ref; SceneView view; } reuse = {
        full.field, {SCENE_TRACK_REPEAT, 1, sizeof(SceneHeader)},
        {SCENE_SCENERY_REF, 7, sizeof(SceneHeader)}, full.view,
    };
    reuse.field.serial += 2;
    read_scene(&scene, &reuse, sizeof reuse);
    assert(scene.draw_count == 1 && scene.draws[0].color[0][0] == 91);
    assert(scene.remastered.model_semis == 1 && scene.remastered.world_semis == 1);
    assert(scene.remastered.instance_bytes == full.object.head.bytes);
    assert(!memcmp(scene.remastered.instances, &full.object, sizeof full.object));

    /* A retail visibility change on the held field may omit everything,
     * then return to this object with a new subdivision selector. */
    base.field = reuse.field;
    base.field.head.flags = SCENE_FIELD_RETAIL | SCENE_FIELD_WORLD;
    read_scene(&scene, &base, sizeof base);
    assert(!scene.draw_count && !scene.remastered.model_instances);
    struct { SceneField field; SceneHeader ref; SceneDraw draw; SceneView view; } retail = {
        base.field, reuse.ref, full.draw, full.view,
    };
    retail.draw.batch_selector = 6;
    read_scene(&scene, &retail, sizeof retail);
    assert(scene.draws[0].batch_selector == 6 && scene.remastered.model_semis == 1);
    assert(!memcmp(scene.remastered.instances, &full.object, sizeof full.object));
    reuse.field = retail.field;
    read_scene(&scene, &reuse, sizeof reuse);
    assert(scene.draws[0].batch_selector == 6 && scene.remastered.world_semis == 1);
    reuse.field.head.flags = SCENE_FIELD_RETAIL;

    /* Switching from expanded R to packed Classic replaces the bank.
     * A reference still occupies a whole model before the next GP0 run. */
    struct {
        SceneField field;
        SceneModel mesh;
        int16_t pairs[12];
        SceneClassicInstance object;
        uint8_t triangle[12];
        SceneView view;
    } classic = {
        .field = reuse.field,
        .mesh = {.head = {SCENE_CLASSIC_MODEL, 0, sizeof(SceneModel) + 24}, .vertices = 3},
        .object = {.pose = {.head = {SCENE_CLASSIC_INSTANCE, 0, sizeof(SceneClassicInstance) + 12},
                            .mode = SCENE_MODEL_WORLD, .owner = SCENE_OWNER_TRACK + 7},
                   .primitives = 1, .depth_bias = 20},
        .triangle = {1, 0, 0, 0, 0, 1, 2, 0, 55, 66, 77, 0},
        .view = full.view,
    };
    classic.field.head.flags |= SCENE_FIELD_CLASSIC;
    ++classic.field.generation;
    ++classic.field.serial;
    read_scene(&scene, &classic, sizeof classic);
    struct { SceneField field; SceneHeader ref, run; uint32_t descriptor, word; SceneView view; } native = {
        classic.field, reuse.ref, {SCENE_CLASSIC_RUN, SCENE_CLASSIC_MIDDLE << 11, sizeof(SceneHeader) + 8},
        1, 0xe1000000, classic.view,
    };
    ++native.field.serial;
    read_scene(&scene, &native, sizeof native);
    assert(scene.classic.retained.runs[0].model_at == classic.object.pose.head.bytes);
    assert(!memcmp(scene.classic.instances, &classic.object, classic.object.pose.head.bytes));
    reuse.field = native.field;
    char error[160];
    reuse.field.generation++;
    reuse.field.serial++;
    assert(!scene_read(&scene, (const void *)&reuse, sizeof reuse, 0, error, sizeof error));
    scene_free(&scene);
    puts("R scene: substep effects expire; road light endpoints survive a field-only reply");
}
