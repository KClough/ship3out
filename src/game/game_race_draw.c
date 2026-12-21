/* Native 801303d0 and its ship representation producers.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "race_fleet.h"
#include "game_state.h"
#include "game_scalars.h"
#include "ship_appearance.h"
#include "racer_effects.h"
#include "camera_simulation.h"
#include "effects_internal.h"
#include "transform_ops.h"
#include "asset.h"
#include "scene_record.h"
#include "game_renderer_internal.h"
#include <stdio.h>
#include "ship_abort.h"
#include <string.h>
#ifdef SHIP_PSX
#include "psx.h"
#endif

static void race_brake_rotation(MATRIX *local, int16_t angle)
{
#ifdef SHIP_PSX
    /* Euler(0, angle, 0): skip four SDK calls for the fixed axes.
     * As in ship_matrix_euler, leave translation and padding alone. */
    const int sine = rsin(angle), cosine = rcos(angle);
    local->m[0][0] = local->m[2][2] = cosine;
    local->m[0][2] = -sine;
    local->m[2][0] = sine;
    local->m[1][1] = 4096;
    local->m[0][1] = local->m[1][0] = local->m[1][2] = local->m[2][1] = 0;
#else
    ship_matrix_euler(local, 0, angle, 0);
#endif
}

/* The local airbrake rotation has no translation. Preserve the two LLIR
 * products and the hinge position from the first one. */
static void race_brake_pose(Gte *gte, const MATRIX *parent, const MATRIX *world,
                            const MATRIX *local, MATRIX *out)
{
    MATRIX product;
    ship_gte_compose_transform(gte, parent, world, &product);
    ship_gte_matrix(gte, 8, &product);
    for (unsigned column = 0; column < 3; ++column) {
        ship_gte_load_column(gte, local, column);
        gte_execute(gte, SHIP_GTE_LLIR);
        ship_gte_store_column(gte, out, column);
        out->t[column] = product.t[column];
    }
}

/* 800e8514: composed +8, articulation +28, source +48 in the retail
 * slot. These are distinct native MATRIX owners, not a guest slot overlay. */
static void race_model_update(Gte *gte, ShipRaceSlot *slot)
{
    if (!slot->parent) {
        ship_matrix_copy((const MATRIX *)slot->model->transform, &slot->composed);
    } else {
        race_brake_pose(gte, &slot->parent->composed, &slot->world, &slot->local, &slot->composed);
        ship_matrix_copy(&slot->composed, (MATRIX *)slot->model->transform);
        slot->model->transform->transform_dirty = 1;
    }
    /* Native names reflect the tree: retail visits +70, then +6c. */
    if (slot->child) race_model_update(gte, slot->child);
    if (slot->sibling) race_model_update(gte, slot->sibling);
}

static void race_ship_basis(const ObjectHeader *node, const Ship *ship)
{
    ViewObject *view = (ViewObject *)node->transform;
    ship_view_position(view, ship->pos.vx, ship->pos.vy, ship->pos.vz);
    ship_effect_rotation((MATRIX *)view, view, ship->angle[0], ship->angle[1], ship->angle[2]);
}

static void race_ship_point(ShipGame *game, const ObjectHeader *node, const Ship *ship,
                            int16_t x, int16_t y, int16_t z, int32_t out[3])
{
    ViewObject *view = (ViewObject *)node->transform;
    ship_gte_matrix(&game->view_gte, 8, (const MATRIX *)view);
    ship_gte_vector(&game->view_gte, 0, x, y, z);
    gte_execute(&game->view_gte, SHIP_GTE_LLV0);
    int16_t corner[3];
    for (unsigned i = 0; i < 3; ++i) corner[i] = (int16_t)gte_read_data(&game->view_gte, 9 + i);
#ifdef SHIP_PSX
    /* LLV0 only reads the basis; neither it nor the corner reads dirty it. */
    (void)ship;
#else
    ship_effect_rotation((MATRIX *)view, view, ship->angle[0], ship->angle[1], ship->angle[2]);
#endif
    out[0] = view->x + corner[0]; out[1] = view->y + corner[1]; out[2] = view->z + corner[2];
}

static void race_ship_origin(ShipGame *game, const ObjectHeader *node, Ship *ship)
{
    int32_t origin[3];
    race_ship_point(game, node, ship, ship->origin.vx, ship->origin.vy, ship->origin.vz, origin);
    memcpy(ship->trail_center_bytes, origin, sizeof origin);
}

static unsigned race_ship_face_index(const ShipGameRace *race, const Ship *ship)
{
    unsigned face = ship->section->face;
    while (!(race->circuit.circuit.faces[face].flags & 1)) ++face;
    return face + !(ship->flags & 0x20);
}

static const TrackFace *race_ship_face(const ShipGameRace *race, const Ship *ship)
{
    return &race->circuit.circuit.faces[race_ship_face_index(race, ship)];
}

static unsigned director_floors(const ShipGameRace *race, const Ship *ship, const TrackFace *faces[SCENE_DIRECTOR_FLOORS])
{
    if (ship->flags & 0x10) return 0; /* airborne */
    const Circuit *circuit = &race->circuit.circuit;
    const TrackFace *floor = race_ship_face(race, ship);
    const TrackPoint *origin = &circuit->points[floor->point[0]];
    faces[0] = floor;
    unsigned count = 1;

    /* Only a slope rising from a shared edge can catch a nose or tail.
     * Extending a downhill plane backwards would lift ships over crests;
     * extending a disconnected landing would lift them before a jump. */
    const Section *ends[] = {ship->section->prev, ship->section->next};
    for (unsigned i = 0; i < 2; ++i) {
        const Section *s = ends[i];
        if (!s) continue;
        const TrackFace *face = &circuit->faces[s->face];
        for (int k = 0; k < s->face_count; ++k, ++face) {
            if (!(face->flags & 1) || ((face->flags ^ floor->flags) & 4)) continue;
            unsigned shared = 0;
            int64_t height = 0;
            for (unsigned j = 0; j < 4; ++j) {
                for (unsigned l = 0; l < 4; ++l) shared += face->point[j] == floor->point[l];
                const TrackPoint *p = &circuit->points[face->point[j]];
                height += ((int64_t)p->vx - origin->vx) * floor->normal.vx +
                          ((int64_t)p->vy - origin->vy) * floor->normal.vy +
                          ((int64_t)p->vz - origin->vz) * floor->normal.vz;
            }
            if (shared == 2 && height > 0) faces[count++] = face;
            break;
        }
    }
    return count;
}

static unsigned race_ship_visual_index(const ShipGameRace *race, const Ship *ship, unsigned index)
{
    unsigned selected = index;
    if ((race_phase == 1 && index == (unsigned)race_replay_target_index) || (ship->flags_ec & 0x10000))
        selected = (unsigned)race->models.preview[(ship->flags_ec & 0x10000) &&
                                                index == (unsigned)race_secondary_racer_index];
    if (selected >= 14) {
        fprintf(stderr, "[G] unbacked full ship model %u/%u: 8012f500\n", index, selected);
        abort();
    }
    return selected;
}

/* Both exterior representations leave trail points and a resident pose.
 * The full representation also articulates the entrant's own brake chain,
 * even when the visible body belongs to a preview slot. */
static void race_ship_exterior_pose(ShipGame *game, unsigned index, const ObjectHeader *node, bool full)
{
    ShipGameRace *race = &game->race;
    Ship *ship = &race_ships[index];
    race_ship_basis(node, ship);
    if (full) {
        int16_t angles[2];
        ship_airbrake_angles(ship, angles);
        race_brake_rotation(&race->models.slots[index * 3 + 1].local, angles[0]);
        race_brake_rotation(&race->models.slots[index * 3 + 2].local, angles[1]);
        race_model_update(&game->view_gte, &race->models.slots[index * 3]);
    }
    if (!full || (!race_split_screen && ship_racer_type_zero_mode_one(race_racers, index))) {
        const int16_t tilt = (int32_t)((uint32_t)rsin(race->models.phases[index] * 8) << 9) >> 16;
        for (unsigned side = 0; side < 2; ++side) {
            int32_t point[3];
            race_ship_point(game, node, ship, ship->bounds[side].vx, ship->bounds[side].vy,
                            (int16_t)(tilt + ship->bounds[side].vz), point);
            memcpy(&race->ship_tips[side][index].vx, point, sizeof point);
        }
    }
    race_ship_origin(game, node, ship);
}

/* The spectator can request an exterior the driver did not pose. Keep it
 * alive until the queue flush without repositioning the resident model. */
static const MATRIX *race_director_pose(const ShipGame *game, unsigned index, unsigned selected, bool full)
{
    const ShipGameRace *race = &game->race;
    const Ship *ship = &race_ships[index];
    MATRIX *poses = race->visual->fleet[race->visual->fleet_slot].body[index].pose;
    ViewObject scratch;
    ship_matrix_set_translation(poses, ship->pos.vx, ship->pos.vy, ship->pos.vz);
    ship_effect_rotation(poses, &scratch, ship->angle[0], ship->angle[1], ship->angle[2]);
    if (full) {
        /* A preview replaces the hull, not the chain the driver articulates. */
        const ShipRaceSlot *slots = &race->models.slots[index * 3];
        const MATRIX *parent = selected == index ? poses : (const MATRIX *)slots[0].model->transform;
        int16_t angles[2];
        ship_airbrake_angles(ship, angles);
        for (unsigned part = 1; part <= 2; ++part) {
            MATRIX local;
            race_brake_rotation(&local, angles[part - 1]);
            race_brake_pose(game->host->renderer.gte, parent, &slots[part].world, &local, &poses[part]);
        }
    }
    return poses;
}

static ShipBodyFrame *publish_body(ShipRaceVisual *visual, unsigned index, unsigned kind,
                                   unsigned model, unsigned count, uint32_t tint)
{
    ShipFleetFrame *fleet = &visual->fleet[visual->fleet_slot];
    ShipBodyFrame *body = &fleet->body[index];
    fleet->order[fleet->used++] = index;
    body->kind = kind;
    body->model = model;
    body->count = count;
    body->tint = tint;
    return body;
}

static void race_queue_part(const ShipGame *game, const ObjectHeader *node, const MATRIX *pose,
                            uint32_t tint, uint32_t owner)
{
    ShipModelQueue *queue = &game->race.visual->model_queue;
    ship_model_queue_push(&game->host->game_renderer, queue, node, 1, tint, owner);
    queue->poses[queue->count - 1] = pose;
}

static void race_ship_queue(const ShipGame *game, unsigned index, unsigned selected, bool full, bool record,
                            const MATRIX *poses, const uint8_t *color, int16_t phase)
{
    const ShipGameRace *race = &game->race;
    const Ship *ship = &race_ships[index];
    const bool plain = race_phase == 1 && (!full || index == (unsigned)race_replay_target_index);
    uint32_t tint;
    if (plain) {
        tint = ship_asset_u32(color) & 0xffffffu;
    } else {
        uint8_t rgb[4] = {color[0], color[1], color[2], 0};
        ship_colour(ship, race->wrecks[index], phase, race->timing.ticks, rgb);
        memcpy(&tint, rgb, 4);
    }
    ShipBodyFrame *body = publish_body(race->visual, index, full ? SHIP_BODY : SHIP_PULSE,
                                       full ? selected : index, full && !plain ? 3 : 1, tint);
    for (unsigned part = 0; part < body->count; ++part) {
        if (poses && (!part || selected == index)) continue; /* director already wrote this slot */
        /* A preview mesh may be shared. The entrant's final placement
         * retains its own hull basis; the brakes still belong to the mesh. */
        const ObjectHeader *node = full && !part ? race->models.slots[index * 3].model :
                                                   ship_body_model(&race->models, body, part);
        memcpy(&body->pose[part], node->transform, sizeof(MATRIX));
    }
#ifdef SHIP_PSX
    if (psx_interpolate && psx_sampling) return;
#endif
    const uint32_t owner = record ? SCENE_OWNER_SHIP + index * 4 : 0;
    for (unsigned part = 1; part < body->count; ++part)
        race_queue_part(game, ship_body_model(&race->models, body, part), &body->pose[part],
                        body->tint, owner ? owner + part : 0);
    const uint32_t hull_owner = full ? owner : ship_scene_classic_full ? SHIP_MODEL_QUEUE_ONLY :
                                ship_scene_classic ? SCENE_OWNER_SHIP + index * 4 : 0;
    race_queue_part(game, ship_body_model(&race->models, body, 0), body->pose, body->tint, hull_owner);
}

/* Record the resident exterior and its articulated parts in world space.
 * Live motion deltas cannot move a pose with PAL view/projection baked in. */
static void scene_ship_full(const ShipGame *game, unsigned index, unsigned selected,
                            const uint8_t *color, int16_t phase, bool phase_step)
{
    const ShipGameRace *race = &game->race;
    const Ship *ship = &race_ships[index];
    const bool ghost = race_phase == 1 && index == (unsigned)race_replay_target_index;
    uint8_t rgb[4] = { color[0], color[1], color[2], 0 }, later[4] = { color[0], color[1], color[2], 0 };

    if (!ghost) {
        ship_colour(ship, race->wrecks[index], phase, race->timing.ticks, rgb);
        /* PAL 2X-8X: the cloak (flags_ec 0x10000) and status pulses ramp to the
         * next update's phase (to be validated). Tick-driven steps keep this update's tick. */
        if (!ship_scene_classic)
            ship_colour(ship, race->wrecks[index], (int16_t)(phase + phase_step), race->timing.ticks, later);
    }
    uint32_t tint, next;
    memcpy(&tint, rgb, sizeof tint);
    memcpy(&next, later, sizeof next);
    next |= 1u << 24;

    MATRIX parent;
    ViewObject scratch;
    ship_effect_rotation(&parent, &scratch, ship->angle[0], ship->angle[1], ship->angle[2]);
    int16_t angles[2];
    ship_airbrake_angles(ship, angles);
    /* Only the resident ship's brakes are articulated by race_ship_exterior_pose.
     * The cloak preview has a remapped hull, not cloaked brake materials. */
    const unsigned parts = !ghost && selected == index ? 3u : 1u;
    for (unsigned part = 0; part < parts; part++) {
        const ShipRaceSlot *slot = &race->models.slots[selected * 3 + part];
        SceneInstance instance = { .owner = SCENE_OWNER_SHIP + index * 4 + part, .mode = SCENE_MODEL_ORIENTED,
            .translation = { ship->pos.vx, ship->pos.vy, ship->pos.vz } };
        if (!part) {
            for (unsigned k = 0; k < 9; k++) instance.rotation[k] = parent.m[k / 3][k % 3];
        } else {
            MATRIX local, product;
            race_brake_rotation(&local, angles[part - 1]);
            for (unsigned a = 0; a < 3; a++) {
                int64_t offset = 0;
                for (unsigned k = 0; k < 3; k++) offset += (int64_t)parent.m[a][k] * slot->world.t[k];
                instance.translation[a] += (int32_t)(offset >> 12);
                for (unsigned k = 0; k < 3; k++)
                    product.m[a][k] = (parent.m[a][0] * slot->world.m[0][k] +
                        parent.m[a][1] * slot->world.m[1][k] + parent.m[a][2] * slot->world.m[2][k]) >> 12;
            }
            for (unsigned a = 0; a < 3; a++)
                for (unsigned k = 0; k < 3; k++)
                    instance.rotation[a * 3 + k] = (product.m[a][0] * local.m[0][k] +
                        product.m[a][1] * local.m[1][k] + product.m[a][2] * local.m[2][k]) >> 12;
        }
        if (ship_scene_classic)
            ship_game_classic_detail(&slot->model->list, &instance, &tint, 5);
        else
            ship_game_model_detail(&slot->model->list, &instance, &tint, &(ShipModelLater){ .color = next });
    }
}

static void race_ship_cockpit_pose(ShipGame *game, unsigned index, ShipFleetVisit *visit, unsigned slot)
{
    ShipGameRace *race = &game->race;
    const Ship *ship = &race_ships[index];
    const ObjectHeader *node = race->models.cockpit;
    int32_t position[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
    const int32_t up[3] = {ship->lateral_x, ship->lateral_y, ship->lateral_z};
    for (unsigned i = 0; i < 3; ++i) {
        position[i] += (up[i] * race->cockpit_offsets[3]) >> 12;
        position[i] += (ship->up_axis[i] * race->cockpit_offsets[4]) >> 12;
        position[i] += (ship->dir[i] * race->cockpit_offsets[5]) >> 12;
    }
    ViewObject *view = (ViewObject *)node->transform;
    ship_view_position(view, position[0], position[1], position[2]);
    ship_effect_rotation((MATRIX *)view, view, ship->angle[0] + race->cockpit_offsets[0],
                          ship->angle[1] + race->cockpit_offsets[1], ship->angle[2] + race->cockpit_offsets[2]);
    TrackFace *face = &race->circuit.circuit.faces[race_ship_face_index(race, ship)];
    uint8_t *color = &face->tint_bytes[4];
    if (!(face->flags & 0x2a)) memcpy(race->cockpit_color, color, 3);
    else {
        if (visit) {
            visit->cockpit_face = face;
            visit->cockpit_slot = slot;
            memcpy(visit->prior_tint, color, sizeof visit->prior_tint);
        }
        memcpy(color, race->cockpit_color, 3);
    }
}

static void race_ship_cockpit_draw(const ShipGame *game, unsigned index, const ViewCamera *camera, bool record)
{
    const ShipGameRace *race = &game->race;
    const Ship *ship = &race_ships[index];
    const ObjectHeader *node = race->models.cockpit;
    const bool lit = ship->cls != 5;
    const uint8_t *color = race->cockpit_color;
    if (lit && node->list.vertex_count >= 171) {
        fprintf(stderr, "[G] unbacked cockpit hull vertices: 801384b4\n");
        abort();
    }
    const uint32_t tint = color[0] | (uint32_t)color[1] << 8 | (uint32_t)color[2] << 16;
    ShipBodyFrame *body = publish_body(race->visual, index, lit ? SHIP_LIT_HULL : SHIP_COCKPIT, index, 1, tint);
    memcpy(body->pose, node->transform, sizeof(MATRIX));
#ifdef SHIP_PSX
    if (psx_interpolate && psx_sampling) return;
#endif
    ViewObject local = {0};
    memcpy(&local, body->pose, sizeof(MATRIX));
    const ViewObject *view = &local;
    if (!lit) {
        const bool live = record && !ship_scene_classic && (game->motion_players & (1u << index));
        if (live) {
            SceneInstance instance = { .owner = SCENE_OWNER_SHIP + index * 4 + 3, .mode = SCENE_MODEL_ORIENTED,
                .translation = { view->x, view->y, view->z } };
            const MATRIX *pose = (const MATRIX *)view;
            for (unsigned k = 0; k < 9; k++) instance.rotation[k] = pose->m[k / 3][k % 3];
            ship_game_model_detail(&node->list, &instance, &tint, NULL);
        }
        race_queue_part(game, node, body->pose, tint, record && !live ? SCENE_OWNER_SHIP + index * 4 + 3 : 0);
    } else {
        ShipHull hull = {.vertices = (const int16_t *)node->list.table,
            .sections = (const uint8_t *)node->list.records, .transform = view,
            .light = (const MATRIX *)view, .vertex_last = node->list.vertex_count,
            .section_count = (uint16_t)node->list.count, .workspace = race->visual->hull_workspace};
        if (record) {
            SceneInstance instance = { .owner = SCENE_OWNER_SHIP + index * 4 + 3, .mode = SCENE_MODEL_HULL,
                .translation = { view->x, view->y, view->z } };
            for (unsigned i = 0; i < 9; i++) instance.rotation[i] = hull.light->m[i / 3][i % 3];
            if (ship_scene_model_begin(&instance, hull.vertices, hull.vertex_last + 1))
                hull.observe = ship_scene_model_face;
        }
        ship_effect_hull(&game->host->renderer, &hull, camera, color);
        if (ship_scene_on && hull.observe) ship_scene_model_end();
    }
}

typedef enum { RACE_SHIP_HIDDEN, RACE_SHIP_OMITTED, RACE_SHIP_DISTANT, RACE_SHIP_FULL, RACE_SHIP_COCKPIT } RaceShipPose;

static void race_ship_draw(const ShipGame *game, int32_t view, const ShipFleetVisit *visit, unsigned slot)
{
    const ShipGameRace *race = &game->race;
    const Racer *racer = &race_racers[view];
    const unsigned index = race->grid_order[slot];
    RaceShipPose pose = visit->grid[slot].pose;
    unsigned selected = visit->grid[slot].selected;
    const int16_t phase = visit->grid[slot].phase;
    const Ship *ship = &race_ships[index];
    const MATRIX *poses = NULL;
    if (race->visual->director) {
        /* Independent exterior LOD. Never redo the driver's trail, energy or phase writes. */
        const uint8_t bits = race->visual->watch_mask[index] >> (racer->local_view_slot == 1 ? 0 : 4);
        const RaceShipPose exterior = (bits & 2) ? RACE_SHIP_FULL : (bits & 1) ? RACE_SHIP_DISTANT : RACE_SHIP_OMITTED;
        if (exterior != pose && exterior != RACE_SHIP_OMITTED) {
            selected = race_ship_visual_index(race, ship, index);
            poses = race_director_pose(game, index, selected, exterior == RACE_SHIP_FULL);
        }
        pose = exterior;
    }
    if (pose == RACE_SHIP_COCKPIT) {
        race_ship_cockpit_draw(game, index, race->visual->eye, ship_scene_on && index == (unsigned)racer->ship_index);
        return;
    }
    const bool record = ship_scene_on &&
        ((ship_scene_classic && !ship_scene_classic_full) ||
        ((!(ship->flags_ec & 0x8000) || ship_racer_type_zero(race_racers, index)) &&
        ship_scene_in_range(ship->pos.vx, ship->pos.vy, ship->pos.vz)));
    const bool wreck_on_track = race->wrecks[index] > 0 && !(ship->flags & 0x10);
    /* Only the independent director camera can lift a hull away from its driving pose. */
    const bool director = race->visual->director && !ship_scene_classic;
    const bool world_pose = game->motion_step.count > 1 || wreck_on_track || director;
    const bool full = pose == RACE_SHIP_FULL;
    const bool queued = full || pose == RACE_SHIP_DISTANT;
    const bool detail = record && (race->visual->director || !(ship->flags & 0x10000));
    const bool hide_own = !race->visual->director && race->playback_mode != 2 && index == (unsigned)view && (ship->flags & 0x10004) == 4;
    /* Full replaces only the distant pulse and omitted exteriors. Keep
     * a queued close ship's exact PAL transform and submission order. */
    const bool exterior = detail && (ship_scene_classic ? ship_scene_classic_full && !full && !hide_own :
                                     full ? world_pose : !hide_own);
    const TrackFace *face = queued || exterior ? race_ship_face(race, ship) : NULL;
    const uint8_t *color = NULL;
    if (face)
        color = slot < visit->cockpit_slot && face == visit->cockpit_face ?
                visit->prior_tint : &face->tint_bytes[4];
    if (queued)
        race_ship_queue(game, index, selected, full, record && (ship_scene_classic || !world_pose), poses, color, phase);
    if (exterior) {
        if (!full) selected = race_ship_visual_index(race, ship, index);
        scene_ship_full(game, index, selected, color, phase, visit->phase_step);
        if (!ship_scene_classic && wreck_on_track)
            ship_scene_ship_contact(SCENE_SHIP_FLOOR, index, face,
                                    race->circuit.circuit.points);
        else if (director && race->wrecks[index] <= 0) {
            const TrackFace *faces[SCENE_DIRECTOR_FLOORS];
            const unsigned count = director_floors(race, ship, faces);
            ship_scene_director_road(index, faces, count, race->circuit.circuit.points);
        }
    }
    if (detail && !hide_own) {
        /* The walls of its section and the neighbouring ones. */
        const Section *around[3] = {ship->section->prev, ship->section, ship->section->next};
        for (unsigned s = 0; s < 3; ++s) {
            if (!around[s]) continue;
            const TrackFace *faces = &race->circuit.circuit.faces[around[s]->face];
            for (int32_t k = 0; k < around[s]->face_count; ++k)
                if (!(faces[k].flags & 1))
                    ship_scene_ship_contact(SCENE_SHIP_WALL, index, &faces[k], race->circuit.circuit.points);
        }
    }
}

/* 801303d0 visits the grid once per view. The driving masks determine
 * which models are articulated and which trail points are updated, even
 * without a consumer. A masked exterior can still be seen by a director. */
ShipEnginePair ship_game_race_update_ships(ShipGame *game, int32_t view, ShipFleetVisit *visit)
{
    ShipGameRace *race = &game->race;
    const Racer *racer = &race_racers[view];
    const unsigned near_mask = racer->local_view_slot == 1 ? 1 : 16;
    const unsigned far_mask = racer->local_view_slot == 1 ? 2 : 32;
    int32_t first = -1, second = -1, best = 0x895440, next = 0x895440;
    const bool phase_step = !race_countdown_state.halt;
    if (visit) {
        visit->phase_step = phase_step;
        visit->cockpit_slot = 0;
    }
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        const int32_t index = race->grid_order[i];
        if ((unsigned)index >= 14) {
            fprintf(stderr, "[G] unbacked ship presentation index %d: 801303d0\n", index);
            abort();
        }
        Ship *ship = &race_ships[index];
        if (!(ship->flags_ec & 0x8000) && index != racer->ship_index) {
            const int32_t distance = ship->camera_distance_sq;
            if (distance < best) { best = distance; first = index; }
            else if (distance < next) { next = distance; second = index; }
        }
        if (phase_step)
            race->models.phases[index] = (int16_t)((uint16_t)race->models.phases[index] + 1u);
        const ObjectHeader *exterior = NULL;
        RaceShipPose pose = RACE_SHIP_HIDDEN;
        unsigned selected = (unsigned)index;
        if (!(ship->flags_ec & 0x10000) || index == view) {
            pose = RACE_SHIP_OMITTED;
            if (ship->view_mask & near_mask) {
                if (!(ship->view_mask & far_mask)) {
                    pose = RACE_SHIP_DISTANT;
                } else if (!(ship->flags & 0x10000)) {
                    pose = RACE_SHIP_FULL;
                    selected = race_ship_visual_index(race, ship, index);
                } else if (race_racers[index].f39c !=
                           (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_reverse) {
                    pose = RACE_SHIP_COCKPIT;
                }
            }
            if (pose == RACE_SHIP_FULL || pose == RACE_SHIP_DISTANT) {
                exterior = pose == RACE_SHIP_FULL ? race->models.slots[selected * 3].model : race->models.pulses[index];
                race_ship_exterior_pose(game, index, exterior, pose == RACE_SHIP_FULL);
            } else if (pose == RACE_SHIP_COCKPIT)
                race_ship_cockpit_pose(game, index, visit, i);
#ifndef SHIP_PSX
            /* The cockpit producer places the resident ship once itself,
             * then falls through to the placement shared by every entrant. */
            if (pose == RACE_SHIP_COCKPIT)
                ship_model_place(&game->view_gte, ship, race->models.slots[index * 3].model);
#endif
        }
        if (visit) {
            visit->grid[i].pose = pose;
            visit->grid[i].selected = selected;
            visit->grid[i].phase = race->models.phases[index];
        }
#ifdef SHIP_PSX
        /* Articulate first: preview brakes use the previous resident pose.
         * Finish with the origin LLV0 even if the exterior is the resident. */
        const ObjectHeader *resident = race->models.slots[index * 3].model;
        if (!exterior) {
            race_ship_basis(resident, ship);
        } else if (exterior != resident) {
            ship_matrix_copy((const MATRIX *)exterior->transform, (MATRIX *)resident->transform);
            resident->transform->transform_dirty = 1;
        }
        race_ship_origin(game, resident, ship);
#else
        ship_model_place(&game->view_gte, ship, race->models.slots[index * 3].model);
#endif
    }
    return (ShipEnginePair){first, second};
}

void ship_game_race_draw_ships(ShipGame *game, int32_t view, const ShipFleetVisit *visit)
{
    ShipRaceVisual *visual = game->race.visual;
    visual->fleet_slot ^= 1;
    ShipFleetFrame *fleet = &visual->fleet[visual->fleet_slot];
    for (unsigned i = 0; i < fleet->used; ++i) fleet->body[fleet->order[i]].count = 0;
    fleet->used = 0;
    fleet->player = race_racers[view].ship_index;
    for (unsigned i = 0; i < game->entry.entrant_count; ++i) {
        if (visit->grid[i].pose == RACE_SHIP_HIDDEN) continue;
        SHIP_EMIT(game, "ship", race_ship_draw(game, view, visit, i));
    }
    /* Retail leaves the last resident origin in the light matrix, V0
     * and MAC/IR for the shadow pass. Reproduce that register write on
     * the output GTE without placing a model or writing a trail again. */
    if (game->entry.entrant_count) {
        const unsigned last = game->race.grid_order[game->entry.entrant_count - 1];
        const Ship *ship = &race_ships[last];
        const ObjectHeader *resident = game->race.models.slots[last * 3].model;
        Gte *gte = game->host->renderer.gte;
        ship_gte_matrix(gte, 8, (const MATRIX *)resident->transform);
        ship_gte_vector(gte, 0, ship->origin.vx, ship->origin.vy, ship->origin.vz);
        gte_execute(gte, SHIP_GTE_LLV0);
    }
}

void ship_game_race_engine_sound(ShipGame *game, int32_t view, ShipEnginePair engines)
{
    ship_sound_engine_auxiliary(&game->sound, &game->spatial, &game->sound_geometry,
                                view != race_primary_racer_index, engines.first, engines.second,
                                race_countdown_state.halt, (ShipSoundPhase){0, 0});
}

/* 800f52dc's track/cheat shadow gate. */
void ship_game_race_view_shadows(const ShipGame *game, const ShipFleetVisit *visit)
{
    const ShipGameRace *race = &game->race;
    ShipShadowFrame *frame = &race->visual->shadow_frame[race->visual->fleet_slot];
    frame->count = 0;
    if (race->effects_update.debris_enabled || race_cheat_flags.boosted_handling) return;
    race->visual->effects.camera = race->visual->eye;
    race->visual->effects.dither = game->host->display.dither_enabled;
    const bool stepped = ship_scene_classic && !game->host->frame.classic_pal && game->presentation_steps > 1;
    const ShipShadowEffects shadows = {
        .circuit = &race->circuit.circuit,
        .racers = race_racers, .active = race_active_racer,
        .order = race->grid_order, .phase = race->models.phases,
        .spectator_mask = race->visual->director ? race->visual->watch_mask : NULL,
        .count = game->entry.entrant_count,
        .enabled = game->host->display.dither_bits, .phase_step = visit->phase_step,
        .classic_grid = stepped,
    };
    ship_shadow_publish(frame, &shadows, race_ships);
#ifdef SHIP_PSX
    if (psx_interpolate && psx_sampling) return;
#endif
    if (stepped) {
        ship_scene_classic_runs(game->host->renderer.ot, SCENE_CLASSIC_MIDDLE);
        ship_scene_classic_mark(game->host->renderer.ot);
    }
    ship_effect_shadows(&race->visual->effects, frame, shadows.circuit, race->visual->shadows,
                        game->host->frame.index);
    if (stepped) ship_scene_classic_mark(game->host->renderer.ot);
}
