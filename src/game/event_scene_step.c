/* Native 800ef038. Game-code notice: src/game/UPSTREAM_NOTICE.
 * Only the two source colour-code bytes intentionally depart from retail's
 * unwritten stack inputs: G defines them as zero, by explicit approval. */
#include "event_scene.h"
#include "full_effects.h"
#include "game_renderer_internal.h"
#include "event_core.h"
#include "event_data.h"
#include "event_retarget.h"

#include <string.h>

/* PAL 2X-8X (to be validated), not retail. A script slot whose frames only
 * ever step to the adjacent texture, both up and down, is a brightness
 * ladder (Porto Kora's bridge X); R fades each of its frames into the next
 * across the frame's whole hold. Other frame swaps (countdown boards,
 * screens) stay instant. */
enum { RAMP_SCRIPTS = 256 };
/* A slot's current frame: set at `start`, shown for `total` visits (0: no
 * fade), then replaced by retargeting next[0] to next[1]. */
typedef struct { int32_t start; uint32_t next[2]; uint8_t pending, total; } RampSlot;
static RampSlot ramp_slots[RAMP_SCRIPTS][6];
/* The next frames' records, until this view's model queue flushes. */
static uint8_t ramp_pool[32768];
static size_t ramp_used;

static bool ramp_breathes(const EventScript *script, unsigned i)
{
    uint32_t rec[4];
    bool up = false, down = false;
    int16_t pos = 0;
    for (unsigned k = 0; k < 64; ++k) {
        const uint32_t op = ship_event_operation(script->stream[i], pos, rec) - 1;
        if (op == 8 || op == 9) {
            const int32_t step = (int32_t)(int16_t)rec[1] - (int16_t)rec[0];
            if (step != 1 && step != -1) return false;
            up |= step > 0;
            down |= step < 0;
        } else if (op > 1 && op != 6 && op != 7 && op != 11) {
            break;
        }
        pos = (int16_t)(pos + event_opcode_strides[op + 1]);
    }
    return up && down;
}

/* The retarget slot i makes after the frame it just set, and how many
 * visits that frame shows. Follows the dispatcher through rewinds and timed
 * waits; 0 if anything else comes first. */
static unsigned ramp_next(const EventScript *script, unsigned i, int32_t step, uint32_t next[2])
{
    uint32_t rec[4], peek[4];
    const uint32_t op = ship_event_operation(script->stream[i], script->pos[i], rec) - 1;
    if (op != 8 && op != 9) return 0;
    int16_t pos = (int16_t)(script->pos[i] + event_opcode_strides[op + 1]);
    uint32_t then = ship_event_operation(script->stream[i], pos, peek) - 1;
    /* Visits after the one that advances past the frame; `reset` is the
     * last that restarted the slot's timer. Op 9 rewinds on op 5 at once. */
    unsigned visit = 0, reset = 0;
    bool same_visit = op == 9 && then == 5;
    for (unsigned k = 0; k < 8; ++k, same_visit = false) {
        if (!same_visit) ++visit;
        if (then == 8 || then == 9) {
            const int32_t hold = (int32_t)(rec[2] - (op == 9 ? 40u : 0u));
            const int32_t first = (int32_t)((uint32_t)event_script_timer - (uint32_t)script->last[i]);
            next[0] = peek[0];
            next[1] = peek[1];
            return (unsigned)(hold > first ? (hold - first + step - 1) / step : 0) + visit;
        }
        if (then == 4 || then == 5) {
            pos = ship_event_operation(script->stream[i], 0, peek) == 1 ? (int16_t)event_opcode_strides[1] : 0;
        } else if (then <= 1 && peek[0] == 0) {
            /* Fires on the first visit whose elapsed time exceeds the wait. */
            const int32_t wait = peek[1] == 500 && script->flags == 1 ? 200 : (int32_t)peek[1];
            const unsigned fire = reset + (wait < 0 ? 1u : (unsigned)(wait / step) + 1);
            if (fire > visit) visit = fire;
            reset = visit;
            pos = (int16_t)(pos + event_opcode_strides[1]);
        } else {
            return 0;
        }
        then = ship_event_operation(script->stream[i], pos, peek) - 1;
    }
    return 0;
}

/* A frame starts at the visit that sets pending; it still shows in the
 * visit that advances past it. */
static void ramp_track(const EventScript *script, unsigned index, int32_t step)
{
    if (index >= RAMP_SCRIPTS) return;
    for (unsigned i = 0; i < 6; ++i) {
        RampSlot *slot = &ramp_slots[index][i];
        if (script->active[i] && script->pending[i] == 1 && slot->pending != 1) {
            slot->start = event_script_timer;
            const unsigned total = step > 0 && ramp_breathes(script, i) ? ramp_next(script, i, step, slot->next) : 0;
            slot->total = (uint8_t)(total < 256 ? total : 0);
        }
        slot->pending = script->pending[i];
    }
}

/* The first fading slot's next frame, as retargeted scratch records. */
static bool ramp_later(const EventScript *script, unsigned index, const ShipEventFrame *frame,
                       ShipModelLater *later)
{
    const int32_t step = frame->timer_step;
    if (index >= RAMP_SCRIPTS || step <= 0) return false;
    for (unsigned i = 0; i < 6; ++i) {
        const RampSlot *slot = &ramp_slots[index][i];
        const unsigned done = (unsigned)((uint32_t)event_script_timer - (uint32_t)slot->start) / (unsigned)step;
        if (!script->active[i] || done >= slot->total) continue;
        const ObjectHeader *object = script->obj;
        const uint8_t *records = (const uint8_t *)object->list.records;
        static const uint8_t strides[9] = {0, 12, 24, 12, 24, 20, 28, 24, 36};
        size_t bytes = 0;
        for (int32_t r = 0; r < object->list.count; ++r) {
            const uint8_t kind = records[bytes];
            if (!kind || kind > 8) return false;
            bytes += strides[kind];
        }
        if (bytes > sizeof ramp_pool - ramp_used) return false;
        uint8_t *copy = ramp_pool + ramp_used;
        ramp_used += bytes;
        memcpy(copy, records, bytes);
        VariableRecordList list = object->list;
        list.records = (VariableRecord *)(void *)copy;
        ship_event_retarget(&list, frame->dispatch->textures, frame->dispatch->texture_base,
                            (int16_t)slot->next[0], (int16_t)slot->next[1]);
        *later = (ShipModelLater){ .fade = copy, .done = (uint8_t)done, .total = slot->total };
        return true;
    }
    return false;
}

/* Consume the pose before the next script can change it or flush the
 * 64-model queue. An emitter's visibility is not a draw result. */
static void event_model(const ShipEventFrame *frame, const EventScript *script,
                        unsigned i, bool visible)
{
    ramp_track(script, i, frame->timer_step);
    if (!frame->models) return;
    ObjectHeader *object = script->obj;
    const TransformObject *transform = object->transform;
    const bool record = ship_scene_on &&
        ship_scene_in_range(transform->local_tx, transform->local_ty, transform->local_tz);
    const uint32_t owner = SCENE_OWNER_ANIMATION + i;
    ShipModelLater later;
    const bool fades = record && ramp_later(script, i, frame, &later);
    if (visible) {
        ship_model_queue_push(frame->game, frame->models, object, 2, 0, record ? owner : 0);
        if (fades) ship_model_queue_later(frame->models, &later);
    } else if (record && (!ship_scene_classic || ship_scene_classic_full)) {
        const MATRIX *pose = (const MATRIX *)transform;
        SceneInstance instance = { .owner = owner, .mode = SCENE_MODEL_ORIENTED,
            .translation = { pose->t[0], pose->t[1], pose->t[2] } };
        for (unsigned k = 0; k < 9; k++) instance.rotation[k] = pose->m[k / 3][k % 3];
        if (ship_scene_classic_full) ship_game_classic_detail(&object->list, &instance, NULL, 20);
        else ship_game_model_detail(&object->list, &instance, NULL, fades ? &later : NULL);
    }
}

ShipEventResult ship_event_scene_advance(ShipEventScene *scene,
                                         const ShipAnimationAssets *assets,
                                         const ShipEventFrame *frame,
                                         ShipEventModelVisitor visit)
{
    if (scene->states == NULL || assets->count <= 0) {
        return SHIP_EVENT_OK;
    }
    for (int32_t i = 0; i < assets->count; ++i) {
        EventScript *script = &assets->scripts[i];
        ShipEventResult result = ship_event_dispatch(frame->dispatch, script);
        if (result != SHIP_EVENT_OK)
            return result;
        ObjectHeader *object = script->obj;
        ShipEventRenderState *state = &scene->states[i];
        if (state->flags & 2) {
            VECTOR position = {.vx = object->transform->local_tx,
                               .vy = object->transform->local_ty,
                               .vz = object->transform->local_tz};
            if ((state->flags & 4) && state->slot != -1) {
                VECTOR *source = &frame->sound_geometry->positions[state->slot + 12];
                source->vx = position.vx;
                source->vy = position.vy;
                source->vz = position.vz;
            }
            state->target.section = ship_effect_walk_section(state->target.section,
                                                             position, frame->walk_mode);
        }
        uint32_t expected, actual;
        if (state->flags & 2) {
            expected = frame->frame | (frame->mode == 1 ? 1u : 2u);
            actual = state->target.section->visibility_stamp & ~(frame->mode == 1 ? 2u : 1u);
        } else {
            expected = frame->frame | (frame->mode == 1 ? 0u : 1u);
            actual = ship_track_object_stamp(state->target.object);
        }
        const bool visible = actual == expected;
        if (visit) visit(frame, script, (unsigned)i, visible);
        ShipFullEffects *full = frame->full;
        if (!visible && (!full || !frame->last_view)) continue;
        for (int32_t j = 0; j < scene->emitters.count; ++j) {
            const ShipEventEmitter *emitter = &scene->emitters.entries[j];
            if (emitter->script != script)
                continue;
            /* A native visit owns even a failed smoke roll or exhausted pool.
             * Keep both native visits in split; fill only a shared miss. */
            const uint16_t bit = (uint16_t)(1u << j);
            if (visible) {
                if (full) full->seen_emitters |= bit;
            } else if (full->seen_emitters & bit) {
                continue;
            }
            uint32_t *random = visible ? frame->random_state : &full->random;
            if ((emitter->kind == 1 || emitter->kind == 3) && frame->dispatch->track_kind == 3) {
                /* setup[5]; the retail outer gate makes its other-kind branch dead. */
                VECTOR origin = {
                    .vx = (int32_t)((uint32_t)object->transform->local_tx + emitter->offset[0]),
                    .vy = (int32_t)((uint32_t)object->transform->local_ty + emitter->offset[1]),
                    .vz = (int32_t)((uint32_t)object->transform->local_tz + emitter->offset[2])};
                if ((ship_effect_random(random) & 7) == 0) {
                    VECTOR zero = {0};
                    VECTOR velocity;
                    velocity.vx = (int32_t)(ship_effect_random(random) & 63) - 32;
                    velocity.vy = -(int32_t)(ship_effect_random(random) & 127) - 128;
                    velocity.vz = (int32_t)(ship_effect_random(random) & 63) - 32;
                    uint32_t color = (ship_effect_random(random) & 31) + 64;
                    color |= ((ship_effect_random(random) & 31) + 64) << 8;
                    color |= ((ship_effect_random(random) & 31) + 64) << 16;
                    int32_t life = (int32_t)(ship_effect_random(random) & 127) + 189;
                    int32_t spin = (int32_t)(ship_effect_random(random) & 31) - 16;
                    ship_effect_particle_spawn(visible ? frame->particles : &full->particles, random, 2,
                        &origin, &velocity, &zero, color, 127, (uint32_t)life, 16,
                        (uint32_t)spin, NULL);
                }
            }
            if (emitter->kind == 2) {
                VECTOR origin = {.vx = object->transform->local_tx,
                                 .vy = object->transform->local_ty,
                                 .vz = object->transform->local_tz};
                for (unsigned k = 0; k < 3; ++k) {
                    VECTOR zero = {0};
                    VECTOR velocity;
                    velocity.vx = (int32_t)(ship_effect_random(random) & 15) - 7;
                    velocity.vy = (int32_t)(ship_effect_random(random) & 63) + 32;
                    velocity.vz = (int32_t)(ship_effect_random(random) & 15) - 7;
                    VECTOR jitter = {.vx = (int32_t)((uint32_t)origin.vx +
                        (ship_effect_random(random) & 127) - 63), .vy = origin.vy};
                    jitter.vz = (int32_t)((uint32_t)origin.vz +
                        (ship_effect_random(random) & 127) - 63);
                    uint32_t color = ((ship_effect_random(random) & 63) + 32) >> 2;
                    color |= (((ship_effect_random(random) & 63) + 48) >> 2) << 8;
                    color |= 32u << 16;
                    uint8_t size = (uint8_t)((ship_effect_random(random) & 1) + 1);
                    size += (uint8_t)(ship_effect_random(random) & 1);
                    ship_effect_event_spawn(visible ? frame->events : &full->events, 0,
                                             &jitter, &velocity, &zero, color, 63, size);
                }
            }
        }
    }
    return SHIP_EVENT_OK;
}

ShipEventResult ship_event_scene_step(ShipEventScene *scene,
                                      const ShipAnimationAssets *assets,
                                      const ShipEventFrame *frame)
{
    ramp_used = 0;
    return ship_event_scene_advance(scene, assets, frame, event_model);
}
