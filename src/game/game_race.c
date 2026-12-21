/* Retail 8012268c's resource phase. Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_main.h"
#include "sim_boot.h"
#include "sim_load.h"
#include "game_state.h"
#include "asset.h"
#include "circuit_ops.h"
#include "frontend_race.h"
#include "render_resources.h"
#include "startup_services.h"
#include "startup_loading.h"
#include "track_path.h"
#include "speed_class.h"
#include "sound_init.h"
#include "racer_state.h"
#include "racer_effects.h"
#include "ship_control.h"
#include "model_instances.h"
#include "resource_runtime.h"
#include "race_reset.h"
#include "progression.h"
#include "scene_record.h"
#include "game_renderer.h"
#include <libetc.h>
#include "ship_abort.h"
#include <stdio.h>
#include <string.h>

/* The saved animation states start at script 24 in retail. Preserve that
 * live alias with actual EventScript owners, not fixed-address byte views. */
static void race_animation_prepare(ShipAnimationAssets *assets, size_t objects,
                                    size_t scripts, bool keep_copy)
{
    size_t count = scripts;
    if (keep_copy && count < 24 + objects) count = 24 + objects;
    if (count > assets->capacity) {
        EventScript *states = realloc(assets->scripts, count * sizeof *states);
        if (!states) abort();
        memset(states + assets->capacity, 0, (count - assets->capacity) * sizeof *states);
        assets->scripts = states;
        assets->capacity = count;
    }
    if (keep_copy) {
        if (objects > assets->copy_capacity) {
            ShipAnimationCopy *copies = realloc(assets->copies, objects * sizeof *copies);
            if (!copies) abort();
            assets->copies = copies;
            assets->copy_capacity = objects;
        }
        for (size_t i = 0; i < objects; ++i) assets->copies[i].state = &assets->scripts[24 + i];
    }
}

ShipRaceSetup ship_game_race_owners(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    _Static_assert(sizeof(ChallengeSettings) == 18, "initialized challenge table layout");
    return (ShipRaceSetup){
        .ships = race_ships, .classes = race->classes, .entrants = racer_ship_by_slot,
        .random = &cosmetic_random, .split = race_split_screen,
        .primary = race_primary_racer_index, .secondary = race_secondary_racer_index, .selected = race_replay_target_index,
        .phase = race_phase, .link_status = race_link_mode, .mirrored = event_script_flags,
        .race = game->challenge_tallies, .championship = game->league,
        .remote_track = game->league[0xa7], /* 8018ae2f */
        .challenge = &game->challenge,
        .settings = (const ChallengeSettings (*)[4][8])ship_executable_at(&game->executable, 0x801734cc,
                                                                          2 * 4 * 8 * 18),
        .recording_mode = &race->playback_mode, .result_mode = &race->result_mode,
        .roster_ready = &race_roster_ready, .pickup_level = &race->pickup_level,
        .speed_flag = &race_force_class_one, .limits = race->limits,
    };
}

static void race_require_entry(void)
{
    if (race_link_mode != 2 ||
        (race_phase != 0 && race_phase != 1 && race_phase != 6 && race_phase != 7 && race_phase != 8)) {
        fprintf(stderr, "[G] race: unsupported resource entry (link %d, phase %d)\n", race_link_mode, race_phase);
        abort();
    }
}

static void race_archive(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    RosterEntry *entry = &game->entry;

    /* Main restores the persistent texture prefix after NFE exits. */
    texture_slot_count = race->base_textures;
    game->textures.count = (int16_t)race->base_textures;
    texture_pixels_cursor_x = 512;
    texture_pixels_cursor_y = 0;
    texture_palette_cursor_x = ship_asset_u16(ship_executable_at(&game->executable, 0x80173ad4, 2));
    texture_palette_cursor_y = ship_asset_u16(ship_executable_at(&game->executable, 0x80173ad6, 2));
    race->results.advance_race = race->results.advance_challenge = 0; /* 80175ee4/5 */
    ShipRaceSetup selection = ship_game_race_owners(game);
    ship_race_configure(&selection, entry);
    entry->saved_race_phase = (uint8_t)race_phase;
    race->playback_mode = 1; /* 801973cc */
    race->link_timeout = 3000000; /* 80174918 */
    race->trails_first = 1;
    race->first_view = 1;
    ship_track_path(race->path, entry->track_id, ".PBP;1", race_cheat_flags.boosted_handling,
                    race_split_screen, ship_executable_at(&game->executable, 0x8016d918, 24));
#ifndef SHIP_PSX
    /* A level load starts a fresh temp heap (retail did this while placing
     * the archive in it; the archive itself is host memory). */
    ship_heap_reset(ship_temp_heap, NULL);
#endif
    ship_archive_open(&game->files, race->path);
    race->allocation_heap = ship_active_heap;
    ship_active_heap = ship_temp_heap;
    game->textures.mirror = event_script_flags;

    const uint8_t *wire = ship_archive_entry(0);
    if (ship_archive_entry_size() < sizeof race_speed_class) abort();
    SpeedClass *speed = &race_speed_class;
    memcpy(speed, wire, 0x48);
    speed->route = ship_asset_u16(wire + 0x48);
    memcpy(speed->backward_warning_route_bytes, wire + 0x4a, 2);
    speed->sky_center_y = (int16_t)ship_asset_u16(wire + 0x4c);
    speed->sky_edge_drop = (int16_t)ship_asset_u16(wire + 0x4e);
    speed->sky_row_spacing = (int16_t)ship_asset_u16(wire + 0x50);
    speed->grid_azimuth_offset = (int16_t)ship_asset_u16(wire + 0x52);
    speed->start_section_route = ship_asset_u16(wire + 0x54);
    memcpy(speed->lap_origin_route_bytes, wire + 0x56, 2);
    speed->route_icon_sense = (int16_t)ship_asset_u16(wire + 0x58);
    speed->camera_routes_enabled = wire[0x5a]; speed->grid_primitive_variant = wire[0x5b];
    ship_archive_next();

    ShipRaceModels *models = &race->models;
    models->ships = race_ships;
    models->ship_by_slot = racer_ship_by_slot;
    models->count = entry->entrant_count;
    memcpy(models->classes, entry->ship_class_pool, 4);
    models->preview[0] = (int32_t)ship_executable_word(&game->executable, 0x80176220);
    models->preview[1] = (int32_t)ship_executable_word(&game->executable, 0x80176224);
    models->split = race_split_screen;
    models->textures = &game->textures;
    models->gte = &game->gte;
    race->assets.models = models;
    race->assets.entries = game->assets.entries;
    race->assets.batch = &game->texture_batch;
    race->assets.prefixes = (const char (*)[9])ship_executable_at(&game->executable, 0x80175fb0, 8 * 9);
    race->assets.viewed[0] = race_primary_racer_index;
    race->assets.viewed[1] = race_secondary_racer_index;
    TransformObject *parent = (TransformObject *)game->assets.root;
    ship_race_assets_load(&race->assets, parent);
    texture_slot_count = (uint16_t)game->textures.count;

    const int16_t saved = game->textures.count;
    game->textures.count = 0;
    ship_texture_unpack(&game->texture_batch, ship_archive_entry(0));
    ship_texture_publish(&game->textures, &game->texture_batch);
    ship_archive_next();
    game->textures.count = saved;
}

static void race_circuit(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    const RosterEntry *entry = &game->entry;
    TransformObject *parent = game->assets.root;
    ship_circuit_config_load(race->config, race->config_entries, &event_script_flags);
    race->scene_texture_base = game->textures.count;
    ship_billboards_load(&race->billboards, &game->textures);
    race->billboards.inserted_texture_base = (int16_t)game->models.texture_base;

    race->animations.prepare = race_animation_prepare;
    race->animations.track_index = (uint8_t)((uint32_t)entry->startup_tag >> 16);
    memcpy(race->animations.recolour, ship_executable_at(&game->executable, 0x80173228, 3), 3);
    race->scene = (ShipSceneModels){
        .textures = &game->textures, .batch = &game->texture_batch,
        .animations = &race->animations,
    };
    race->scene_count = 0;
    ship_scene_load_models(&race->scene, race->scene_objects, 1, &race->scene_count, parent);
    model_uses_embedded_transform = race->scene.embedded_transform;
    ship_circuit_load_visibility(&race->circuit);
    ship_circuit_load_points(&race->circuit, event_script_flags);
    ship_circuit_load_faces(&race->circuit, event_script_flags);
    ship_circuit_load_sections(&race->circuit, event_script_flags);
}

static void race_face_slots(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ship_circuit_face_slots(&race->circuit, race->bonuses, race->result_mode);
    texture_slot_count = (uint16_t)game->textures.count;
}

void ship_game_race_resources(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    race_require_entry();
#ifndef SHIP_PSX
    ship_game_music_fade(game);
#endif
    race_archive(game);
    race->chunk_count = 0;
    race->chunk_indices = ship_texture_indices(&race->chunk_count);
    ship_scene_load_resources(game->entry.track_id);
    ship_race_samples_load(&game->sound, game->spatial.samples);
    race_circuit(game);
    ship_circuit_load_triangles(&race->circuit);
    race_face_slots(game);
}

static void race_models(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ShipCircuitResources *resources = &race->circuit;
    TransformObject *parent = game->assets.root;
    ship_circuit_objects(resources, (TrackObject *)(void *)race->scene_objects[0]);
    ship_race_models_build(&race->models, parent);
}

static void race_grid(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ShipCircuitResources *resources = &race->circuit;
    Circuit *circuit = &resources->circuit;
    TransformObject *parent = game->assets.root;

    /* Startup's rear allocation has no marker values yet. Build the native
     * marker records in that same 128-row backing, not a second table. */
    _Static_assert(sizeof(ShipSectionMarker) == sizeof(SectionMarker), "native marker backing");
    _Static_assert(offsetof(ShipSectionMarker, kind) == offsetof(SectionMarker, flags), "native marker kind");
    _Static_assert(offsetof(ShipSectionMarker, value) == offsetof(SectionMarker, respawn_timer), "native marker value");
    _Static_assert(offsetof(ShipSectionMarker, timer) == offsetof(SectionMarker, ship_exclusion_mask), "native marker timer");
    race->section_markers = (ShipSectionMarker *)(void *)game->assets.markers;
    unsigned cls = game->entry.speed_class < 4 ? game->entry.speed_class : 3;
    int16_t routes[3][3];
    memcpy(routes, &race->bonuses[cls * 6], sizeof routes);
    ShipSectionMarkers markers = {
        .gte = &game->gte, .circuit = circuit, .markers = race->route_markers,
        .glow_faces = race->glow_faces, .glow_count = &race->glow_count,
        .game_mode = race_phase, .strip_glow = race_roster_ready != 0,
        .white_pads = race_cheat_flags.mirror_and_craft_cheats[1],
        .bonus_options = &game->entry, .setup = &game->entry,
    };
    race->section_marker_count = 0;
    race->route_marker_count = 0;
    ship_circuit_markers_build(&markers, race->section_markers, &race->section_marker_count,
        &race->route_marker_count, routes, &resources->main_route_count, &resources->route_count);
    ship_event_scene_build(&race->events, &race->animations, resources, &game->spatial, &game->gte, ship_active_heap);
    ship_billboards_bind(&race->billboards, resources, &game->gte);
    race->start = circuit->sections;
    while (race->start->route != race_speed_class.start_section_route) race->start = race->start->next;

    const ShipExecutableData *exe = &game->executable;
    for (unsigned i = 0; i < 7; ++i)
        race->route_levels[i] = (int16_t)ship_asset_u16(ship_executable_at(exe, 0x8016e190 + i * 2, 2));
    memcpy(race->route_palette, ship_executable_at(exe, 0x80175ec8, sizeof race->route_palette), sizeof race->route_palette);
    race->route_material = (ShipRouteMarkerMaterial){
        .texture = game->assets.route, .texture_base = game->assets.route_base,
        .levels = race->route_levels, .palette = race->route_palette, .name = "Checkpoint",
    };
    if (race->route_marker_count > 3) abort();
    for (unsigned i = 0; i < race->route_marker_count; ++i)
        ship_route_marker_model(&race->route_markers[i], &race->route_models[i], ship_active_heap, parent, &race->route_material);
    texture_slot_count = (uint16_t)game->textures.count;

    race->laps = ship_heap_alloc_rear(ship_active_heap, (uint32_t)resources->route_count * sizeof *race->laps);
    if (!race->laps) abort();
    /* Retail's slots are the static array 80194b98, past the loaded image and
     * zero in RAM. 8011274c writes pos and x/y/z of every reached route; no
     * store at the array's 18 base-forming sites or in this port reaches
     * position_pad, and E reads it as zero. The heap does not clear. */
    memset(race->laps, 0, (size_t)resources->route_count * sizeof *race->laps);
    ship_circuit_laps(resources, race->laps, (size_t)resources->route_count, resources->route_count,
        ship_asset_u16(race_speed_class.lap_origin_route_bytes));
    uint16_t (*tables[8])[8] = {
        race->tuning.mass, race->tuning.max_thrust, race->tuning.drag_divisor,
        race->tuning.steering_gain, race->tuning.yaw_rate_limit, race->tuning.ground_response_divisor,
        race->tuning.speed_cap, race->tuning.speed_add,
    };
    for (unsigned table = 0; table < 8; ++table) {
        const uint8_t *wire = ship_executable_at(exe, 0x80175ff8 + table * 64, 64);
        for (unsigned row = 0; row < 4; ++row)
            for (unsigned cls = 0; cls < 8; ++cls)
                tables[table][row][cls] = ship_asset_u16(wire + (row * 8 + cls) * 2);
    }
    ShipRacerRuntime *racers = &game->racers;
    racers->ships = race_ships;
    racers->primary = race_primary_racer_index;
    racers->secondary = race_secondary_racer_index;
    racers->excluded[0] = race_remote_primary_index;
    racers->excluded[1] = race_remote_secondary_index;
    racers->viewport_mode = race_split_screen;
    racers->race_mode = race_phase;
    racers->participant_mode = race_link_mode;
    racers->entrant_count = game->entry.entrant_count;
    int32_t parameter = racer_class_index;
    racers->parameters = (ShipRacerClass){
        racer_class_projection_width[parameter], racer_class_projection_scale_x[parameter], racer_class_camera_left[parameter],
        racer_class_camera_right[parameter], racer_class_projection_height[parameter], racer_class_projection_scale_y[parameter],
    };
    race->grid = (ShipRaceConstruction){
        .ships = race_ships, .racers = race_racers, .circuit = circuit, .laps = race->laps,
        .entrants = racer_ship_by_slot, .order = race->grid_order, .active = race->active,
        .start = race->start, .tuning = &race->tuning, .primary = race_primary_racer_index,
        .race_mode = race_phase, .track = game->entry.track_id, .count = game->entry.entrant_count,
        .participant_mode = race_link_mode, .force_class_one = race_force_class_one,
        .resource_flags = race->round,
        .boosted_handling = race_cheat_flags.boosted_handling, .speed_mode = (int8_t)game->entry.speed_class,
    };
    ship_race_construct(&race->grid);
    ship_racers_init(racers);
    ship_racers_bind_views(racers, game->views, game->host ? &game->host->display : NULL);
    if (ship_game_capturing(game))
        ship_racers_visual_reset(&game->racers, &game->host->display, &game->host->game_renderer, &game->race.visual->hud_packets);
    /* The startup root's matrix/position/rotation-link prefix is the original
     * camera object too; both types retain native-width pointer alignment. */
    _Static_assert(offsetof(ViewObject, x) == offsetof(TransformObject, local_tx), "native view position");
    _Static_assert(offsetof(ViewObject, rotation) == offsetof(TransformObject, parent), "native view rotation link");
    race->camera.object = (ViewObject *)(void *)parent;
    ship_camera_start(&race->camera, race_ships[race_primary_racer_index].section);
    ship_control_latch(race_racers, race_racer_count);
    ship_controller_record(race_racers[race_primary_racer_index].pad_sample, ship_controller_pad(&game->poll, 0));
    ship_control_decode(&game->controls, 0, &race_racers[race_primary_racer_index]);
    if (race_split_screen) {
        ship_controller_record(race_racers[race_secondary_racer_index].pad_sample, ship_controller_pad(&game->poll, 4));
        ship_control_decode(&game->controls, 1, &race_racers[race_secondary_racer_index]);
    }
    ship_racer_input_edges(race_racers, race_racer_count, &game->session.input_pending, &game->session.input_latched);
}

void ship_game_race_build(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ship_circuit_fix_triangles(&race->circuit, &race->scene, race->scene_texture_base);
    race_models(game);
    race->visual->shadows = ship_effect_shadow_init(ship_active_heap, race_ships, game->assets.shadow, race_force_class_one != 0);
    race_grid(game);
}

/* 80145744: reset-ring owners. Only the fields written by the constructor
 * are reset; the mutable meshes are needed only for presentation. */
static void race_trail_rings(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    if (race_racer_count > 15 || (uint32_t)race_primary_racer_index >= race_racer_count) abort();
    race->trail_count = race_split_screen ? 4 : 7;
    heap_blk *heap = ship_temp_heap;
    for (unsigned i = 0; i < race_racer_count; ++i) {
        race->trail_pairs[i] = (RacerTrailPair){0};
        if (!ship_racer_type_zero_mode_one(race_racers, (int32_t)i)) continue;
        Racer *racer = &race_racers[i];
        for (unsigned block = 0; block < 2; ++block) {
            RacerResetBlock *reset = ship_heap_alloc_rear(heap, sizeof *reset);
            if (!reset) abort();
            if (block) racer->wingtip_trail_1 = reset; else racer->wingtip_trail_0 = reset;
            reset->value = 0;
            for (int j = 0; j < race->trail_count; ++j) reset->entries[j].flag = 0;
        }
    }
    RacerResetBlock *resets = ship_heap_alloc_rear(heap, 15 * sizeof *resets);
    if (!resets) abort();
    race_racers[race_primary_racer_index].engine_trail_bank = resets;
    for (unsigned i = 0; i < 15; ++i) {
        resets[i].value = 0;
        for (int j = 0; j < race->trail_count; ++j) resets[i].entries[j].flag = 0;
    }
}

void ship_game_race_trails(ShipGame *game)
{
    typedef struct {
        uint8_t kind, flags, reserved[2], index[4], color[4][4];
    } TrailQuad;
    _Static_assert(sizeof(TrailQuad) == sizeof(VariableRecord), "trail primitive storage");
    race_trail_rings(game);
    ShipGameRace *race = &game->race;
#ifndef SHIP_PSX
    memset(race->visual->scene_trails, 0, sizeof race->visual->scene_trails);
    memset(race->visual->scene_trail_samples, 0, sizeof race->visual->scene_trail_samples);
#endif
    for (unsigned i = 0; i < race_racer_count; ++i)
        race->visual->glow.history[i] = (RacerTrailState){.glow_box_clock = -2};
    heap_blk *heap = ship_temp_heap;
    race->visual->trail_models = ship_heap_alloc_rear(heap, 15 * sizeof *race->visual->trail_models);
    if (!race->visual->trail_models) abort();
    for (unsigned i = 0; i < 15; ++i) {
        ObjectHeader *model = &race->visual->trail_models[i];
        memcpy(model->list.name, "Trail", sizeof "Trail");
        model->list.vertex_count = (uint8_t)(race->trail_count * 4);
        model->list.count = (int16_t)((race->trail_count - 1) * 4);
        model->list.xz_radius = 0;
        model->list.table = ship_heap_alloc_rear(heap, (model->list.vertex_count + 1) * sizeof *model->list.table);
        TrailQuad *quads = ship_heap_alloc_rear(heap, (model->list.count + 1) * sizeof *quads);
        if (!model->list.table || !quads) abort();
        model->list.records = (VariableRecord *)(void *)quads;
        for (int segment = 0; segment < race->trail_count - 1; ++segment) {
            for (unsigned side = 0; side < 4; ++side) {
                TrailQuad *quad = &quads[segment * 4 + side];
                quad->kind = 7;
                quad->flags = 5;
                for (unsigned v = 0; v < 4; ++v) {
                    quad->index[v] = (uint8_t)(segment * 4 + scene_trail_faces[side][v]);
                    quad->color[v][0] = 128;
                    quad->color[v][1] = quad->color[v][2] = 64;
                }
            }
        }
        model->transform = ship_heap_alloc_rear(heap, sizeof *model->transform);
        if (!model->transform) abort();
        model->transform->parent = (TransformObject *)(void *)race->camera.object;
        model->transform->unknown_48 = model->transform->unknown_4c = 0;
        model->next = NULL;
    }
}

static void race_pickups(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    const uint8_t (*profiles)[2][8] = (const uint8_t (*)[2][8])
        ship_executable_at(&game->executable, 0x801783ec, 29 * 2 * 8);
    ship_pickup_weights(race->pickup_thresholds, &race->pickup_profile, race_phase,
        game->entry.speed_class, &game->challenge, profiles, race_speed_class.pickup_enabled);
#ifndef SHIP_NO_DISPLAY
    const QuadTextureResource *textures[3] = {
        game->assets.effects.frames[0], game->assets.effects.sparks[0], game->assets.effects.fades[0],
    };
    ship_effect_spawn_init(&race->spawn, textures);
#else
    ship_effect_spawn_init(&race->spawn, NULL);
#endif
}

static void race_controls(ShipGame *game)
{
    Racer *primary = &race_racers[race_primary_racer_index];
    ship_controller_record(primary->pad_sample, ship_controller_pad(&game->poll, 0));
    if (race_split_screen)
        ship_controller_record(race_racers[race_secondary_racer_index].pad_sample, ship_controller_pad(&game->poll, 4));
    ship_control_hold(primary, &race_countdown_state);
    ship_control_decode(&game->controls, 0, primary);
    if (race_split_screen) {
        Racer *secondary = &race_racers[race_secondary_racer_index];
        ship_control_hold(secondary, &race_countdown_state);
        ship_control_decode(&game->controls, 1, secondary);
    }
}

static void race_recordings(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    race->recording = (ShipRecordingInit){
        .racers = race_racers, .count = race_racer_count, .setup = &game->entry,
        .classes = race->classes, .ships = racer_ship_by_slot, .views = game->controls.action[5],
        .seed_a = game->random_master, .seed_b = (uint32_t)game->random_pickup,
        .viewed = race_primary_racer_index, .phase = race_phase, .no_local_start = game->session.trial.loaded,
        .selected = &race_replay_target_index, .remote_pending = &race->recording_pending, .remote_mode = &race->playback_mode,
    };
    for (unsigned i = 0; i < race_racer_count; ++i) {
        race->recording.local[i] = &race_racers[i].recording;
        race->recording.remote[i] = &race_racers[i].remote;
    }
    ship_recording_begin_remote(&race->recording);
    if (race_phase == 1 && game->session.trial.loaded)
        ship_trial_restore(&game->session.trial, &race_racers[race_primary_racer_index].remote);
    ship_droid_reset(race_racers, &game->droid, race_phase, race_replay_target_index, (void (*)(void))ship_droid_update);
}

void ship_game_race_begin(ShipGame *game)
{
    race_pickups(game);
    ship_controller_publish(&game->poll, &game->host->frame);
    while (ship_controller_take(&game->poll, &game->host->frame)) {}
    race_controls(game);
    VSync(0);
    race_recordings(game);
}

/* 8013b5a4 builds tables from the choice model's vertex directions,
 * with odd entries rotated yzx. Retail keeps 128 angles on the stack,
 * and spins forever when no other choice differs by 96..4000. */
static void trail_tables(const ObjectHeader *choices, int16_t *order, uint8_t *spans)
{
    const unsigned count = choices->list.vertex_count;
    int32_t angles[128];
    if (count > 128) abort();
    for (unsigned j = 0; j < count; ++j) {
        order[j] = -1;
        spans[j] = 255;
    }
    for (unsigned i = 0; i < count; ++i) {
        const VariableRecordTableEntry *d = &choices->list.table[i];
        const int16_t x = i & 1 ? d->component_1_or_tpage : d->component_0_or_depth;
        const int16_t z = i & 1 ? d->component_0_or_depth : d->component_2_or_clut;
        angles[i] = ratan2(x, z) + 2048;
        if (angles[i] == 4096) angles[i] = 0;
    }
    unsigned selected = 0;
    for (unsigned j = 0; j < count; ++j) {
        int32_t best = -1;
        for (unsigned i = 0; i < count; ++i)
            if (angles[i] != -1 && best < angles[i]) {
                selected = i;
                best = angles[i];
            }
        order[j] = (int16_t)selected;
        angles[selected] = -angles[selected];
        if (!angles[selected]) angles[selected] = -2;
    }
    for (unsigned i = 0; i < count; ++i) {
        int32_t *angle = &angles[order[i]];
        *angle = *angle == -2 ? 0 : -*angle;
    }
    for (unsigned i = 0; i < count; ++i) {
        unsigned n = 0;
        for (;; ++n) {
            if (n == count) abort();
            const int32_t delta = angles[order[i]] - angles[order[(i + n) % count]];
            const int32_t gap = delta < 0 ? -delta : delta;
            if (gap <= 4000 && gap >= 96) break;
        }
        spans[i] = (uint8_t)(n - 1);
    }
}

/* 8013b5a4 over the viewed craft's first slot model, in retail's heap. Retail
 * shares these with every wreck, indexed by the wreck's own count; G also
 * builds native tables for each racer whose model has more choices. */
static void race_trail_order(ShipGameRace *race, const ObjectHeader *choices)
{
    const unsigned count = choices->list.vertex_count;
    race->trail_choices = count;
    race->trail_order = ship_heap_alloc_rear(ship_temp_heap, count * sizeof *race->trail_order);
    race->trail_spans = ship_heap_alloc_rear(ship_temp_heap, count);
    trail_tables(choices, race->trail_order, race->trail_spans);
    for (unsigned i = 0; i < 14; ++i) { /* rows 0..13 back three-model chains */
        ShipTrailTables *own = &race->own_trails[i];
        const ObjectHeader *model = race->models.slots[3 * i].model;
        own->count = 0;
        if (!model || model->list.vertex_count <= count) continue;
        trail_tables(model, own->order, own->spans);
        own->count = model->list.vertex_count;
    }
}

void ship_game_race_scene(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    race->debris.trails_enabled = true; /* 80176280; nothing clears it */
    if (!race_split_screen) {
        if (game->entry.track_id == 4)
            ship_weather_init(&race->weather, ship_temp_heap, &cosmetic_random,
                              &race->circuit.circuit, &game->gte);
        else if (game->entry.track_id == 6)
            ship_backdrop_init(&race->backdrop, ship_temp_heap, &cosmetic_random,
                               race->scene_objects[0], race->animations.scripts,
                               race->animations.count, &game->gte);
    }
    ship_effect_debris_init(&race->debris, ship_temp_heap);
    race->event_records = ship_effect_event_init(ship_temp_heap);
#ifndef SHIP_NO_DISPLAY
    const QuadTextureResource *textures[24];
    memcpy(textures, game->assets.effects.frames, 16 * sizeof *textures);
    memcpy(textures + 16, game->assets.effects.fades, 8 * sizeof *textures);
    ship_effect_particle_init(&race->particles, ship_temp_heap, textures);
#else
    ship_effect_particle_init(&race->particles, ship_temp_heap, NULL);
#endif
    race_trail_order(race, race->models.slots[3 * race_primary_racer_index].model);
}

static void race_actors(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    const uint8_t track = game->entry.track_id;
    TransformObject *root = (TransformObject *)(void *)race->camera.object;
    ShipBirds *birds = &race->birds;
    birds->circuit = &race->circuit.circuit;
    birds->random = &cosmetic_random;
    birds->gte = &game->gte;
    birds->walk_mode = game->frontend_result;
    ship_bird_init(birds, ship_temp_heap, root, race->start, race_ships[race_primary_racer_index].section,
                    race_split_screen, track);
    ship_racer_model_clones(game->assets.entries, root, racer_ship_by_slot, game->entry.entrant_count,
                            race_ships);
}

static void race_routes(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    ship_output_init(&race->outputs, ship_temp_heap, &race->circuit.circuit, game->entry.track_id);
    if (race_speed_class.camera_routes_enabled) {
        race->routes = (ShipCircuitRoutes){
            .wire = race->config, .bytes = sizeof race->config,
            .entries = race->config_entries, .entry_count = CIRCUIT_ENTRY_COUNT};
        /* 80175eb0, the view-blend mode, is retail-initialized 0 and never written. */
        ship_circuit_routes(&race->routes, &race->circuit.circuit, 0);
    } else {
        memset(race->config, 0, 4); /* 800f4c34: config word +0 */
    }
}

static void race_cadence(ShipGameRace *race)
{
    race->frames = race_split_screen ? 2 : 1;
    race->frames_left = race->frames;
}

void ship_game_race_setup(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    const uint8_t track = game->entry.track_id;
    race_actors(game);

    /* 80145230 replaces the first two frame buffers' FT4/FT3 pools (retail
     * 801e5678/801e566c, which 800ee338 also owns) and the claimed pair. */
    ShipFrame *frame = &game->host->frame;
    race->visual->render = (ShipRenderResources){
        .banks = race->visual->banks, .bank_capacity = sizeof race->visual->banks / sizeof *race->visual->banks};
    ship_texture_banks(&race->visual->render, &game->textures, (const int16_t (*)[21])race->chunk_indices,
                       (int16_t)race->chunk_count, (int16_t)frame->index);
    if (SHIP_SCENE_AVAILABLE) {
        ship_scene_circuit(); /* G can enable scene publication after the circuit loads. */
        ship_game_world_load(&race->circuit);
        ship_billboards_prepare(&race->billboards);
    }
    for (unsigned i = 0; i < 2; ++i) {
        frame->buffers[i].quads = race->visual->render.quad_buffers[i];
        frame->buffers[i].triangles = race->visual->render.split_buffers[i];
    }
    frame->renderer->quads = race->visual->render.quads;
    frame->renderer->split = race->visual->render.split;

    race_routes(game);
    ship_loading_finish_pair(&game->host->loading);
    ship_resources_finish(ship_game_resources(game));
    ship_frame_mask(frame, 1);
    race_cadence(race);
    /* PSX keeps the two full boot-replacement pages. Split views claim
     * them in turn; the DMA callback releases each independently. */
#ifndef SHIP_PSX
    ship_frame_resize(frame, ship_temp_heap, race->frames + 1);
#endif
    for (int32_t i = 0; i < frame->count; ++i) {
        game->host->display.ot[i] = frame->buffers[i].ot;
        game->host->display.packets[i] = frame->buffers[i].packets;
    }
    const Racer *viewed = &race_racers[race_primary_racer_index];
    game->clip_width = viewed->drawenv_page_0->clip.w;  /* retail halfwords [2]/[3] */
    game->clip_height = viewed->drawenv_page_0->clip.h;
    game->random_query = (int32_t)game->random_master;
    game->host->frontend.presentation_mode = 2; /* menu_state_f0: 80137be4 restarts music */
    ship_display_dither(&game->host->display, 1);
    if (track >= 9 && track <= 12) ship_display_dither(&game->host->display, 0);
    int32_t max_faces = 0;
    for (int32_t i = 0; i < race->circuit.circuit.section_count; ++i)
        if (race->circuit.circuit.sections[i].face_count > max_faces)
            max_faces = race->circuit.circuit.sections[i].face_count;
    /* 8016fc7c: the track workspace follows four handler words in the shared
     * words. Every retail section fits; a longer one gets its own workspace. */
    const size_t track_bytes = (13 + 2 * (size_t)max_faces) * sizeof(ShipTrackVertex);
    game->host->renderer.clip = &race->visual->clip;
    game->host->renderer.triangle_workspace = (ShipTriangleWorkspace *)game->host->renderer.shared;
    if (16 + track_bytes <= SHIP_SCRATCH_WORDS * sizeof(uint32_t)) {
        game->host->renderer.track_workspace = (ShipTrackVertex *)(game->host->renderer.shared + 4);
    } else {
        race->visual->track_workspace = malloc(track_bytes);
        if (!race->visual->track_workspace) abort();
        game->host->renderer.track_workspace = race->visual->track_workspace;
    }
    game->host->renderer.width = game->clip_width;
    game->host->renderer.height = game->clip_height;
    game->host->renderer.quad_order = (ShipClipOrder){{0, 1, 3, 2}};
    game->host->renderer.tri_order = (ShipClipOrder){{0, 1, 2, 0}};
    ship_game_race_simulation_init(game);
}

void ship_sim_load(ShipGame *game)
{
    race_require_entry();
    race_archive(game);
    ship_archive_next(); /* texture bank indices */
    /* The indexed sky image can advance the shared placement cursors.
     * Its RGB backdrop and strip packets are display-only. */
    ship_texture_upload_indexed(ship_archive_entry(0), 0);
    ship_archive_next();
    ship_archive_next(); /* backdrop colours */
    ship_race_samples_load(&game->sound, game->spatial.samples);
    race_circuit(game);
    ship_archive_next(); /* display triangle batches */
    race_face_slots(game);
    race_models(game);
    race_grid(game);
    race_trail_rings(game);
    ship_circuit_fix_visibility(&game->race.circuit);
    ship_circuit_clear_marks(&game->race.circuit.circuit);
    race_pickups(game);
    race_controls(game);
    race_recordings(game);
    ship_game_race_scene(game);
    race_actors(game);
    race_routes(game);
    race_cadence(&game->race);
    game->random_query = (int32_t)game->random_master;
    ship_game_race_simulation_init(game);
}

void ship_game_race_data_release(ShipGame *game)
{
    free(game->race.replay.frames);
    free(game->race.replay.samples);
    game->race.replay = (ShipRaceReplay){0};
    if (game->race.visual) {
        free(game->race.visual->track_workspace);
        game->race.visual->track_workspace = NULL;
    }
}

void ship_game_race_unload(ShipGame *game)
{
    ship_game_race_data_release(game);
    ShipRaceUnload unload = {
        .temp = ship_temp_heap, .main = ship_main_heap, .active = &ship_active_heap,
        .ships = race_ships, .racers = race_racers, .setup = &game->entry,
        .link_status = race_link_mode, .primary = race_primary_racer_index, .secondary = race_secondary_racer_index,
        .texture_count = &texture_slot_count, .texture_end = &game->race.base_textures,
        .sound = &game->sound, .spatial = &game->spatial, .geometry = &game->sound_geometry,
        .engine = &game->sound_engine,
    };
    ship_race_unload(&unload);
    /* The next grid may populate fewer model slots than this race did. */
    game->race.models = (ShipRaceModels){0};
    game->textures.count = (int16_t)texture_slot_count;
}

void ship_game_race_session(ShipGame *game)
{
    ship_race_progress_reset(game->league, &game->entry.track_group);
    game->race.round = 0;
}

bool ship_game_race_next(ShipGame *game)
{
    ShipGameRace *race = &game->race;
    RosterEntry *entry = &game->entry;
    /* Main also zeroes 801cd99c, which nothing reads. Its texture and VRAM
     * cursor restores are those race entry repeats. */
    if (race_phase == 6) {
        ++race->round;
        game->league[0xa7] = (uint8_t)ship_challenge_track((uint8_t)(game->league[0xa5] + race->round),
                                                           (int8_t)entry->track_group);
    } else if (race->results.advance_race) {
        entry->track_id = (uint8_t)(ship_challenge_track((uint8_t)race->results.next_course.slot,
                                                           (int8_t)entry->track_group) + 1);
        race_phase = entry->saved_race_phase;
    } else if (race->results.advance_challenge == 1) {
        race_phase = 8;
    } else {
        return false;
    }
    race->unknown_8f0ac = 0;
    return true;
}
