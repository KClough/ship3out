/* Native 80145ce0/8014733c/8014aad4 trail insertion.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_main.h"
#include "game_state.h"
#include "racer_effects.h"
#include "collision_vectors.h"
#include "gte_native.h"
#include "asset.h"
#include "camera_player.h"
#include "camera_simulation.h"
#include "camera_projection.h"
#include "game_scalars.h"
#include "racer_state.h"
#include "scene_record.h"
#include "start_control.h"
#include "game_renderer_internal.h"
#include <stdio.h>
#include "ship_abort.h"
#include <string.h>
#ifdef SHIP_PSX
#include "psx.h"
#endif

extern const uint8_t ship_class_red[8], ship_class_green[8], ship_class_blue[8];

/* The four XYZ writes leave each native VECTOR's pad untouched. */
static RacerResetEntry *race_trail_entry(const ShipGame *game, RacerResetBlock *block,
                                         const Ship *ship, const VECTOR *center)
{
    const int32_t count = game->race.trail_count;
    if (!block || count <= 0 || count > 7 || block->value < 0 || block->value >= count) {
        fprintf(stderr, "[G] unbacked trail ring: 8014733c/8014aad4\n");
        abort();
    }
    block->value = (block->value + count - 1) % count;
    RacerResetEntry *entry = &block->entries[block->value];
    entry->flag = 1;
    ship_vector_copy(&entry->direction, (VECTOR){ship->dir[0], ship->dir[1], ship->dir[2], 0});
    ship_vector_copy(&entry->axis_b, (VECTOR){ship->lateral_x, ship->lateral_y, ship->lateral_z, 0});
    ship_vector_copy(&entry->axis_a, (VECTOR){ship->up_axis[0], ship->up_axis[1], ship->up_axis[2], 0});
    ship_vector_copy(&entry->center, (VECTOR){center->vx, center->vy, center->vz, 0});
    return entry;
}

static void race_trail_main(ShipGame *game, unsigned index, Gte *gte)
{
    ShipGameRace *race = &game->race;
    const Ship *ship = &race_ships[index];
    uint32_t *random = &cosmetic_random;
    const int32_t color = (128 - (ship_effect_random(random) & 127)) * 16;
    VECTOR center = {0};
    memcpy(&center.vx, ship->trail_center_bytes, 12);
    RacerResetEntry *entry = race_trail_entry(game, &race_racers[race_primary_racer_index].engine_trail_bank[index],
                                             ship, &center);
    RacerTrailPair *pair = &race->trail_pairs[index];
    const int32_t far = pair->fade_to_black == 0 ? 255 * 16 : 0;
    for (unsigned i = 21; i < 24; ++i) gte_write_ctrl(gte, i, far);
    uint32_t rgb;
    if (race->energy[index] < 75 && (race_racers[index].flags_0c & 0x200) && !(ship->flags & 1)) {
        rgb = 0xc0c0c0;
    } else {
        if (ship->cls >= 8) {
            fprintf(stderr, "[G] unbacked trail class %u: 8014733c\n", ship->cls);
            abort();
        }
        rgb = ship_class_red[ship->cls] | (uint32_t)ship_class_green[ship->cls] << 8 |
              (uint32_t)ship_class_blue[ship->cls] << 16;
    }
    /* Retail loads an unwritten stack CODE. Native uses zero under the
     * explicitly approved exception; RGB and every GPU command stay strict. */
    gte_write_data(gte, 6, rgb);
    gte_write_data(gte, 8, pair->fade_amount > 0 ? pair->fade_amount : color);
    gte_execute(gte, SHIP_GTE_DPCS);
    const uint32_t faded = gte_read_data(gte, 22);
    for (unsigned i = 0; i < 3; ++i) entry->color[i] = faded >> (i * 8);
    entry->color_code = faded >> 24;
    if (pair->fade_amount > 0) {
        pair->fade_amount -= 512;
        if (pair->fade_amount < 0) pair->fade_amount = 0;
    } else if ((ship_effect_random(random) & 3) == 1) {
        pair->fade_amount = (ship_effect_random(random) & 7) * 512;
        pair->fade_to_black = 0;
    } else {
        const int32_t roll = ship_effect_random(random) & 3;
        if (roll == 1) {
            pair->fade_amount = (ship_effect_random(random) & 7) * 512;
            pair->fade_to_black = roll;
        }
    }
}

static void race_trail_tip(const ShipGame *game, RacerResetBlock *block, unsigned index, unsigned side)
{
    const Ship *ship = &race_ships[index];
    int32_t shade = (int16_t)((ship->update_displacement >> 3) - (game->race.trail_shade >> 3)) >> 1;
    if (shade < 0) shade = 0;
    if (shade >= 256) shade = 255;
    RacerResetEntry *entry = race_trail_entry(game, block, ship, &game->race.ship_tips[side][index]);
    for (unsigned i = 0; i < 3; ++i) entry->color[i] = shade;
}

static unsigned race_trails_update(ShipGame *game, int32_t view)
{
    Gte *gte = &game->view_gte;
    unsigned inserted = 0;
    for (unsigned i = 21; i < 24; ++i) gte_write_ctrl(gte, i, 0);
    for (unsigned i = 0; i < 15; ++i) {
        const Ship *ship = &race_ships[i];
        if (race_link_mode == 2 && ship_racer_type_zero(race_racers, i) && !race_split_screen) {
            if (ship->ship_index >= 15) {
                fprintf(stderr, "[G] unbacked tip-trail racer: 80145ce0\n");
                abort();
            }
            Racer *racer = &race_racers[ship->ship_index];
            race_trail_tip(game, racer->wingtip_trail_0, i, 0);
            race_trail_tip(game, racer->wingtip_trail_1, i, 1);
        }
        if (ship_racer_effect_bit(race_racers, view, ship->view_mask)) {
            race_trail_main(game, i, gte);
            ++inserted;
        } else {
            RacerResetBlock *block = &race_racers[race_primary_racer_index].engine_trail_bank[i];
            if (block->entries[0].flag)
                for (int32_t j = 0; j < game->race.trail_count; ++j) block->entries[j].flag = 0;
        }
    }
    Racer *racer = race_active_racer;
    if (race_ships[racer->ship_index].flags & 4)
        for (int32_t i = 0; i < game->race.trail_count; ++i) {
            racer->wingtip_trail_0->entries[i].flag = 0;
            racer->wingtip_trail_1->entries[i].flag = 0;
        }
    return inserted;
}

static bool scene_trail_active(const ShipGameRace *race, unsigned index, const Ship *ship)
{
    /* History belongs to the ship. Cloaking hides it only from other views. */
    return race->wrecks[index] == -1 && !(ship->flags_ec & 0x8000) && ship->cls < 8;
}

static bool scene_trail_visible(const ShipGameRace *race, unsigned index, unsigned viewed)
{
    const Ship *ship = &race_ships[index];
    return scene_trail_active(race, index, ship) && (index == viewed || !(ship->flags_ec & 0x10000));
}

/* Use the same world pose as the full-detail hull. The queued
 * model's engine point is scratch and can be local to its node. */
static VECTOR scene_trail_center(const ShipGameRace *race, unsigned index)
{
    const Ship *ship = &race_ships[index];
    MATRIX basis;
    ViewObject scratch;
    ship_effect_rotation(&basis, &scratch, ship->angle[0], ship->angle[1], ship->angle[2]);
    /* The ghost uses the transparent preview hull, not the ghost slot's model. */
    const SVECTOR origin = race_phase == 1 && index == (unsigned)race_replay_target_index ?
        race->models.preview_nozzle : ship->origin;
    VECTOR pos = ship->pos;
    int32_t *const xyz[] = { &pos.vx, &pos.vy, &pos.vz };
    for (unsigned a = 0; a < 3; ++a)
        *xyz[a] += (basis.m[a][0] * origin.vx + basis.m[a][1] * origin.vy + basis.m[a][2] * origin.vz) >> 12;
    return pos;
}

static bool race_trail_oriented(const ShipGameRace *race, const Racer *racer)
{
    return racer->f39c == (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown ||
           racer->f39c == (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_player ||
           race->camera_blend.blend_flag;
}

#ifndef SHIP_PSX
static uint32_t scene_trail_mix(uint32_t from, uint32_t to, unsigned part, unsigned whole)
{
    uint32_t rgb = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        const unsigned a = (from >> shift) & 255, b = (to >> shift) & 255;
        rgb |= ((a * (whole - part) + b * part + whole / 2) / whole) << shift;
    }
    return rgb;
}

static void scene_trail_sample(const ShipGameRace *race, unsigned index, const Ship *ship, const VECTOR *center,
                               unsigned fraction)
{
    ShipTrailHistory *history = &race->visual->scene_trail_samples[index];
    const RacerResetBlock *block = &race->visual->scene_trails[index];
    const RacerResetEntry *latest = &block->entries[block->value];
    const RacerResetEntry *previous = &block->entries[(block->value + 1) % race->trail_count];
    uint32_t rgb = ship_asset_u32(latest->color);
    /* The PAL update supplies the next tint. Emit toward it over the
     * following steps, then keep that tint attached to this bit of exhaust. */
    if (race->effects_update.step.count > 1 && previous->flag)
        rgb = scene_trail_mix(ship_asset_u32(previous->color), rgb, fraction, SHIP_TRAIL_UNITS);
    history->head = (uint8_t)((history->head + 1) % SHIP_TRAIL_SAMPLES);
    if (history->count < SHIP_TRAIL_SAMPLES) ++history->count;
    history->samples[history->head] = (ShipTrailSample){
        .center = {center->vx, center->vy, center->vz},
        .axis_a = {ship->up_axis[0], ship->up_axis[1], ship->up_axis[2]},
        .axis_b = {ship->lateral_x, ship->lateral_y, ship->lateral_z},
        .time = race->visual->scene_trail_clock * SHIP_TRAIL_UNITS + fraction, .rgb = rgb,
    };
}

static uint32_t scene_trail_color(unsigned cls)
{
    return ship_class_red[cls] | (uint32_t)ship_class_green[cls] << 8 | (uint32_t)ship_class_blue[cls] << 16;
}

static void race_trails_publish(const ShipGame *game, unsigned view, bool first, unsigned inserted)
{
    /* Insertion writes far colour even without a visible ship. Only DPCS
     * changes the rest, pushing one colour at a time into the output FIFO.
     * Keep its older entries, not the driving GTE's unrelated history. */
    const Gte *in = &game->view_gte;
    Gte *out = game->host->renderer.gte;
    memcpy(out->fc, in->fc, sizeof out->fc);
    if (inserted) {
        memcpy(out->rgbc, in->rgbc, sizeof out->rgbc);
        out->code_origin[0] = in->code_origin[0];
        memcpy(out->ir, in->ir, sizeof out->ir);
        memcpy(out->mac + 1, in->mac + 1, 3 * sizeof out->mac[0]);
        out->flag = in->flag;
        for (unsigned i = 0; i < 3; ++i) {
            const bool keep = i + inserted < 3;
            const Gte *source = keep ? out : in;
            const unsigned slot = keep ? i + inserted : i;
            memcpy(out->rgb[i], source->rgb[slot], sizeof out->rgb[i]);
            out->code_origin[i + 1] = source->code_origin[slot + 1];
        }
    }
    if (!first || !ship_scene_on) return;
    const ShipGameRace *race = &game->race;
    ++race->visual->scene_trail_clock;
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        const unsigned index = race->grid_order[i];
        const Ship *ship = &race_ships[index];
        RacerResetBlock *block = &race->visual->scene_trails[index];
        if (!scene_trail_active(race, index, ship)) {
            if (block->entries[block->value].flag) *block = (RacerResetBlock){0};
            race->visual->scene_trail_samples[index].count = 0;
            continue;
        }
        const VECTOR pos = scene_trail_center(race, index);
        RacerResetEntry *entry = race_trail_entry(game, block, ship, &pos);
        uint32_t rgb = scene_trail_color(ship->cls);
        if ((race->effects_update.step.count > 1 || index == view) &&
            ship_racer_effect_bit(race_racers, view, ship->view_mask)) {
            const RacerResetBlock *palette = &race_racers[race_primary_racer_index].engine_trail_bank[index];
            rgb = ship_asset_u32(palette->entries[palette->value].color);
        }
        for (unsigned a = 0; a < 3; ++a) entry->color[a] = rgb >> (8 * a);
        scene_trail_sample(race, index, ship, &pos, 0);
    }
}

void ship_game_race_step_trails(const ShipGame *game, unsigned phase)
{
    const ShipGameRace *race = &game->race;
    const unsigned steps = race->effects_update.step.count;
    if (!ship_scene_on || steps < 2 || race_countdown_state.countdown > 0) return;
    const unsigned fraction = phase * (SHIP_TRAIL_UNITS / steps);
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        const unsigned index = race->grid_order[i];
        const Ship *ship = &race_ships[index];
        if (!scene_trail_active(race, index, ship) || !race->visual->scene_trail_samples[index].count) continue;
        const VECTOR pos = scene_trail_center(race, index);
        scene_trail_sample(race, index, ship, &pos, fraction);
    }
}

/* The historical ribbon bends through emitted samples. The chase-view
 * plume is straight: its PAL colour knots travel aft from the live nozzle. */
static void scene_trail_ribbon(const ShipGame *game, const ViewCamera *camera, unsigned index,
                               unsigned fraction, bool oriented)
{
    const ShipGameRace *race = &game->race;
    const ShipTrailHistory *history = &race->visual->scene_trail_samples[index];
    const int32_t count = race->trail_count;
    if (history->count < 2 || count < 2) return;
    const uint32_t span = (uint32_t)(count - 1) * SHIP_TRAIL_UNITS;
    const uint32_t now = race->visual->scene_trail_clock * SHIP_TRAIL_UNITS + fraction;
    const int32_t shrink = oriented ? 4 : 40 / count;
    const int32_t fade_step = 4096 / (oriented ? count : count - 1);
    const int32_t initial_fade = oriented ? history->oriented_fade[0] +
        (int32_t)((int64_t)(history->oriented_fade[1] - history->oriented_fade[0]) * fraction / SHIP_TRAIL_UNITS) : 0;
    const Ship *ship = &race_ships[index];
    const int32_t spacing = race->playback_mode == 2 ? 512 : 128;
    Gte gte = *game->host->renderer.gte;
    for (unsigned i = 21; i < 24; ++i) gte_write_ctrl(&gte, i, 0);
    enum { RINGS = SCENE_MODEL_VERTICES / 4 };
    int16_t packed[RINGS * 4][3];
    uint8_t colors[RINGS][3];
    SVECTOR center = {0};
    int32_t head[3] = {0};
    unsigned rings = 0;
    const ShipTrailSample *newer = NULL;
    for (unsigned k = 0; k < history->count && rings < RINGS; ++k) {
        const ShipTrailSample *sample =
            &history->samples[(history->head + SHIP_TRAIL_SAMPLES - k) % SHIP_TRAIL_SAMPLES];
        uint32_t age = now - sample->time;
        /* Slide the whole Classic strip with the live nozzle, but keep
         * Legacy's ring spacing. Substep-wide quads collapse on the pixel grid. */
        if (k && age < span) {
            if (ship_scene_classic) {
                if (age % SHIP_TRAIL_UNITS) continue;
            } else if (oriented && age % SHIP_TRAIL_UNITS != fraction) continue;
        }
        uint32_t rgb = sample->rgb;
        RacerResetEntry entry = {0};
        if (age > span) {
            /* Cut between the last sample inside the span and this one. */
            if (!newer) break;
            const uint32_t from = now - newer->time;
            const int64_t t = age > from ? (int64_t)(span - from) * 4096 / (age - from) : 0;
            entry.center = (VECTOR){
                newer->center[0] + (int32_t)((sample->center[0] - (int64_t)newer->center[0]) * t / 4096),
                newer->center[1] + (int32_t)((sample->center[1] - (int64_t)newer->center[1]) * t / 4096),
                newer->center[2] + (int32_t)((sample->center[2] - (int64_t)newer->center[2]) * t / 4096), 0};
            rgb = scene_trail_mix(newer->rgb, rgb, span - from, age - from);
            age = span;
        } else {
            entry.center = (VECTOR){sample->center[0], sample->center[1], sample->center[2], 0};
        }
        entry.axis_a = (VECTOR){sample->axis_a[0], sample->axis_a[1], sample->axis_a[2], 0};
        entry.axis_b = (VECTOR){sample->axis_b[0], sample->axis_b[1], sample->axis_b[2], 0};
        if (!rings) {
            head[0] = entry.center.vx; head[1] = entry.center.vy; head[2] = entry.center.vz;
            center = (SVECTOR){
                (int16_t)((uint32_t)entry.center.vx + (uint32_t)camera->object->x),
                (int16_t)((uint32_t)entry.center.vy + (uint32_t)camera->object->y),
                (int16_t)((uint32_t)entry.center.vz + (uint32_t)camera->object->z), 0};
        }
        const int32_t scale = (oriented ? 24 : 40) - (int32_t)(shrink * age / SHIP_TRAIL_UNITS);
        SVECTOR points[4];
        if (oriented) {
            entry.center = (VECTOR){head[0], head[1], head[2], 0};
            ship_effect_oriented_points(camera, &entry, ship, scale, (int32_t)(spacing * age / SHIP_TRAIL_UNITS),
                                        &points[0], &points[1], &points[3], &points[2]);
        } else {
            SVECTOR quad[4];
            ship_effect_trail_points(camera, &entry, scale, scale, quad);
            points[0] = quad[0]; points[1] = quad[1]; points[2] = quad[3]; points[3] = quad[2];
        }
        for (unsigned p = 0; p < 4; ++p) {
            const int16_t x = (uint16_t)points[p].vx - (uint16_t)center.vx;
            const int16_t y = (uint16_t)points[p].vy - (uint16_t)center.vy;
            const int16_t z = (uint16_t)points[p].vz - (uint16_t)center.vz;
            int16_t *vertex = packed[rings * 4 + p];
            vertex[0] = p & 1 ? z : x;
            vertex[1] = p & 1 ? x : y;
            vertex[2] = p & 1 ? y : z;
        }
        gte_write_data(&gte, 6, rgb);
        gte_write_data(&gte, 8, initial_fade + (int32_t)(fade_step * age / SHIP_TRAIL_UNITS));
        gte_execute(&gte, SHIP_GTE_DPCS);
        const uint32_t faded = gte_read_data(&gte, 22);
        for (unsigned a = 0; a < 3; ++a) colors[rings][a] = (uint8_t)(faded >> (a * 8));
        ++rings;
        if (age == span) break;
        newer = sample;
    }
    if (rings < 2) return;
    const SceneInstance instance = { .owner = SCENE_OWNER_TRAIL + index, .mode = SCENE_MODEL_ORIENTED,
        .translation = {head[0], head[1], head[2]} };
    if (!ship_scene_model_begin(&instance, &packed[0][0], rings * 4)) return;
    for (unsigned r = 0; r + 1 < rings; ++r)
        for (unsigned f = 0; f < 4; ++f) {
            SceneModelFace face = { .corners = 4, .flags = SCENE_DRAW_SEMI | SCENE_DRAW_CULL };
            for (unsigned k = 0; k < 4; ++k) {
                const unsigned ring = r + scene_trail_faces[f][k] / 4;
                face.indices[k] = (uint8_t)(r * 4 + scene_trail_faces[f][k]);
                memcpy(face.color[k], colors[ring], 3);
            }
            ship_scene_model_face(&face, NULL);
        }
    ship_scene_model_end();
}

static void scene_trail_pal(const ShipGame *game, unsigned index, bool oriented)
{
    const ShipGameRace *race = &game->race;
    const bool stepped = race->effects_update.step.count > 1;
    ship_scene_effects_stepped(stepped);
    scene_trail_ribbon(game, race->visual->eye, index, 0, oriented);
    ship_scene_effects_stepped(false);
}

void ship_game_race_step_view_trails(const ShipGame *game, const ViewCamera *camera, unsigned viewed,
                                     unsigned phase)
{
    const ShipGameRace *race = &game->race;
    if (race_countdown_state.countdown > 0 || race_split_screen) return;
    const unsigned fraction = phase * (SHIP_TRAIL_UNITS / race->effects_update.step.count);
    const uint8_t mask = race->visual->director ? race->visual->watch_mask[viewed] : race_ships[viewed].view_mask;
    const bool player_trail = (race->visual->director || !(race_ships[viewed].flags & 0x10004)) &&
        ship_racer_effect_bit(race_racers, viewed, mask);
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        const unsigned index = race->grid_order[i];
        const Ship *ship = &race_ships[index];
        const bool oriented = index == viewed && race_trail_oriented(race, &race_racers[viewed]);
        if ((index == viewed && !player_trail) || !scene_trail_visible(race, index, viewed) ||
            (!oriented && !ship_scene_in_range(ship->pos.vx, ship->pos.vy, ship->pos.vz)))
            continue;
        scene_trail_ribbon(game, camera, index, fraction, oriented);
    }
}
#endif

void ship_game_race_view_trails_update(ShipGame *game, int32_t view, bool first)
{
    const bool update = !race_countdown_state.halt || game->race.trails_first;
    game->race.trails_first = !race_countdown_state.halt;
    if (!update || race_countdown_state.countdown > 0) return;
    const unsigned inserted = race_trails_update(game, view);
#ifdef SHIP_PSX
    /* Both passes use the same hardware COP2; no recorder to publish to. */
    (void)inserted;
    (void)first;
#else
    if (ship_game_capturing(game))
        SHIP_EMIT(game, "trail insertion", race_trails_publish(game, view, first, inserted));
#endif
}

/* Adapt a sampled nozzle to the native oriented-strip and fan helpers.
 * The insertion already retained these axes with the center. */
static void nozzle_axes(Ship *out, const RacerResetEntry *head)
{
    memcpy(out->dir, &head->direction, sizeof out->dir);
    memcpy(out->up_axis, &head->axis_a, sizeof out->up_axis);
    out->lateral_x = head->axis_b.vx;
    out->lateral_y = head->axis_b.vy;
    out->lateral_z = head->axis_b.vz;
}

/* 80146c04 / 80147728: retain the four-point permutation, ring-indexed
 * colours and early return before queueing an incomplete ordinary strip. */
static bool race_trail_mesh(const ShipGame *game, unsigned index, const RacerResetBlock *block,
                            bool oriented, int32_t initial_fade, bool scene_only)
{
    const ShipGameRace *race = &game->race;
    const int32_t count = race->visual->trails.count;
    if (count < 2 || count > 7 || block->value < 0 || block->value >= count) {
        fprintf(stderr, "[G] unbacked trail mesh: 80146c04/80147728\n");
        abort();
    }
    Gte scene_gte;
    Gte *gte = game->host->renderer.gte;
    if (scene_only) {
        scene_gte = *gte;
        gte = &scene_gte;
    }
    ObjectHeader *model = &race->visual->trail_models[index];
    /* A missing Classic strip can use the independently sampled history.
     * Keep the native model untouched, including a partially written strip. */
    VariableRecordTableEntry vertices[7 * 4];
    uint8_t records[6 * 4 * 24];
    VariableRecordTableEntry *table = model->list.table;
    uint8_t *primitives = (uint8_t *)model->list.records;
    if (scene_only && ship_scene_classic_full) {
        table = vertices;
        memcpy(records, primitives, (count - 1) * 4 * 24);
        primitives = records;
    }
    const ViewObject *camera = race->visual->eye->object;
    const RacerResetEntry *head = &block->entries[block->value];
#ifdef SHIP_PSX
    if (psx_interpolate && psx_drawing_motion) {
        const RacerResetBlock *sample = psx_sample_trail(block, oriented);
        head = &sample->entries[sample->value];
        /* Oriented sections all use the nozzle pose, but their original
         * PAL slots still supply each section's colour. */
        if (!oriented) block = sample;
    }
#endif
    const SVECTOR center = {
        (int16_t)((uint32_t)head->center.vx + (uint32_t)camera->x),
        (int16_t)((uint32_t)head->center.vy + (uint32_t)camera->y),
        (int16_t)((uint32_t)head->center.vz + (uint32_t)camera->z), 0,
    };
    int32_t scale = oriented ? 24 : 40, fade = oriented ? initial_fade : 0;
    const int32_t shrink = oriented ? 4 : 40 / count;
    const int32_t fade_step = 4096 / (oriented ? count : count - 1);
    const unsigned shift = race->visual->trails.playback ? 9 : 7;
    Ship nozzle;
    if (oriented) nozzle_axes(&nozzle, head);
    int32_t slot = block->value;
    uint32_t colors[7];
    for (int32_t i = 0; i < count; ++i) {
        const RacerResetEntry *entry = &block->entries[slot];
        if (!oriented && !entry->flag && !scene_only) return false;
        if (scene_only && !entry->flag) entry = head;
        SVECTOR points[4];
        if (oriented) {
            ship_effect_oriented_points(race->visual->eye, head, &nozzle,
                scale, (int32_t)((uint32_t)i << shift),
                &points[0], &points[1], &points[3], &points[2]);
        } else if (scene_only) {
            SVECTOR quad[4];
            ship_effect_trail_points(race->visual->eye, entry, scale, scale, quad);
            points[0] = quad[0]; points[1] = quad[1]; points[2] = quad[3]; points[3] = quad[2];
        } else {
            ship_effect_square_points(race->visual->eye, entry, scale, &race->visual->trail_quads,
                &points[0], &points[1], &points[3], &points[2]);
        }
        for (unsigned p = 0; p < 4; ++p) {
            VariableRecordTableEntry *vertex = &table[i * 4 + p];
            const int16_t x = (uint16_t)points[p].vx - (uint16_t)center.vx;
            const int16_t y = (uint16_t)points[p].vy - (uint16_t)center.vy;
            const int16_t z = (uint16_t)points[p].vz - (uint16_t)center.vz;
            vertex->component_0_or_depth = p & 1 ? z : x;
            vertex->component_1_or_tpage = p & 1 ? x : y;
            vertex->component_2_or_clut = p & 1 ? y : z;
        }
        gte_write_data(gte, 6, ship_asset_u32(entry->color));
        gte_write_data(gte, 8, (uint32_t)fade);
        gte_execute(gte, SHIP_GTE_DPCS);
        colors[slot] = gte_read_data(gte, 22);
        scale -= shrink;
        fade += fade_step;
        slot = (slot + 1) % count;
    }
    uint8_t *quad = primitives;
    slot = block->value;
    for (int32_t i = 0; i < count - 1; ++i) {
        const int32_t next = (slot + 1) % count;
        for (unsigned face = 0; face < 4; ++face, quad += 24) {
            const uint32_t a = colors[face < 2 ? next : slot];
            const uint32_t b = colors[face < 2 ? slot : next];
            ship_asset_put32(quad + 8, a); ship_asset_put32(quad + 12, b);
            ship_asset_put32(quad + 16, a); ship_asset_put32(quad + 20, b);
        }
        slot = next;
    }
    if (scene_only && ship_scene_classic_full) {
        const SceneInstance instance = {.owner = SCENE_OWNER_TRAIL + index, .mode = SCENE_MODEL_ORIENTED,
            .rotation = {4096,0,0,0,4096,0,0,0,4096},
            .translation = {head->center.vx, head->center.vy, head->center.vz}};
        const ShipModel strip = {.vertices = (s16 (*)[6])table, .primitives = primitives,
            .vertex_count = count * 4, .primitive_count = (count - 1) * 4};
        ship_scene_classic_model(&instance, &strip, &(ShipModelSettings){0}, NULL);
        return true;
    }
    MATRIX *matrix = (MATRIX *)model->transform;
    ship_matrix_set_translation(matrix,
        (int32_t)((uint32_t)(int32_t)center.vx - (uint32_t)camera->x),
        (int32_t)((uint32_t)(int32_t)center.vy - (uint32_t)camera->y),
        (int32_t)((uint32_t)(int32_t)center.vz - (uint32_t)camera->z));
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned column = 0; column < 3; ++column)
            matrix->m[row][column] = row == column ? 4096 : 0;
    if (ship_scene_on && ((oriented && race->effects_update.step.count < 2) || scene_only)) {
        const SceneInstance instance = { .owner = SCENE_OWNER_TRAIL + index, .mode = SCENE_MODEL_ORIENTED,
            .translation = {head->center.vx, head->center.vy, head->center.vz} };
        ship_game_model_detail(&model->list, &instance, NULL, NULL);
        if (scene_only) return true;
    }
    ship_model_queue_push(&game->host->game_renderer, &race->visual->model_queue, model, 0, 0,
                          ship_scene_classic ? SCENE_OWNER_TRAIL + index : 0);
    return true;
}

/* Only the authored mesh fade samples autopilot thrust. The flare is full-bright. */
static int32_t race_trail_volume(const ShipGame *game, unsigned index, uint32_t *random)
{
    const Ship *ship = &race_ships[index];
    if (game->race.energy[index] < 75 && (race_racers[index].flags_0c & 0x200) &&
        !race_countdown_state.halt && !(ship->flags & 1))
        return 255;
    if (ship->autopilot_time_left) return random ? (ship_effect_random(random) & 63) + 128 : 255;
    const int32_t volume = (int16_t)ship->thrust_scalar >> 2;
    return volume >= 256 ? 255 : volume;
}

static ShipTrackGlow road_glow_inputs(const ShipGameRace *race, uint32_t *random)
{
    const Ship *primary = &race_ships[race_primary_racer_index];
    return (ShipTrackGlow){
        .circuit = &race->circuit.circuit, .random = random,
        .sparks = primary->lap_number != 0,
        .starting = primary->handler == (void (*)())(void (*)(void))ship_start_control,
        .countdown_camera = race_racers[race_primary_racer_index].f39c ==
            (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown};
}

static bool road_glow_enabled(const ShipGame *game, unsigned index, unsigned viewed)
{
    return index != viewed && (game->entry.track_id == 7 || !race_split_screen) &&
           game->race.effects_update.debris_enabled;
}

static bool trail_visible(const ShipGameRace *race, const Racer *active, unsigned index, uint8_t mask)
{
    const Ship *ship = &race_ships[index];
    return race->wrecks[index] == -1 && (!(ship->flags_ec & 0x10000) || index == active->ship_index) &&
           !(ship->flags_ec & 0x8000) && ship_racer_effect_bit(race_racers, active->ship_index, mask);
}

/* Only the native near-ship pass advances the cosmetic stream. Replay
 * those draws from its starting seed when emitting the road glows. */
static uint32_t race_road_sparks(const ShipGame *game)
{
    const ShipGameRace *race = &game->race;
    const uint32_t seed = cosmetic_random;
    if (race_countdown_state.countdown > 0 || race->frame_clock < 101 || !race->effects_update.debris_enabled)
        return seed;
    const ShipTrackGlow in = road_glow_inputs(race, &cosmetic_random);
    if (!in.sparks) return seed;
    const unsigned viewed = race_active_racer->ship_index;
    const RacerResetBlock *blocks = race_racers[race_primary_racer_index].engine_trail_bank;
    for (unsigned i = 0; i < 15; ++i) {
        if (road_glow_enabled(game, i, viewed) && trail_visible(race, race_active_racer, i, race_ships[i].view_mask) &&
            blocks[i].entries[blocks[i].value].flag &&
            ship_racer_button_held(race_ships[i].view_mask, &race_racers[viewed]))
            ship_effect_road_sparks(&in);
    }
    return seed;
}

static void race_track_glow(const ShipGame *game, ShipEffects *effects, unsigned index,
                            const VECTOR *pos, CVECTOR color, uint32_t *road_seed)
{
    const ShipGameRace *race = &game->race;
    const ShipTrailFrame *frame = &race->visual->trails;
    const ShipTrailEmitter *emitter = &frame->emitters[index];
    if (!emitter->road) return;
    const bool near = emitter->near;
    const Section *section = &race->circuit.circuit.sections[emitter->section];
    if (!near && !(ship_scene_classic_full && ship_scene_classic_live))
        return;
    const CVECTOR tint = {color.r >> 1, color.g >> 1, color.b >> 1, 0};
    ShipTrackGlow in = {.circuit = &race->circuit.circuit, .random = road_seed, .sparks = frame->sparks,
                        .starting = frame->starting, .countdown_camera = frame->countdown_camera};
    in.scene_ship = ship_scene_classic_live ? index + 1 : 0;
    const uint8_t *first = effects->renderer->packets;
#ifndef SHIP_PSX
    if (ship_scene_classic_live) {
        ShipRaceStepView *view = &race->visual->step_views[race->visual->step_view_count - 1];
        view->road[view->road_count++] = (ShipRoadSample){
            .seed = *road_seed, .color = tint, .ship = index, .sparks = in.sparks,
            .starting = in.starting, .countdown_camera = in.countdown_camera,
        };
        ship_scene_effects_stepped(true);
    }
#endif
    if (!near) {
        const ViewObject *eye = effects->camera->object;
        /* Supplemental receivers must not shift the next near ship's jitter. */
        uint32_t seed = *road_seed;
        Gte gte = *effects->renderer->gte;
        ShipRenderer renderer = {.gte = &gte};
        ShipEffects scratch = {.renderer = &renderer, .event_texture = effects->event_texture, .camera = effects->camera};
        in.random = &seed;
        in.step_eye = (const int32_t[]){eye->x, eye->y, eye->z};
        in.step_section = effects->camera->section;
        ship_effect_track_glow(&scratch, &in, section, pos, tint);
        ship_scene_effects_stepped(false);
        return;
    }
    ship_effect_track_glow(effects, &in, section, pos, tint);
    if (ship_scene_classic_live) {
        ship_scene_effects_stepped(false);
        ship_scene_classic_replace(first, effects->renderer->packets);
    }
}

static bool trail_view_visible(const ShipGameRace *race, unsigned index)
{
    const uint8_t mask = race->visual->director ? race->visual->watch_mask[index] : race_ships[index].view_mask;
    return trail_visible(race, race_active_racer, index, mask);
}

static bool trail_exhaust_visible(const ShipGameRace *race, unsigned index)
{
    if (index != race_active_racer->ship_index) return race->frame_clock >= 101;
    return race->visual->director || !(race_ships[index].flags & 0x10004);
}

/* 8014683c visits the shared image bank in ship order. Sample the old
 * rectangle before publishing the next one, even on a held race clock.
 * Neither the interpolated nozzle nor an extra picture owns this history. */
static void race_glow_update(const ShipGame *game)
{
    const ShipGameRace *race = &game->race;
    const Racer *active = race_active_racer;
    if (race_countdown_state.countdown > 0 ||
        !(race->playback_mode == 2 || game->race_menu.director || (active->destroyed && !race_split_screen)))
        return;
    ShipRaceVisual *visual = race->visual;
    const ShipCameraFrame *frame = &visual->published[visual->current_view];
    Gte projection = {0};
#ifdef SHIP_PSX
    /* A Gte on the console aliases COP2. Restore the sampled world lens. */
    uint32_t saved[11];
    for (unsigned i = 0; i < 11; ++i) saved[i] = gte_read_ctrl(&projection, i < 8 ? i : i + 16);
#endif
    ship_world_projection(&projection, frame->basis.m, frame->lens.aspect, frame->lens.screen, frame->lens.distance);
    gte_write_ctrl(&projection, 24, (uint32_t)frame->geometry[0] << 16);
    gte_write_ctrl(&projection, 25, (uint32_t)frame->geometry[1] << 16);
    const RacerResetBlock *blocks = race_racers[race_primary_racer_index].engine_trail_bank;
    for (unsigned i = 0; i < 15; ++i) {
        if (!ship_racer_type_zero_mode_one(race_racers, i) || !trail_view_visible(race, i) ||
            !trail_exhaust_visible(race, i)) continue;
        const RacerResetEntry *entry = &blocks[i].entries[blocks[i].value];
        if (!entry->flag) continue;
        RacerTrailState *state = &visual->trail_state[i];
        visual->glow_volume[i] = ship_effect_glow_sample(state, race_racers, i, active, race->frame_clock,
                                                        visual->glow_pixels, &visual->glow_read[i]);
        ship_effect_glow_box(&projection, visual->eye, entry, &race_ships[i], state, race->frame_clock,
                             (int16_t)game->host->presentation.page);
    }
#ifdef SHIP_PSX
    for (unsigned i = 0; i < 11; ++i) gte_write_ctrl(&projection, i < 8 ? i : i + 16, saved[i]);
#endif
}

/* Reproject the flare and fans with the PAL visit's visibility. */
static void race_trail_glow(const ShipGame *game, const RacerResetBlock *block,
                            unsigned index, int32_t volume, uint32_t *road_seed)
{
    const ShipGameRace *race = &game->race;
#ifdef SHIP_PSX
    if (psx_interpolate && psx_drawing_motion) block = psx_sample_trail(block, true);
#endif
    const RacerResetEntry *entry = &block->entries[block->value];
    if (!entry->flag) return;
    const VECTOR pos = {entry->center.vx, entry->center.vy, entry->center.vz, 0};
    const CVECTOR color = {entry->color[0], entry->color[1], entry->color[2], 0};
    if (volume >= 256) volume = 255;
    const ShipTrailFrame *frame = &race->visual->trails;
    const bool local = index == frame->player;
    int32_t delta[3];
    const int32_t *offset = NULL;
    if (ship_scene_on && local) {
        const VECTOR socket = scene_trail_center(race, index);
        delta[0] = (uint32_t)socket.vx - (uint32_t)pos.vx;
        delta[1] = (uint32_t)socket.vy - (uint32_t)pos.vy;
        delta[2] = (uint32_t)socket.vz - (uint32_t)pos.vz;
        offset = delta;
    }
    const bool replay = frame->replay;
    const bool glow_view = frame->glow_view;
    const bool glow = frame->emitters[index].glow;
    const unsigned output = local && !replay && !glow ? SHIP_FLARE_BOTH : SHIP_FLARE_CLASSIC;
    const bool record_flare = ship_scene_on && (output & SHIP_FLARE_SCENE);
    /* scene_ship_exhaust recorded the other ships' nozzle fans. Even a
     * stock demo needs them when the director interpolates PAL pictures. */
    const bool replace = ship_scene_classic && !game->host->frame.classic_pal &&
        (game->presentation_steps > 1 || game->race_menu.director) &&
        (record_flare || (scene_trail_visible(race, index, race_active_racer->ship_index) &&
                          (!local || race->visual->director || (replay && !(race_ships[index].flags & 0x10000)))));
    const uint8_t *first = game->host->renderer.packets;
    if (glow_view) {
        if (!glow) {
            if (record_flare) ship_scene_exhaust_begin_at(index, SCENE_EXHAUST_FLARE, offset);
            ship_effect_flare(&race->visual->effects, &pos, 128, color, (uint8_t)volume, output);
            if (replace) ship_scene_classic_flare(index, first, game->host->renderer.packets);
            if (record_flare) ship_scene_exhaust_end();
        } else {
            volume = race->visual->glow_volume[index];
            if (ship_scene_classic) {
                const RECT read = race->visual->glow_read[index];
                const SceneClassicGlow sample = {
                    .head = {SCENE_CLASSIC_GLOW, 0, sizeof sample}, .ship = index,
                    .page = frame->page, .color = {color.r, color.g, color.b},
                    .mask = frame->destroyed ? 0x4210 : 0x7fff, .volume = volume,
                    .x = read.x, .y = read.y, .width = read.w, .height = read.h,
                };
                ship_scene_classic_glow(&sample);
            }
            if (volume) {
                const int32_t half = volume >> 1;
                ship_effect_flare(&race->visual->effects, &pos, half, color, (uint8_t)volume, SHIP_FLARE_CLASSIC);
                ship_effect_halo(&race->visual->effects, index, &pos, color, volume, frame->page, SHIP_FLARE_CLASSIC);
            }
            if (ship_scene_on) ship_scene_exhaust_begin_at(index, SCENE_EXHAUST_CORE,
                ship_scene_classic && (game->host->frame.classic_pal || game->presentation_steps == 1) ? NULL : offset);
            Ship caster;
            nozzle_axes(&caster, entry);
            caster.cls = frame->emitters[index].cls;
            ship_effect_glow_fans(&race->visual->effects, &pos, &caster);
            if (ship_scene_on) ship_scene_exhaust_end();
            if (ship_scene_classic) ship_scene_classic_flare(index, first, game->host->renderer.packets);
        }
    } else {
        const int32_t size = local ? (volume >> 3) + 48 : 144;
        if (record_flare) ship_scene_exhaust_begin_at(index, SCENE_EXHAUST_FLARE, offset);
        ship_effect_flare(&race->visual->effects, &pos, size, color, (uint8_t)volume, output);
        if (replace) ship_scene_classic_flare(index, first, game->host->renderer.packets);
        if (record_flare) ship_scene_exhaust_end();
    }
    race_track_glow(game, &race->visual->effects, index, &pos, color, road_seed);
}

#ifndef SHIP_PSX
static void scene_reflections(const ShipGame *game, const ShipEffects *effects, unsigned viewed,
                              const int32_t eye[3], const Section *eye_section, unsigned phase)
{
    const ShipGameRace *race = &game->race;
    if (race_countdown_state.countdown > 0 || race->frame_clock < 101 ||
        (game->entry.track_id != 7 && race_split_screen) || !race->effects_update.debris_enabled)
        return;
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        const unsigned index = race->grid_order[i];
        const Ship *ship = &race_ships[index];
        if (index == viewed || !scene_trail_visible(race, index, viewed)) continue;
        const VECTOR pos = scene_trail_center(race, index);
        const uint32_t rgb = scene_trail_color(ship->cls);
        const CVECTOR color = {(rgb & 255) >> 1, ((rgb >> 8) & 255) >> 1, (rgb >> 16) >> 1, 0};
        ship_effect_track_reflection(effects, &race->circuit.circuit, ship->section, eye_section, eye, &pos,
                                     index, color, race->visual->scene_trail_clock, phase, race->effects_update.step.count);
    }
}

void ship_game_race_scene_reflections(const ShipGame *game, ShipEffects *effects, const ShipRaceStepView *view,
                                      const int32_t eye[3], const Section *eye_section, unsigned phase)
{
    if (!ship_scene_classic || game->host->frame.classic_pal) {
        scene_reflections(game, effects, view->viewed, eye, eye_section, phase);
        return;
    }
    for (unsigned i = 0; i < view->road_count; ++i) {
        const ShipRoadSample *sample = &view->road[i];
        /* Move the receiver each step, but keep the PAL-authored colour
         * and size jitter. Never consume the game's cosmetic stream. */
        uint32_t random = sample->seed;
        const ShipTrackGlow in = {
            .circuit = &game->race.circuit.circuit, .random = &random, .sparks = sample->sparks,
            .starting = sample->starting, .countdown_camera = sample->countdown_camera,
            .scene_ship = sample->ship + 1, .step_eye = eye, .step_section = eye_section,
        };
        const VECTOR pos = scene_trail_center(&game->race, sample->ship);
        ship_effect_track_glow(effects, &in, race_ships[sample->ship].section, &pos, sample->color);
    }
}

static void scene_ship_exhaust(const ShipGame *game, unsigned viewed, uint32_t road_seed)
{
    const ShipGameRace *race = &game->race;
    const bool replay = race->playback_mode == 2 || game->race_menu.director;
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        const unsigned index = race->grid_order[i];
        const Ship *ship = &race_ships[index];
        const bool followed = index == viewed;
        /* Keep the base star even when there is no nozzle disc to sample. */
        if (!scene_trail_visible(race, index, viewed)) continue;
        const bool halo = (replay || (race_active_racer->destroyed && !race_split_screen)) &&
            ship_racer_type_zero_mode_one(race_racers, index) && (!followed || race->visual->director || !(ship->flags & 0x10004));
        const bool flare = !followed || race->visual->director || (replay && !(ship->flags & 0x10000));
        if (!halo && !flare) continue;
        /* A flare belongs to the live nozzle even when its ribbon has no
         * history or is beyond the ribbon's draw distance. */
        const VECTOR center = scene_trail_center(race, index);
        const uint32_t rgb = scene_trail_color(ship->cls);
        const CVECTOR color = {rgb, rgb >> 8, rgb >> 16, 0};
        const int32_t size = replay || race_active_racer->destroyed ? 128 : 144;
        const unsigned output = SHIP_FLARE_SCENE | (followed ? SHIP_FLARE_SOCKET : 0);
        /* R supplies both fans for a glow, including the post-destruction camera.
         * Classic reconstructs both from its own sample. */
        if (halo ? !ship_scene_classic : flare) {
            ship_scene_exhaust_begin(index, SCENE_EXHAUST_FLARE);
            ship_effect_flare(&race->visual->effects, &center, size, color, 128, output);
            ship_scene_exhaust_end();
            if (ship_scene_classic_full && !followed && race->frame_clock >= 101 &&
                !ship_racer_effect_bit(race_racers, viewed, race->visual->director ? race->visual->watch_mask[index] : ship->view_mask)) {
                /* There is no native packet span to replace for this ship. */
                ship_scene_classic_flare(index, game->host->renderer.packets, game->host->renderer.packets);
                race_track_glow(game, &race->visual->effects, index, &center, color, &road_seed);
            }
        }
        /* Equal-depth fans draw in submission order: star, then halo. */
        if (halo && !ship_scene_classic)
            ship_effect_halo(&race->visual->effects, index, &center, color, 255, game->host->presentation.page, output);
        const RacerResetBlock *block = &race->visual->scene_trails[index];
        if (block->entries[block->value].flag && !followed && !race_split_screen &&
            ship_scene_in_range(ship->pos.vx, ship->pos.vy, ship->pos.vz)) {
            if (race->effects_update.step.count < 2) {
                if (!ship_scene_classic_full) race_trail_mesh(game, index, block, false, 0, true);
            } else
                scene_trail_pal(game, index, false);
        }
    }
}
#endif

/* Finish the followed ship's history after the particle pass: an autopilot
 * thrust sample consumes the same random stream. Drawing only reads it. */
static int32_t race_trail_fade(ShipGame *game)
{
    const ShipGameRace *race = &game->race;
    if (race_countdown_state.countdown > 0 || race_split_screen) return -1;
    const unsigned i = race_active_racer->ship_index;
    const Ship *ship = &race_ships[i];
    if (race->wrecks[i] != -1 || (ship->flags & 0x10004) ||
        !ship_racer_effect_bit(race_racers, i, ship->view_mask)) return -1;
    return (int32_t)((uint32_t)(255 - race_trail_volume(game, i, &cosmetic_random)) << 4);
}

#ifndef SHIP_PSX
static void scene_trail_fade(const ShipGameRace *race, int32_t fade)
{
    const unsigned i = race_active_racer->ship_index;
    if (scene_trail_active(race, i, &race_ships[i])) {
        ShipTrailHistory *history = &race->visual->scene_trail_samples[i];
        history->oriented_fade[0] = history->count < 2 ? fade : history->oriented_fade[1];
        history->oriented_fade[1] = fade;
    }
}
#endif

static void publish_trails(const ShipGame *game, ShipTrailFrame *frame, int32_t fade, uint32_t seed)
{
    frame->active = race_countdown_state.countdown <= 0;
    if (!frame->active) return;
    const ShipGameRace *race = &game->race;
    const Racer *active = race_active_racer;
    const unsigned player = active->ship_index;
    const RacerResetBlock *blocks = race_racers[race_primary_racer_index].engine_trail_bank;
    frame->player = player;
    frame->count = race->trail_count;
    frame->fade = fade;
    frame->seed = seed;
    frame->page = game->host->presentation.page;
    frame->destroyed = active->destroyed != 0;
    frame->playback = race->playback_mode == 2;
    frame->replay = frame->playback || game->race_menu.director;
    frame->glow_view = frame->replay || (frame->destroyed && !race_split_screen);
    frame->oriented = race_trail_oriented(race, active);
    const ShipTrackGlow road = road_glow_inputs(race, &seed);
    frame->sparks = road.sparks;
    frame->starting = road.starting;
    frame->countdown_camera = road.countdown_camera;
    bool tips = false;
    for (unsigned i = 0; i < 15; ++i) {
        const Ship *ship = &race_ships[i];
        ShipTrailEmitter *out = &frame->emitters[i];
        const uint8_t mask = race->visual->director ? race->visual->watch_mask[i] : ship->view_mask;
        const bool visible = ship_racer_effect_bit(race_racers, player, mask);
        const bool live = trail_visible(race, active, i, mask);
        out->near = ship_racer_button_held(mask, &race_racers[player]);
        out->eligible = !race_split_screen && race->wrecks[i] == -1 && (i == player || !(ship->flags_ec & 0x10000));
        out->mesh = out->eligible && (i == player ? fade >= 0 : visible && out->near);
        out->exhaust = live && trail_exhaust_visible(race, i);
        out->tips = live && race_link_mode == 2 && ship_racer_type_zero(race_racers, i);
        out->road = road_glow_enabled(game, i, player) && ship->section;
        if (out->road) out->section = ship->section - race->circuit.circuit.sections;
        if (out->tips) {
            out->rate = ship->rate[0];
            out->limit = ship->yaw_rate_limit;
            tips = true;
        }
        if (out->exhaust) {
            out->glow = frame->glow_view && ship_racer_type_zero_mode_one(race_racers, i);
            out->volume = i == player ? race_trail_volume(game, i, NULL) : 128;
            out->cls = ship->cls;
        }
#ifndef SHIP_PSX
        if (out->mesh) frame->engines[i] = blocks[i];
        else if (out->exhaust) {
            /* Flare-only ships need just the current and previous nozzle. */
            const int head = blocks[i].value;
            const int old = head + 1 == frame->count ? 0 : head + 1;
            frame->engines[i].value = head;
            frame->engines[i].entries[head] = blocks[i].entries[head];
            frame->engines[i].entries[old] = blocks[i].entries[old];
        }
#endif
    }
#ifdef SHIP_PSX
    frame->engines = blocks;
    if (tips) {
        frame->tips[0] = active->wingtip_trail_0;
        frame->tips[1] = active->wingtip_trail_1;
    }
#else
    if (tips) {
        frame->tips[0] = *active->wingtip_trail_0;
        frame->tips[1] = *active->wingtip_trail_1;
    }
#endif
}

void ship_game_race_view_trails(ShipGame *game)
{
    const int32_t fade = race_trail_fade(game);
    const uint32_t seed = race_road_sparks(game);
    if (!ship_game_capturing(game)) return;
#ifndef SHIP_PSX
    if (ship_scene_on && fade >= 0) scene_trail_fade(&game->race, fade);
#endif
    race_glow_update(game);
    ShipTrailFrame *frame = &game->race.visual->trails;
    publish_trails(game, frame, fade, seed);
    SHIP_EMIT(game, "trails", ship_game_race_view_trails_draw(game, frame));
}

/* 801461c4 / 80146480 / 801466c8. Two ordered passes, then tip strips. */
void ship_game_race_view_trails_draw(const ShipGame *game, const ShipTrailFrame *frame)
{
    const ShipGameRace *race = &game->race;
    bool mesh = true, exhaust = true;
#ifdef SHIP_PSX
    if (psx_interpolate && (psx_deferred & (PSX_TRAILS | PSX_EXHAUST))) {
        mesh = psx_drawing_motion == !!(psx_deferred & PSX_TRAILS);
        exhaust = psx_drawing_motion == !!(psx_deferred & PSX_EXHAUST);
        if (!mesh && !exhaust) return;
    }
#endif
    race->visual->gouraud_quad_bytes = 0;
    race->visual->trail_quads = 0;
#ifndef SHIP_PSX
    if (ship_scene_classic_live) race->visual->step_views[race->visual->step_view_count - 1].road_count = 0;
#endif
    if (!frame->active) return;
    const int32_t fade = frame->fade;
    uint32_t road_seed = frame->seed;
    for (unsigned i = 21; i < 24; ++i) gte_write_ctrl(game->host->renderer.gte, i, 0);
    const unsigned player = frame->player;
#ifndef SHIP_PSX
    if (ship_scene_on) {
        scene_ship_exhaust(game, player, road_seed);
        if (!ship_scene_classic_live) {
            const ViewCamera *camera = race->visual->effects.camera;
            const ViewObject *object = camera->object;
            const int32_t eye[] = {object->x, object->y, object->z};
            ship_scene_effects_stepped(race->effects_update.step.count > 1);
            scene_reflections(game, &race->visual->effects, player, eye, camera->section, 0);
            ship_scene_effects_stepped(false);
        }
    }
#endif
    const RacerResetBlock *blocks = frame->engines;
    for (unsigned i = 0; mesh && i < 15; ++i) {
        const ShipTrailEmitter *emitter = &frame->emitters[i];
        if (!emitter->eligible) continue;
        if (i != player) {
            if (emitter->mesh && race_trail_mesh(game, i, &blocks[i], false, 0, false)) continue;
#ifndef SHIP_PSX
            if (ship_scene_classic_full && scene_trail_visible(race, i, player)) {
                const RacerResetBlock *history = &race->visual->scene_trails[i];
                if (history->entries[history->value].flag)
                    race_trail_mesh(game, i, history, false, 0, true);
            }
#endif
        } else if (fade >= 0) {
            const bool oriented = frame->oriented;
#ifndef SHIP_PSX
            const Ship *ship = &race_ships[i];
            if (ship_scene_on && scene_trail_active(race, i, ship)) {
                if (oriented ? race->effects_update.step.count > 1 :
                    ship_scene_in_range(ship->pos.vx, ship->pos.vy, ship->pos.vz))
                    scene_trail_pal(game, i, oriented);
            }
#endif
            race_trail_mesh(game, i, &blocks[i], oriented, fade, false);
        }
    }
    for (unsigned i = 0; i < 15; ++i) {
        const ShipTrailEmitter *emitter = &frame->emitters[i];
        if (exhaust && emitter->exhaust)
            race_trail_glow(game, &blocks[i], i, emitter->volume, &road_seed);
        if (mesh && emitter->tips) {
            Ship tip_ship;
            tip_ship.rate[0] = emitter->rate;
            tip_ship.yaw_rate_limit = emitter->limit;
            /* Both rings are the active racer's: key them to its ship. */
            const uint8_t *first = race->visual->effects.renderer->packets;
            for (unsigned side = 0; side < 2; ++side) {
#ifdef SHIP_PSX
                const RacerResetBlock *tip = frame->tips[side];
                if (psx_interpolate && psx_drawing_motion) tip = psx_sample_trail(tip, false);
#else
                const RacerResetBlock *tip = &frame->tips[side];
#endif
                if (ship_scene_on) ship_scene_exhaust_begin(player, side ? SCENE_EXHAUST_TIP1 : SCENE_EXHAUST_TIP0);
                ship_effect_ship_trail(&race->visual->effects, &tip_ship, tip, frame->count,
                    128, &race->visual->gouraud_quad_bytes);
            }
            if (ship_scene_on) ship_scene_exhaust_end();
            if (ship_scene_classic_live) ship_scene_classic_replace(first, race->visual->effects.renderer->packets);
        }
    }
}
