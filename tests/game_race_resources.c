/* Integrated native components, not a complete game race loop. Records
 * device-defined GP0 bits, exact scanout and semantic state across widths;
 * A/B/A reentry uses real assets. */
#include "game_renderer.h"
#include "scene_record.h"
#include "effects.h"
#include "display.h"
#include "frame.h"
#include "hud_packets.h"
#include "billboards.h"
#include "resource_runtime.h"
#include "file_io.h"
#include "pal.h"
#include "wipe/gpu.h"
#include "gte_state.h"
#include "asset.h"
#include "test_assets.h"
#include "model_loader.h"
#include <libetc.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
enum { TEMP_HEAP_BYTES = 7 * 1024 * 1024 };
static FILE *capture;
static char files_root[sizeof test_assets + 8];
void __real_gpu_gp0(uint32_t word);
void __wrap_gpu_gp0(uint32_t word)
{
    static unsigned offset, words, code;
    if (!offset) {
        code = word >> 24;
        words = 1;
        if (code >= 0x20 && code < 0x40) {
            unsigned vertices = (code & 8) ? 4 : 3;
            words = 1 + vertices * (1 + !!(code & 4)) + ((code & 16) ? vertices - 1 : 0);
        } else if (code >= 0x40 && code < 0x60) {
            words = (code & 8) ? ~0u : ((code & 16) ? 4 : 3);
        } else if (code >= 0x60 && code < 0x80) {
            words = 2 + !!(code & 4) + !(code & 0x18);
        } else if (code >= 0x80 && code < 0xa0)
            words = 4;
        else if (code == 2 || (code >= 0xa0 && code < 0xe0))
            words = 3;
    }
    /* Same device-defined-bit policy as game_effects.c/game_renderer.c,
     * including textured Gouraud models. Unlike their draw-only capture, this
     * stream includes uploads: never interpret texels as packet headers or
     * discard any of their bits. Runtime words and production masks stay raw. */
    uint32_t semantic = word;
    if (code >= 0x20 && code < 0x40) {
        unsigned step = (code & 4) ? 3 : 2;
        if ((code & 16) && offset && !(offset % step))
            semantic &= 0xffffff;
        if ((code & 4) &&
            (offset == ((code & 16) ? 8 : 6) || ((code & 8) && offset == ((code & 16) ? 11 : 8))))
            semantic &= 0xffff;
    }
    if ((code & 0xf0) == 0x50 && offset && !(offset & 1) && (words == ~0u || offset < words - 1) &&
        !((code & 8) && (word & 0xf000f000) == 0x50005000))
        semantic &= 0xffffff;
    if (code >= 0xa0 && code < 0xc0 && offset == 2) {
        unsigned width = ((word - 1) & 0x3ff) + 1, height = (((word >> 16) - 1) & 0x1ff) + 1;
        words += (width * height + 1) / 2;
    }
    unsigned char bytes[4];
    ship_asset_put32(bytes, semantic);
    assert(fwrite(bytes, sizeof bytes, 1, capture) == 1);
    if ((code >= 0x40 && code < 0x60 && (code & 8) && offset >= 3 &&
         (word & 0xf000f000) == 0x50005000) ||
        ++offset == words)
        offset = 0;
    __real_gpu_gp0(word);
}

/* This fixture owns both complete arenas. Destroy their allocations through
 * the real allocator after all renderer/SDK references have been drained;
 * do not reinitialize the arenas to hide stale reserved-prefix/heap state. */
static void Unload(heap_blk *heap, u32 bytes)
{
    unsigned allocations = 0;
    for (;;) {
        heap_blk *node = heap;
        while (node && !node->flag)
            node = node->next;
        if (!node)
            break;
        assert(++allocations < 8192);
        ship_heap_free(heap, (uintptr_t)node->block);
    }
    assert(!heap->flag && !heap->next && heap->used == bytes - sizeof *heap);
    memset(heap->block, 0xcd, heap->size);
}

static void Cycle(const char *path, unsigned texture_entry, unsigned cycle,
                  const char *image_prefix, heap_blk *temp, heap_blk *main_heap, Gte *gte,
                  uint8_t *first_scanout, size_t *first_bytes)
{
    ShipFiles files = {.root = files_root};
    uint64_t first_field = ship_psyz_clock()->fields;
    ShipDisplay display = {.packet_capacity = 81920};
    for (unsigned i = 0; i < 2; ++i) {
        display.ot[i] = calloc(1074, sizeof *display.ot[i]);
        display.packets[i] = malloc(display.packet_capacity);
        assert(display.ot[i] && display.packets[i]);
    }
    ship_display_init(&display);
    ship_display_dither(&display, 1);
    ShipFrame queue = {.count = 2};
    for (unsigned i = 0; i < 2; ++i)
        queue.buffers[i] = (ShipFrameBuffer){.ot = display.ot[i],
                                            .packets = display.packets[i]};
    assert(ship_frame_bind(&queue) == NULL);
    ship_frame_init(&queue);
    texture_palette_cursor_x = 960;
    texture_palette_cursor_y = 480;
    texture_pixels_cursor_x = 512;
    texture_pixels_cursor_y = 0;
    QuadTextureResource *texture_table[1024];
    u8 *images[1024];
    TexturePositionPair alternate[32];
    ShipTextureStore textures = {.textures = texture_table,
                                 .capacity = 1024,
                                 .alternate_palettes = alternate,
                                 .alternate_capacity = 32};
    ShipTextureBatch batch = {.images = images, .capacity = 1024};
    ship_archive_open(&files, path);
    assert(ship_archive.next >= texture_entry + 1);
    while (ship_archive.next > texture_entry + 1)
        ship_archive_next();
    u32 ship_bytes = ship_archive_entry_size();
    u8 *ship_wire = ship_archive_entry(1);
    ship_archive_next();
    assert(ship_archive.next == texture_entry);
    ship_texture_unpack(&batch, ship_archive_entry(0));
    ship_texture_publish(&textures, &batch);
    ship_archive_next();
    u16 bank_count = 0;
    s16(*indices)[21] = ship_texture_indices(&bank_count);
    /* Fixture camera/projection configuration, not a port of the game config
     * loader. The sky texture/color resources themselves come from the archive. */
    race_speed_class.sky_center_y = 160;
    race_speed_class.sky_edge_drop = 160;
    race_speed_class.sky_row_spacing = 128;
    race_speed_class.grid_azimuth_offset = 0;
    race_speed_class.grid_primitive_variant = 0;
    ship_scene_load_resources(0);
    ShipModelLoader ship_loader = {.textures =
                                       (const QuadTextureResource *const *)textures.textures,
                                   .texture_count = (u16)textures.count,
                                   .embedded_transform = 1};
    ship_active_heap = main_heap;
    s32 model_bytes = 0;
    ObjectHeader *ship =
        ship_model_load(&ship_loader, ship_wire, ship_bytes, 0, NULL, 0, &model_bytes);
    assert(ship && model_bytes == (s32)ship_bytes);
    ship_heap_free(temp, (uintptr_t)ship_wire);
    TransformObject ship_parent = {
        .local_m00 = 4096, .local_m11 = 4096, .local_m22 = 4096, .local_tz = 4096};
    ObjectHeader *ship_nodes[256];
    unsigned ship_count = 0;
    for (ObjectHeader *node = ship; node; node = node->next) {
        assert(ship_count < 256);
        ship_nodes[ship_count++] = node;
        if (!node->transform->parent)
            node->transform->parent = &ship_parent;
    }
    ship_archive.next = 12; /* rewind to the billboard entry */
    ShipBillboards billboards = {.aspect = 256, .screen = 256};
    ship_billboards_load(&billboards, &textures);
    EventScript scripts[16], saved_states[16];
    ShipAnimationCopy copies[16];
    for(unsigned i=0;i<16;++i)copies[i]=(ShipAnimationCopy){.state=&saved_states[i]};
    ShipAnimationAssets animations = {.scripts = scripts,
                                      .capacity = 16,
                                      .copies = copies,
                                      .copy_capacity = 16,
                                      .track_index = 1,
                                      .recolour = {119, 200, 87}};
    ShipModelWireOwner owners[512];
    TransformObject root = {.local_m00 = 4096, .local_m11 = 4096, .local_m22 = 4096};
    ShipSceneModels scene = {.textures = &textures,
                             .batch = &batch,
                             .animations = &animations,
                             .owners = owners,
                             .owner_capacity = 512};
    ObjectHeader *objects[4];
    s16 count = 0;
    ObjectHeader *first = ship_scene_load_models(&scene, objects, 4, &count, &root);
    ShipCircuitResources circuit = {0};
    ship_circuit_load_visibility(&circuit);
    ship_circuit_load_points(&circuit, false);
    ship_circuit_load_faces(&circuit, false);
    ship_circuit_load_sections(&circuit, false);
    ship_circuit_load_triangles(&circuit);
    ship_circuit_fix_visibility(&circuit);
    ship_circuit_fix_triangles(&circuit, &scene, scene.texture_base);
    ship_circuit_objects(&circuit, (TrackObject *)first);
    ship_circuit_number_routes(&circuit);
    gte->ofx = 256 * 65536;
    gte->ofy = 128 * 65536;
    gte->h = 256;
    gte->zsf3 = 1365;
    gte->zsf4 = 1024;
    ship_billboards_bind(&billboards, &circuit, gte);
    ShipTextureBank(*banks)[2] = malloc(bank_count * sizeof *banks);
    assert(banks);
    ShipRenderResources resources = {.banks = banks, .bank_capacity = bank_count};
    ship_texture_banks(&resources, &textures, indices, bank_count, 1);
    ShipClipInput clip = {0};
    ShipTriangleWorkspace triangle = {0};
    ShipTrackVertex track[256];
    uint32_t shared[256] = {0};
    ShipRenderer renderer = {.gte = gte,
                             .shared = shared,
                             .clip = &clip,
                             .triangle_workspace = &triangle,
                             .track_workspace = track,
                             .width = 512,
                             .height = 256,
                             .screen = 160,
                             .horizontal = 160,
                             .vertical = 128,
                             .near = 160,
                             .quad_order = {{0, 1, 3, 2}},
                             .tri_order = {{0, 1, 2, 0}}};
    ShipGameRenderer game = {
        .renderer = &renderer, .circuit = &circuit, .banks = banks, .aspect = 256, .screen = 256};
    ShipGameVisibility visibility = {0};
    /* A/B/A: prepare A at load, activate B and the reloaded A late. */
    if (!cycle) ship_scene_enable(SCENE_DRAW_ALL);
    ship_scene_circuit();
    ship_game_world_load(&circuit);
    ship_billboards_prepare(&billboards);
    const ShipRenderTriangle *focus = &circuit.batches[0].triangles[0].triangle;
    ViewObject view = {.rotation = (MATRIX *)&root};
    for (unsigned i = 0; i < 3; ++i) {
        view.x -= focus->point[i]->x / 3;
        view.y -= focus->point[i]->y / 3;
        view.z -= focus->point[i]->z / 3;
    }
    view.z += 10000;
    ViewCamera camera = {.object = &view, .section = &circuit.circuit.sections[0]};
    Racer racer = {.ship_index = 0};
    ShipHudPackets hud = {.display = &display, .racers = &racer};
    ShipHudFlash flash = {.flash_rgb = {5, 10, 15}};
    ship_hud_points_init(&hud);
    const QuadTextureResource *particle_textures[24];
    for (unsigned i = 0; i < 24; ++i)
        particle_textures[i] = textures.textures[i];
    ShipParticleStorage particle_storage = {0};
    ship_effect_particle_init(&particle_storage, ship_temp_heap, particle_textures);
    EventRec48 events[255] = {0};
    static const uint32_t event_mask = 255;
    ShipEffects effects = {
        .renderer = &renderer,
        .camera = &camera,
        .particle_texture = textures.textures[0],
        .event_texture = textures.textures[1],
        .event_texture_two = textures.textures[2],
        .particles = particle_storage.records,
        .events = events,
        .event_mask = &event_mask,
        .particle_templates = {particle_storage.templates, particle_storage.templates + 16},
        .dither = 1};
    uint32_t random_state = 0x9432abcd;
    ShipDebrisEffects debris = {.random_state = &random_state, .ships = calloc(1, sizeof(Ship))};
    ship_effect_debris_init(&debris, ship_temp_heap);
    Ship marker_ship = {0};
    int16_t marker_phase = 37;
    int32_t marker_energy = 51;
    ShipMarkerEffects marker = {.textures = (const QuadTextureResource *const *)textures.textures,
                                .phase = &marker_phase,
                                .energy = &marker_energy,
                                .texture_base = 0};
    queue.renderer = &renderer;
    for (unsigned i = 0; i < 2; ++i) {
        queue.buffers[i].quads = resources.quad_buffers[i];
        queue.buffers[i].triangles = resources.split_buffers[i];
    }
    void (*previous_vsync)(void) = (void (*)(void))VSyncCallback(ship_frame_vblank);
    size_t packet_bytes = 0;
    unsigned fields = 0;
    size_t effect_bytes = 0;
    for (unsigned frame = 0; frame < 12; ++frame) {
        ship_frame_claim(&queue);
        unsigned buffer = queue.index;
        renderer.ot = &display.ot[buffer][1073];
        s16 sky_angles[3] = {(s16)(frame * 16), 0, 0};
        ship_scene_submit(&renderer, &scene_grid_primitives[buffer], &root, sky_angles, 256, 0);
        renderer.ot = display.ot[buffer];
        ship_game_visibility(&visibility, &circuit.circuit, 1, &camera, 1, NULL);
        game.frame = visibility.frame;
        if (frame < 2) {
            ship_scene_enable(SCENE_DRAW_ALL);
            ship_scene_discard();
        }
        ShipWorldView world;
        ship_game_visit_world(&circuit, &visibility, &camera, &ship_game_world_storage, &world);
        ship_game_draw_world(&game, &world);
        ShipModelQueue models = {.count = 0};
        for (unsigned i = 0; i < ship_count; ++i)
            ship_model_queue_push(&game, &models, ship_nodes[i], (u8)(frame % 3), 0x3f7fbf, 0);
        ship_game_render_models(&game, &models);
        assert(models.count == 0);
        s32 position[3] = {focus->point[0]->x, focus->point[0]->y, focus->point[0]->z};
        const u8 rgb[3] = {200, 120, 40};
        billboards.count = billboards.loaded;
        billboards.stamp = game.frame;
        ship_billboards_insert(&billboards, position, 128, 128, 0, 0, 0, rgb, 0);
        ship_billboards_sample(&billboards, 0);
        ship_billboards_submit(&renderer, &billboards, &camera);
        ship_billboards_advance(renderer.gte, &billboards);
        if (frame < 2) {
            ship_scene_view(&(DRAWENV){0}, (uint8_t[3]){0}, false, false);
            if (!frame) {
                ship_scene_discard();
            } else {
                const uint32_t serial = ship_scene_close(&(DISPENV){0});
                assert(serial);
                SceneField field;
                const uint8_t *records;
                size_t bytes;
                bool skipped;
                char detail[256];
                assert(ship_scene_take(serial, 0, &field, &records, &bytes, &skipped, detail, sizeof detail));
                assert(field.serial == serial && (field.head.flags & SCENE_FIELD_FULL));
                size_t meshes = 0, objects = 0;
                for (size_t at = 0; at < bytes;) {
                    const SceneHeader *head = (const void *)(records + at);
                    assert(head->bytes && head->bytes <= bytes - at);
                    meshes += head->type == SCENE_MESH;
                    objects += head->type == SCENE_INSTANCE;
                    at += head->bytes;
                }
                assert(meshes && objects >= circuit.object_count);
                uint8_t *first = malloc(bytes);
                assert(first);
                memcpy(first, records, bytes);
                const size_t first_size = bytes;
                ship_scene_reset();
                assert(ship_scene_take(serial, 0, &field, &records, &bytes, &skipped, detail, sizeof detail));
                assert(bytes == first_size && !memcmp(first, records, bytes));
                free(first);
            }
            ship_scene_enable(0);
        }
        hud.buffer = buffer;
        hud.point_count = 0;
        ShipViewport pages[] = {{.clip = display.background[buffer].clip, .draw = &display.background[buffer]},
                                {.clip = display.overlay[buffer].clip, .draw = &display.overlay[buffer]}};
        racer.drawenv_page_0 = pages;
        racer.drawenv_page_1 = pages + 1;
        ship_hud_point(&hud, 256, 128, 64, 255, 127, 31, 1);
        flash.amounts[0] = frame == 11 ? 32 : 0;
        const int32_t flash_index = ship_hud_flash_advance(&flash, racer.ship_index);
        ship_hud_flash_emit(&hud, &flash, flash_index);
        uint8_t *before_effects = renderer.packets;
        gte->rt[0][0] = gte->rt[1][1] = gte->rt[2][2] = 4096;
        gte->rt[0][1] = gte->rt[0][2] = gte->rt[1][0] = gte->rt[1][2] = gte->rt[2][0] =
            gte->rt[2][1] = 0;
        VECTOR center = {-view.x, -view.y, -view.z + 4096, 0};
        for (unsigned i = 0; i < 3; ++i) {
            ParticleRecord *particle = &particle_storage.records[i].body;
            memset(particle, 0, sizeof *particle);
            particle->active = 1;
            particle->id = i == 0 ? 0 : i == 1 ? 3 : 4;
            particle->data0 = center.vx - 150 + (int32_t)i * 150;
            particle->data1 = center.vy - 120;
            particle->data2 = center.vz;
            particle->src_word = 0x00bf7fdf;
            particle->stack_arg0 = 64;
            particle->rotation = 3072;
        }
        events[254] = (EventRec48){
            .active = 1, .id = 1, .pad_2c = 1, .stack_arg2 = 67, .src_word = 0x00ff7f3f};
        events[254].data[0] = center.vx;
        events[254].data[1] = center.vy + 200;
        events[254].data[2] = center.vz;
        ship_effect_particles(&effects);
        ship_effect_events(&effects, NULL);
        ship_effect_flare(&effects, &center, 271, (CVECTOR){255, 137, 37, 0}, 211, SHIP_FLARE_CLASSIC);
        ship_effect_screen_fan(&effects, &center, 351, 8, (CVECTOR){31, 77, 151, 0},
                               (CVECTOR){171, 71, 39, 0}, 193, SHIP_FLARE_CLASSIC);
        VECTOR a = {1, 0, 0, 0}, b = {0, 1, 0, 0};
        ship_effect_axis_fan(&effects, &center, &a, &b, 197, 7, (CVECTOR){131, 47, 19, 0},
                             (CVECTOR){23, 211, 191, 0}, 167);
        marker_ship.pos = center;
        ShipMarkerSample marker_sample;
        ship_marker_sample(&marker_sample, &marker, &marker_ship, 0, 1);
        ship_effect_marker(&effects, &marker_sample);
        for (unsigned i = 0; i < 2; ++i) {
            DebrisRecord *record = &debris.debris.records[i];
            record->position[0] = center.vx + (int32_t)i * 97;
            record->position[1] = center.vy;
            record->position[2] = center.vz;
            record->velocity[0] = frame * 11;
            record->velocity[1] = 79;
            record->velocity[2] = 73;
            record->lifecycle[0] = 1;
            record->lifecycle[1] = 0;
            record->fade_span_or_direction = 31;
            ship_asset_put32(record->head_rgb, 0x000000ad);
            ship_asset_put32(record->tail_rgb, 0x00009700);
        }
        ship_effect_debris_update(gte, &debris);
        ship_effect_debris(&effects, &debris, buffer);
        effect_bytes = (size_t)(renderer.packets - before_effects);
        assert(effect_bytes > 0);
        packet_bytes = (size_t)(renderer.packets - display.packets[buffer]);
        assert(packet_bytes > 0 && packet_bytes < display.packet_capacity);
        queue.color[0] = display.background[buffer].r0;
        queue.color[1] = display.background[buffer].g0;
        queue.color[2] = display.background[buffer].b0;
        ship_frame_submit(&queue, &display.background[buffer]);
        ship_frame_barrier(&queue, &display.display[1 - buffer]);
        ++fields;
    }
    ship_frame_reset(&queue);
    VSyncCallback(previous_vsync);
    DrawSyncCallback(queue.previous_draw);
    assert(ship_frame_bind(NULL) == &queue);
    static uint8_t rgb[512 * 256 * 3];
    gpu_set_colour(COLOUR_TRUNCATE);
    gpu_scanout();
    int x, y, width, height;
    gpu_display_rect(&x, &y, &width, &height);
    assert(width > 0 && width <= 512 && height == 256);
    gpu_copy_display(rgb, 512 * 3);
    unsigned lit = 0;
    for (unsigned row = 0; row < (unsigned)height; ++row)
        for (unsigned column = 0; column < (unsigned)width; ++column) {
            unsigned at = (row * 512 + column) * 3;
            lit += rgb[at] || rgb[at + 1] || rgb[at + 2];
        }
    assert(lit && ship_psyz_clock()->fields >= 12);
    if (image_prefix) {
        char image[1024];
        assert(snprintf(image, sizeof image, "%s-%u.ppm", image_prefix, cycle) > 0);
        assert(gpu_write_ppm(image));
    }
    for (unsigned row = 0; row < (unsigned)height; ++row)
        assert(fwrite(rgb + row * 512 * 3, (size_t)width * 3, 1, capture) == 1);
    size_t scanout_bytes = (size_t)width * height * 3;
    if (cycle == 0) {
        for (unsigned row = 0; row < (unsigned)height; ++row)
            memcpy(first_scanout + row * width * 3, rgb + row * 512 * 3, (size_t)width * 3);
        *first_bytes = scanout_bytes;
    }
    if (cycle == 2) {
        assert(scanout_bytes == *first_bytes);
        for (unsigned row = 0; row < (unsigned)height; ++row)
            assert(memcmp(first_scanout + row * width * 3, rgb + row * 512 * 3,
                          (size_t)width * 3) == 0);
    }
    const uint32_t state[] = {cycle,
                              (uint32_t)(ship_psyz_clock()->fields - first_field),
                              fields,
                              (uint32_t)width,
                              (uint32_t)height,
                              lit,
                              (uint16_t)textures.count,
                              (uint16_t)billboards.loaded,
                              (uint32_t)scene.owner_count,
                              ship_count,
                              (uint32_t)circuit.circuit.section_count,
                              (uint32_t)circuit.lap_length};
    for (unsigned i = 0; i < sizeof state / sizeof *state; ++i) {
        u8 word[4];
        ship_asset_put32(word, state[i]);
        assert(fwrite(word, sizeof word, 1, capture) == 1);
    }
    for (unsigned i = 0; i < 64; ++i) {
        u8 word[4];
        ship_asset_put32(word, i < 32 ? gte_read_data(gte, i) : gte_read_ctrl(gte, i - 32));
        assert(fwrite(word, sizeof word, 1, capture) == 1);
    }
    printf("native%zu %s: %u rendered/%llu PAL fields, %u scene/%u ship/%d billboard owners, %zu "
           "effect/%zu packet bytes, %dx%d %u lit pixels\n",
           sizeof(void *) * 8, path, fields,
           (unsigned long long)(ship_psyz_clock()->fields - first_field),
           (unsigned)scene.owner_count, ship_count, billboards.loaded, effect_bytes, packet_bytes,
           width, height, lit);
    while (ship_archive.next != UINT32_MAX)
        ship_archive_next();
    u8 status[2] = {1, 1};
    ShipResourceRuntime runtime = {.loading = 1,
                                   .resume_mode = 2,
                                   .callback = ship_frame_vblank,
                                   .view_count = 2,
                                   .view_status = status,
                                   .ordering_tables = display.ot,
                                   .display_ready = 1};
    assert(runtime.callback == ship_frame_vblank);
    ship_resources_finish(&runtime);
    assert(!runtime.loading && !runtime.callback && !status[0] && !status[1]);
    assert(runtime.frame_mode == 2 && runtime.frame_stopped && !runtime.frame_busy);
    assert(DrawSync(0) == 0);
    free(debris.ships);
    free(banks);
    for (unsigned i = 0; i < 2; ++i) {
        free(display.ot[i]);
        free(display.packets[i]);
    }
    Unload(temp, TEMP_HEAP_BYTES);
    Unload(main_heap, 2 * 1024 * 1024);
    ship_archive_close();
}

/* A dropped wave peak must not become the receiver's baseline. Both views
 * share geometry, but their selector and draw slots are independent. */
static void queued_track(void)
{
    ship_scene_enable(SCENE_DRAW_ORIGINAL);
    ship_scene_circuit();
    ship_scene_discard();
    TrackFace faces[2] = {{.point = {1, 2, 3, 4}}, {.point = {5}}};
    Section section = {0};
    uint32_t serial[4];
    for (unsigned frame = 0; frame < 4; ++frame) {
        int32_t xyz[4][3] = {{0, frame == 3 ? 0 : (int32_t)frame * 200, 0}};
        if (frame) ship_scene_geometry_changed(faces);
        faces[0].tint_bytes[0] = frame + 20;
        faces[0].texture_index = frame;
        ship_scene_track_pulse(0, 100 + frame);
        for (unsigned view = 0; view < 2; ++view) {
            ship_scene_camera(&(ShipSceneCamera){.position = {(int32_t)view}});
            ship_scene_world_begin(&section, view);
            ship_scene_track(1, 0, 1, ship_scene_geometry_revision(), xyz, view, faces, NULL);
            ship_scene_world_end();
            ship_scene_view(&(DRAWENV){0}, (uint8_t[3]){0}, false, false);
        }
        if (frame == 2) ship_scene_discard();
        else serial[frame] = ship_scene_close(&(DISPENV){0});
    }
    for (unsigned frame = 0; frame < 4; ++frame) {
        if (frame == 2) continue;
        SceneField field;
        const uint8_t *records;
        size_t bytes;
        bool skipped;
        char detail[256];
        assert(ship_scene_take(serial[frame], 0, &field, &records, &bytes, &skipped, detail, sizeof detail));
        unsigned meshes = 0, draws = 0;
        for (size_t at = 0; at < bytes;) {
            const SceneHeader *head = (const void *)(records + at);
            if (head->type == SCENE_MESH) {
                const SceneMesh *mesh = (const void *)head;
                assert(mesh->xyz[0][1] == (frame == 1 ? 200 : 0));
                ++meshes;
            } else if (head->type == SCENE_TRACK) {
                const SceneDraw *draw = (const void *)head;
                assert(draw->strip_selector == draws && draw->color[3][0] == 20 + frame);
                assert(draw->pad_pulse == 100 + frame && draw->bank == frame * 2);
                ++draws;
            }
            at += head->bytes;
        }
        assert(field.views == 2 && meshes == 1 && draws == 2);
    }
    ship_scene_enable(0);
}

int main(int argc, char **argv)
{
    test_assets_require("check-game-race-resources",
                        (const char *const[]){"files/WIPEOUT3/TRACKM0I.PBP",
                                              "files/WIPEOUT3/TRACKM01.PBP", NULL});
    test_asset_path(files_root, sizeof files_root, "files");
    assert(argc == 2 || argc == 3);
    capture = fopen(argv[1], "wb");
    assert(capture);
    heap_blk *temp = malloc(TEMP_HEAP_BYTES), *main_heap = malloc(2 * 1024 * 1024);
    uint8_t *first_scanout = malloc(512 * 256 * 3);
    size_t first_bytes = 0;
    assert(temp && main_heap && first_scanout);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp > UINT32_MAX && (uintptr_t)main_heap > UINT32_MAX);
#endif
    ship_heap_init(temp, TEMP_HEAP_BYTES, main_heap, 2 * 1024 * 1024);
    ship_psyz_clock_reset();
    Gte gte = {0};
    Gte *previous = ship_psyz_gte_bind(&gte);
    ResetGraph(0);
    DrawSyncCallback(NULL);
    /* Preserve GPU caches/VRAM, PAL and GTE state through all three cycles.
     * Only actual resource/display operations may change them between races. */
    /* Reviewed real TOC roles: the classics archive omits one optional chunk
     * above resource 12; callers must not assume TRACKM01's texture index. */
    const struct {
        const char *path;
        unsigned texture;
    } tracks[] = {{"WIPEOUT3/TRACKM0I.PBP", 18},
                  {"WIPEOUT3/TRACKM01.PBP", 19},
                  {"WIPEOUT3/TRACKM0I.PBP", 18}};
    for (unsigned cycle = 0; cycle < 3; ++cycle)
        Cycle(tracks[cycle].path, tracks[cycle].texture, cycle, argc == 3 ? argv[2] : NULL, temp,
              main_heap, &gte, first_scanout, &first_bytes);
    queued_track();
    ship_psyz_gte_bind(previous);
    free(temp);
    free(main_heap);
    free(first_scanout);
    assert(fclose(capture) == 0);
    puts("Real-resource A/B/A: all allocations released without arena reinitialization; repeated "
         "scanout exact");
    return 0;
}
