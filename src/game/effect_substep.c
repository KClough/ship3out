/* Game-code notice: src/game/UPSTREAM_NOTICE. */
/* PAL 2X-8X: the effect pools' update (801382b4) as N steps of one PAL
 * update. ship_effect_update runs the retail update at 1X; these keep its
 * curves, only finer:
 * - particle and event velocities change by PAL's own integer update
 *   (v -= v >> 6, a -= a >> 1, b -= b >> 5, a += b >> 2) once per update,
 *   in the record's counting step; each step moves the record by its share
 *   of the update's displacement, so its path runs straight through PAL's
 *   points. The shifts' rounding (a small negative value loses 1 per
 *   update, a small positive one keeps) stays retail's;
 * - falling backdrop pieces take the step's share of the update's
 *   semi-implicit displacement (ship_motion_drift);
 * - linear rates (progress, size, scale, gravity, drift) split by
 *   ship_motion_delta;
 * - integer lifetimes (and the velocity updates above) count once per
 *   update, where PAL would first count them: a record the step's ships
 *   spawn counts in that step, as the PAL update spawns those before the
 *   effects; one spawned by weapons, kill zones or the views counts one
 *   update later, as PAL spawns those after the effects
 *   (ship_effect_update_births). The weather and backdrop pools respawn
 *   themselves and count at phase 0.
 * Per-update rules (section debris, lightning, spawn draws) stay at phase 0
 * or at the record's own step; the cosmetic random stream (80104aa0) is
 * drawn by step where a draw shapes a step's picture (sparkle, jitter). */
#include "effect_simulation.h"
#include "full_effects.h"
#include "weather_simulation.h"
#include "backdrop_simulation.h"
#include "backdrop_storage.h"
#include "asset.h"
#include "effects_internal.h"
#include <stdio.h>
#include <string.h>
#include "ship_abort.h"

static int32_t share(ShipMotionStep step, double change)
{
    return ship_motion_quantize(step, change);
}

/* A semi-implicit fall: the velocity takes its share of the update's
 * drive; *position its share of the update's displacement. */
static int32_t kick(ShipMotionStep step, int32_t v, int32_t drive, uint32_t *position)
{
    const int32_t after = v + ship_motion_delta(step, drive);
    *position += (uint32_t)share(step, ship_motion_drift(step, v, after) / (double)step.count);
    return after;
}

/* A birth byte holds the record's counting phase. DEFERRED skips the step
 * it was marked in: the record was spawned after its step's PAL counterpart
 * had run the effects. EXPIRED: see expire. */
enum { EXPIRED = 0x40, DEFERRED = 0x80 };

static void mark(uint16_t *seen, uint8_t *birth, uint16_t generation, uint8_t value)
{
    if (*seen == generation) return;
    *seen = generation;
    *birth = value;
}

static bool due(uint8_t *birth, ShipMotionStep step)
{
    if (*birth & DEFERRED) {
        *birth &= (uint8_t)~DEFERRED;
        return false;
    }
    return (*birth & SHIP_EFFECT_PHASE) == step.phase;
}

/* A record counts its update in its birth phase (by default the step it is
 * first seen in). */
static bool tick(uint16_t *seen, uint8_t *birth, uint16_t generation, ShipMotionStep step)
{
    mark(seen, birth, generation, (uint8_t)step.phase);
    return due(birth, step);
}

/* Steps since the record counted its last update, as a fraction of one. */
static double since(uint8_t birth, ShipMotionStep step)
{
    return (double)((step.phase + step.count - (birth & SHIP_EFFECT_PHASE)) % step.count) / step.count;
}

/* PAL expires a record in the update its progress reaches 4096. A step that
 * reaches it sooner holds it at 4095 (EXPIRED) until that update. */
static bool expire(uint32_t *progress, uint8_t *birth, bool counted)
{
    const bool over = *progress >= 4096 && *progress <= INT32_MAX;
    if (counted) {
        const bool expired = over || (*birth & EXPIRED);
        *birth &= (uint8_t)~EXPIRED;
        return expired;
    }
    if (over) {
        *progress = 4095;
        *birth |= EXPIRED;
    }
    return false;
}

static void particle_step(ShipParticleStorage *storage, ShipEffectBirths *births, ShipMotionStep step)
{
    for (unsigned i = 0; i < 31; ++i) {
        ParticleRecord *record = &storage->records[i].body;
        if (record->active == 0)
            continue;
        const bool counted = tick(&births->particle_seen[i], &births->particle[i], storage->lifetimes[i], step);
        if ((uint32_t)(record->id - 3) < 2) {
            if (counted && --record->kind == 0)
                record->active = 0;
        } else {
            record->progress += (uint32_t)ship_motion_delta(step, (int32_t)record->progress_rate);
            if (expire(&record->progress, &births->particle[i], counted))
                record->active = 0;
        }
        if (record->active == 0)
            continue;
        uint16_t *velocity = &record->velocity_x, *acceleration = &record->acceleration_x;
        uint32_t *position[3] = {&record->data0, &record->data1, &record->data2};
        for (unsigned a = 0; a < 3; ++a) {
            const uint16_t moving = (uint16_t)(velocity[a] + acceleration[a]);
            *position[a] += (uint32_t)ship_motion_delta(step, (int16_t)moving);
            if (!counted) continue;
            velocity[a] = (uint16_t)(moving - ((int16_t)moving >> 6));
            acceleration[a] = (uint16_t)(acceleration[a] - ((int16_t)acceleration[a] >> 1));
        }
        record->stack_arg0 += (uint32_t)ship_motion_delta(step, (int32_t)record->stack_arg1);
    }
}

static void event_step(ShipEventStorage *storage, uint32_t *random_state, ShipEffectBirths *births,
                       ShipMotionStep step)
{
    for (unsigned i = 0; i < storage->mask; ++i) {
        EventRec48 *record = &storage->records[i];
        if (record->active == 0)
            continue;
        /* A sparkle shows for the sample after the step that drew it. */
        if (record->id == 3)
            record->pad_2c = 0;
        const bool counted = tick(&births->event_seen[i], &births->event[i], storage->lifetimes[i], step);
        record->word_24 += (uint32_t)ship_motion_delta(step, (int32_t)record->stack_arg1);
        if (expire(&record->word_24, &births->event[i], counted)) {
            record->active = 0;
        } else {
            const bool decays = record->id != 0 && (uint8_t)(record->id - 4) < 2;
            for (unsigned a = 0; a < 3; ++a) {
                const int16_t b = (int16_t)record->h_b[a];
                const uint16_t moving = (uint16_t)(record->h_a[a] + (record->id != 0 ? b >> 2 : b));
                record->data[a] += (uint32_t)ship_motion_delta(step, (int16_t)moving);
                if (!counted) continue;
                record->h_a[a] = moving;
                if (decays)
                    record->h_b[a] = (uint16_t)(b - (b >> 5));
            }
        }
        if (record->id == 3 && !(ship_effect_random(random_state) & 7))
            record->pad_2c = 1;
    }
}

static void debris_step(Gte *g, ShipDebrisEffects *state, ShipEffectBirths *births, ShipMotionStep step)
{
    for (int32_t i = 0; i < state->debris.mask; ++i) {
        DebrisRecord *record = &state->debris.records[i];
        if (!record->lifecycle[0])
            continue;
        unsigned kind = record->lifecycle[2];
        if (kind != 0 && kind != 2)
            continue;
        const ShipPitSpark *spark = &births->pit[i];
        if (kind == 0 && spark->steps > 1) {
            /* Emitted after the effects pass. Replace it one PAL update
             * later, not at the next phase zero. A change of multiplier
             * maps its birth to the corresponding phase of the new clock. */
            const unsigned birth = spark->phase * step.count / spark->steps;
            if (step.phase == birth) {
                record->lifecycle[0] = record->lifecycle[1] = 0;
                continue;
            }
            const unsigned age = step.phase > birth ? step.phase - birth : step.count + step.phase - birth;
            const VECTOR *ship = &state->ships[spark->ship].pos;
            record->position[0] = (uint32_t)ship->vx + (uint32_t)spark->x;
            record->position[1] = (uint32_t)ship->vy + 200u +
                                  (uint32_t)(record->velocity[1] * (int32_t)age / (int32_t)step.count);
            record->position[2] = (uint32_t)ship->vz + (uint32_t)spark->z;
            continue;
        }
        const bool counted = tick(&births->debris_seen[i], &births->debris[i], state->debris.lifetimes[i], step);
        for (unsigned a = 0; a < 3; ++a)
            record->position[a] += ship_motion_delta(step, record->velocity[a]);
        if (counted && --record->lifecycle[1] == 0) {
            record->lifecycle[0] = 0;
        } else if (record->lifecycle[0] && kind == 2 &&
                   (uint32_t)record->fade_span_or_direction != (uint32_t)record->lifecycle[1]) {
            /* Fades from its first update on; until then it keeps the spawn's color, as PAL. */
            const double age = (double)((uint32_t)record->fade_span_or_direction - record->lifecycle[1]) +
                               since(births->debris[i], step);
            uint32_t color = ship_effect_fade(g, 0x00808080u, (int32_t)(age * 512));
            record->tail_rgb[0] = color;
            record->tail_rgb[1] = color >> 8;
            record->tail_rgb[2] = color >> 16;
            record->tail_color_high = color >> 24;
        }
    }
}

static void debris_camera_step(ShipEffectUpdate *state, const ViewObject *view)
{
    DebrisRing *ring = &state->debris->debris;
    ShipEffectBirths *births = &state->births;
    const ShipMotionStep step = state->step;
    const int32_t eye[3] = {view->x, view->y, view->z};
    /* Integrate displacement across one PAL exposure. Multiplying a
     * single integer substep by eight makes a slow pan pulse at each carry. */
    if (state->camera_changed || state->streak_steps != step.count) {
        for (unsigned p = 0; p < step.count; ++p)
            memcpy(state->streak_eye[p], eye, sizeof eye);
        state->streak_steps = step.count;
    }
    int32_t *past = state->streak_eye[step.phase];
    const int32_t x = (uint32_t)eye[0] - (uint32_t)past[0];
    const int32_t y = (uint32_t)eye[1] - (uint32_t)past[1];
    const int32_t z = (uint32_t)eye[2] - (uint32_t)past[2];
    memcpy(past, eye, sizeof eye);
    memcpy(state->previous, eye, sizeof eye);
    int32_t brightness = ((int32_t)((uint32_t)x * (uint32_t)x) >> 12) +
                         ((int32_t)((uint32_t)y * (uint32_t)y) >> 12) +
                         ((int32_t)((uint32_t)z * (uint32_t)z) >> 12);
    brightness = (brightness >> 3) + 32;
    if (brightness >= 256)
        brightness = 255;
    for (int32_t i = 0; i < ring->mask; ++i) {
        DebrisRecord *record = &ring->records[i];
        if (!record->lifecycle[0] || record->lifecycle[2] != 1)
            continue;
        const bool counted = tick(&births->debris_seen[i], &births->debris[i], ring->lifetimes[i], step);
        record->velocity[0] = x;
        record->velocity[1] = (uint32_t)y + 350u;
        record->velocity[2] = z;
        record->position[1] += ship_motion_delta(step, 350);
        record->tail_rgb[0] = brightness;
        record->tail_rgb[1] = brightness;
        record->tail_rgb[2] = brightness;
        if (counted && !--record->lifecycle[1])
            record->lifecycle[0] = 0;
    }
}

static void transform_direction(Gte *g, const VariableRecordList *model, const MATRIX *matrix,
                                const DebrisRecord *record, int32_t out[3])
{
    const VariableRecordTableEntry *direction = &model->table[record->fade_span_or_direction];
    const bool odd = record->fade_span_or_direction & 1;
    const int32_t x = (uint16_t)(odd ? direction->component_1_or_tpage : direction->component_0_or_depth);
    const int32_t y = (uint16_t)(odd ? direction->component_2_or_clut : direction->component_1_or_tpage);
    const int32_t z = (uint16_t)(odd ? direction->component_0_or_depth : direction->component_2_or_clut);
    ship_gte_vector(g, 0, x, y, z);
    for (unsigned i = 0; i < 5; ++i)
        gte_write_ctrl(g, 8 + i, ship_matrix_rotation_word(matrix, i));
    gte_execute(g, 0x4a4a6012);
    for (unsigned i = 0; i < 3; ++i)
        out[i] = (int16_t)gte_read_data(g, 9 + i);
}

/* Trails sit on their ship: every step re-reads its pose and jitters them;
 * only their lives count by update. */
static void trail_step(Gte *g, ShipDebrisEffects *state, ShipEffectBirths *births, ShipMotionStep step,
                       bool supplemental)
{
    bool started = false;
    int32_t offset[3] = {0};
    for (int32_t i = 0; i < state->trails.mask; ++i) {
        DebrisRecord *record = &state->trails.records[i * 2];
        if (!record->lifecycle[0] || record->lifecycle[2] != 3)
            continue;
        unsigned ship_index = record->head_rgb[0];
        if (ship_index >= 15 || !state->models[ship_index]) {
            fprintf(stderr, "8013bdec: unbacked trail model %u\n", ship_index);
            abort();
        }
        const bool counted = tick(&births->trail_seen[i], &births->trail[i], state->trails.lifetimes[i], step);
        ObjectHeader *model = state->models[ship_index];
        MATRIX rotation;
        ViewObject object;
        MATRIX *light = supplemental ? &rotation : (MATRIX *)(void *)model->transform;
        const Ship *ship = &state->ships[ship_index];
        /* Retail reuses the first owner's offset and writes the model. Extra
         * trails can belong to several distant wrecks in the same update. */
        if (supplemental || !started) {
            started = true;
            ship_effect_rotation(light, supplemental ? &object : (ViewObject *)(void *)model->transform,
                                 ship->angle[0], ship->angle[1], ship->angle[2]);
            offset[0] = ship->pos.vx;
            offset[1] = ship->pos.vy;
            offset[2] = ship->pos.vz;
        }
        transform_direction(g, &model->list, light, record, record->position);
        if (counted && --record->lifecycle[1] == 0)
            record->lifecycle[0] = 0;
        transform_direction(g, &model->list, light, record + 1, record[1].velocity);
        for (unsigned sample = 0; sample < 2; ++sample) {
            for (unsigned a = 0; a < 3; ++a) {
                gte_write_data(g, 9 + a, record->position[a]);
                gte_write_ctrl(g, 21 + a, record[1].velocity[a]);
            }
            gte_write_data(g, 8, sample ? 2731 : 1365);
            gte_execute(g, 0x4a980011);
            int32_t *out = sample ? record[1].position : record->velocity;
            for (unsigned a = 0; a < 3; ++a)
                out[a] = gte_read_data(g, 9 + a);
        }
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t random = ship_effect_random(state->random_state);
            record->velocity[a] += (random & 31) - 16;
        }
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t random = ship_effect_random(state->random_state);
            record[1].position[a] += (random & 31) - 16;
        }
        if (counted && --record[1].lifecycle[1] == 0)
            record[1].lifecycle[0] = 0;
        for (unsigned a = 0; a < 3; ++a)
            gte_write_data(g, 9 + a,
                           (uint32_t)record->position[a] - (uint32_t)record[1].velocity[a]);
        gte_execute(g, 0x4aa80428);
        int32_t distance = gte_read_data(g, 25) + gte_read_data(g, 26) + gte_read_data(g, 27);
        if (distance >= 3)
            record->lifecycle[0] = record[1].lifecycle[0] = 0;
        for (unsigned pair = 0; pair < 2; ++pair)
            for (unsigned a = 0; a < 3; ++a) {
                record[pair].position[a] = (uint32_t)record[pair].position[a] + (uint32_t)offset[a];
                record[pair].velocity[a] = (uint32_t)record[pair].velocity[a] + (uint32_t)offset[a];
            }
    }
}

static void weather_step(LaneTable *table, uint32_t *random_state, const ViewObject *view, ShipMotionStep step)
{
    for (int32_t lane = 0; lane < table->lane_count; ++lane) {
        for (unsigned row = 0; row < 30; ++row) {
            LaneSlot *slot = &table->slots[lane][row];
            int32_t x = (int32_t)((uint32_t)slot->section->pos[0] + (uint32_t)view->x);
            int32_t y = (int32_t)((uint32_t)slot->section->pos[1] + (uint32_t)view->y);
            int32_t z = (int32_t)((uint32_t)slot->section->pos[2] + (uint32_t)view->z);
            slot->in_view_range = (uint32_t)((x >> 14) + 1) < 2 &&
                                (uint32_t)((y >> 14) + 1) < 2 &&
                                (uint32_t)((z >> 14) + 1) < 2;
            if (!slot->in_view_range) continue;
            for (unsigned column = 0; column < 12; ++column) {
                uint8_t *point = slot->particles + column * 24;
                int32_t py = (int32_t)ship_asset_u32(point + 8);
                if (py < slot->height) {
                    ship_asset_put32(point + 4, ship_asset_u32(point + 4) + (uint32_t)ship_motion_delta(step, slot->scaled[0]));
                    ship_asset_put32(point + 8, (uint32_t)py + (uint32_t)ship_motion_delta(step, slot->scaled[1]));
                    ship_asset_put32(point + 12, ship_asset_u32(point + 12) + (uint32_t)ship_motion_delta(step, slot->scaled[2]));
                }
                if (step.phase) continue;
                uint16_t life = ship_asset_u16(point) - 1;
                ship_asset_put16(point, life);
                if (life == 0) ship_weather_point_respawn(table, random_state, (unsigned)lane, row, column);
            }
        }
    }
}

static int32_t fall(ShipMotionStep step, int32_t v, int32_t gravity, int32_t *position)
{
    uint32_t moved = (uint32_t)*position;
    const int32_t after = kick(step, v, gravity, &moved);
    *position = (int32_t)moved;
    return after;
}

static void backdrop_step(BackdropState *state, uint32_t *random_state, const ViewObject *camera,
                          ShipBackdropLifetimes *lifetimes, ShipMotionStep step)
{
    for (int32_t group = 0; group < state->group_count; ++group) {
        const VECTOR *origin = &state->groups[group].origin;
        int32_t x = (int32_t)((uint32_t)origin->vx + (uint32_t)camera->x);
        int32_t y = (int32_t)((uint32_t)origin->vy + (uint32_t)camera->y);
        int32_t z = (int32_t)((uint32_t)origin->vz + (uint32_t)camera->z);
        state->flags[group] = x >= INT16_MIN && x <= INT16_MAX &&
                              y >= INT16_MIN && y <= INT16_MAX &&
                              z >= INT16_MIN && z <= INT16_MAX;
        if (!state->flags[group]) continue;
        for (int32_t i = 0; i < state->sprite_count; ++i) {
            BackdropSprite *sprite = &state->sprites[group][i];
            sprite->vy = (int16_t)fall(step, sprite->vy, 6, &sprite->y);
            sprite->x += ship_motion_delta(step, sprite->vx);
            sprite->z += ship_motion_delta(step, sprite->vz);
            if (step.phase || --sprite->life) continue;
            if (lifetimes) ++lifetimes->sprites[group][i];
            ship_backdrop_sprite_respawn(state, random_state, group, (unsigned)i);
        }
        for (int32_t i = 0; i < state->object_count; ++i) {
            BackdropObject *object = &state->objects[group][i];
            const int32_t vy = object->vy;
            object->vy = fall(step, vy, 3, &object->p0.vy);
            int32_t p1 = object->p1.vy;
            fall(step, vy, 3, &p1);
            object->p1.vy = p1;
            const int32_t dx = ship_motion_delta(step, object->vx), dz = ship_motion_delta(step, object->vz);
            object->p0.vx += dx;
            object->p0.vz += dz;
            object->p1.vx += dx;
            object->p1.vz += dz;
            if (step.phase) continue;
            object->life = (int32_t)((uint32_t)object->life - 1u);
            object->fade = object->life < 16 ? object->life : 16;
            if (!object->life) {
                if (lifetimes) ++lifetimes->objects[group][i];
                ship_backdrop_object_respawn(state, random_state, group, (unsigned)i);
            }
        }
    }
}

/* 8011cdcc's record work, moved from the draw: the step (8011c598), its
 * countdowns and, for a drawing record, the second move by a. */
static void spawn_step(ShipSpawnEffects *spawns, uint32_t *random_state, ShipEffectBirths *births,
                       ShipMotionStep step)
{
    for (unsigned slot = 0; slot < 4; ++slot) {
        SpawnRecord *record = &spawns->records[slot];
        const uint8_t bit = (uint8_t)(1u << slot);
        if (record->life <= 0) {
            births->spawn_alive &= (uint8_t)~bit;
            continue;
        }
        if (!(births->spawn_alive & bit)) {
            births->spawn_alive |= bit;
            births->spawn[slot] = (uint8_t)step.phase;
        }
        const bool counted = due(&births->spawn[slot], step);
        int32_t *position[3] = {&record->x, &record->y, &record->z};
        int32_t *a[3] = {&record->a.vx, &record->a.vy, &record->a.vz};
        const int32_t b[3] = {record->b.vx, record->b.vy, record->b.vz};
        for (unsigned k = 0; k < 3; ++k) {
            *position[k] += ship_motion_delta(step, *a[k]);
            *a[k] += ship_motion_delta(step, b[k]);
        }
        if (record->enabled == 1) {
            record->scale += ship_motion_delta(step, record->decay);
            record->size += ship_motion_delta(step, record->random);
            record->angle += ship_motion_delta(step, record->drift);
            record->drift += ship_motion_delta(step, record->zero);
            if (record->scale < 0)
                record->scale = 0;
            if (record->size < 0)
                record->size = 0;
            if (record->size > 4096)
                record->size = 4096;
        }
        if (record->enabled == 2) {
            if (record->state <= 0 && record->kind == 0) {
                record->scale += ship_motion_delta(step, record->decay);
                if (record->scale < 0)
                    record->scale = 0;
            }
            if (counted && ship_effect_random(random_state) % 5 == 1)
                for (unsigned draw = 0; draw < 4; ++draw)
                    ship_effect_random(random_state);
        }
        if (record->enabled == 0) {
            record->size += ship_motion_delta(step, record->random);
            if (record->size < 0)
                record->size = 0;
        }
        if (counted) {
            if (record->kind > 0)
                --record->kind;
            if (record->kind == 0 && --record->state <= 0) {
                --record->initial_duration;
                if (record->initial_duration == 0) {
                    record->initial_duration = record->duration;
                    --record->life;
                }
            }
        }
        if (record->kind == 0)
            for (unsigned k = 0; k < 3; ++k)
                *position[k] += ship_motion_delta(step, *a[k]);
    }
}

void ship_effect_update_births(ShipEffectUpdate *state, unsigned phase, bool deferred)
{
    const uint8_t value = (uint8_t)(phase | (deferred ? DEFERRED : 0));
    ShipEffectBirths *births = &state->births;
    const ShipEventStorage *events = state->events;
    for (unsigned i = 0; i < events->mask; ++i)
        if (events->records[i].active)
            mark(&births->event_seen[i], &births->event[i], events->lifetimes[i], value);
    const ShipParticleStorage *particles = state->particles;
    for (unsigned i = 0; i < 31; ++i)
        if (particles->records[i].body.active)
            mark(&births->particle_seen[i], &births->particle[i], particles->lifetimes[i], value);
    const DebrisRing *debris = &state->debris->debris;
    for (int32_t i = 0; i < debris->mask; ++i)
        if (debris->records[i].lifecycle[0])
            mark(&births->debris_seen[i], &births->debris[i], debris->lifetimes[i], value);
    const DebrisTrailRing *trails = &state->debris->trails;
    for (int32_t i = 0; state->debris->trails_enabled && i < trails->mask; ++i)
        if (trails->records[i * 2].lifecycle[0] && trails->records[i * 2].lifecycle[2] == 3)
            mark(&births->trail_seen[i], &births->trail[i], trails->lifetimes[i], value);
    for (unsigned slot = 0; slot < 4; ++slot) {
        const uint8_t bit = (uint8_t)(1u << slot);
        if (state->spawns->records[slot].life <= 0 || (births->spawn_alive & bit)) continue;
        births->spawn_alive |= bit;
        births->spawn[slot] = value;
    }
}

void ship_effect_update_step(ShipEffects *effects, ShipEffectUpdate *state)
{
    const ShipMotionStep step = state->step;
    ShipEffectBirths *births = &state->births;
    uint32_t *random_state = state->debris->random_state;
    if (!state->suppressed) {
        Gte *gte = effects->renderer->gte;
        gte_write_ctrl(gte, 21, 0);
        gte_write_ctrl(gte, 22, 0);
        gte_write_ctrl(gte, 23, 0);
        const ViewObject *view = effects->camera->object;
        if (state->mode == 4)
            weather_step(state->weather, random_state, view, step);
        else if (state->mode == 6)
            backdrop_step(state->backdrop, random_state, view, state->backdrop_lifetimes, step);
        if (state->debris_enabled) {
            debris_camera_step(state, view);
            if (!step.phase) {
                ship_effect_section_debris(&state->debris->debris, random_state,
                                           effects->camera->section, state->primary->flags,
                                           view->y, &state->progress);
                if (state->mode == 7) {
                    bool forced = (uint32_t)(uint16_t)state->viewed->section->route - 216u < 2 &&
                                  state->race_state == 2;
                    if (!state->lightning_remaining &&
                        (forced || (ship_effect_random(random_state) & 4095) == 4)) {
                        state->lightning = 1;
                        state->lightning_remaining = 30;
                    } else if (state->lightning_remaining > 0) {
                        state->lightning = (ship_effect_random(random_state) & 7) < 2;
                    } else {
                        state->lightning = 0;
                    }
                    if (state->lightning_remaining > 0)
                        --state->lightning_remaining;
                }
            }
        }
    }
    debris_step(effects->renderer->gte, state->debris, births, step);
    if (state->debris->trails_enabled)
        trail_step(effects->renderer->gte, state->debris, births, step, false);
    event_step(state->events, random_state, births, step);
    particle_step(state->particles, births, step);
    spawn_step(state->spawns, random_state, births, step);
}

void ship_full_effects_init(ShipFullEffects *full, const ShipDebrisEffects *native, uint32_t seed)
{
    memset(full, 0, sizeof *full);
    full->random = seed;
    full->particles.records = full->puffs;
    full->events.mask = SHIP_EVENT_CAPACITY - 1;
    ShipDebrisEffects *d = &full->debris;
    d->random_state = &full->random;
    d->debris.mask = SCENE_DEBRIS_COUNT - 1;
    d->debris.records = full->sparks;
    d->debris.walls = d->walls;
    d->trails.mask = SCENE_DEBRIS_TRAILS - 1;
    d->trails.records = full->trails;
    d->trails_enabled = native->trails_enabled;
    d->models = native->models;
    d->ships = native->ships;
}

void ship_full_effects_update(ShipFullEffects *full, ShipMotionStep step)
{
    ShipEffectBirths *births = &full->update.births;
    if (!step.count) step.count = 1;
    const unsigned previous = full->update.step.count;
    if (previous && previous != step.count) {
        /* Only contacts can be born on arbitrary phases. Pit sparks carry
         * their original clock in ShipPitSpark and remap it in debris_step. */
        for (unsigned i = 0; i < SCENE_DEBRIS_COUNT; ++i)
            births->debris[i] = births->debris[i] * step.count / previous;
    }
    full->update.step = step;
    if (step.phase == 1) {
        /* Scenery births in the view tail belong to phase zero, even
         * though they first move in phase one. No private weapon spawns. */
        for (unsigned i = 0; i < full->events.mask; ++i)
            if (full->events.records[i].active)
                mark(&births->event_seen[i], &births->event[i], full->events.lifetimes[i], 0);
        for (unsigned i = 0; i < SCENE_PARTICLE_COUNT; ++i)
            if (full->puffs[i].body.active)
                mark(&births->particle_seen[i], &births->particle[i], full->particles.lifetimes[i], 0);
    }
    Gte g;
    gte_reset(&g);
    debris_step(&g, &full->debris, births, step);
    if (full->debris.trails_enabled)
        trail_step(&g, &full->debris, births, step, true);
    event_step(&full->events, &full->random, births, step);
    particle_step(&full->particles, births, step);
}
