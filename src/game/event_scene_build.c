/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "event_scene.h"
#include "heap.h"
void ship_event_scene_build(ShipEventScene *scene, const ShipAnimationAssets *assets,
                             const ShipCircuitResources *circuit, ShipSoundSpatial *spatial,
                             Gte *gte, heap_blk *heap)
{
    ship_sound_spatial_reset(spatial);
    scene->source_count = 0;
    for (unsigned i = 0; i < 20; ++i) {
        scene->sources[i].script = NULL;
        scene->sources[i].value = 0;
    }
    scene->emitters.count = 0;
    scene->states = ship_heap_alloc_rear(heap, (uint32_t)((size_t)assets->count * sizeof *scene->states));
    for (int32_t i = 0; i < assets->count; ++i) {
        EventScript *script = &assets->scripts[i];
        const ObjectHeader *object = script->obj;
        const int32_t position[3] = {object->transform->local_tx,
                                    object->transform->local_ty,
                                    object->transform->local_tz};
        ShipEventRenderState *state = &scene->states[i];
        state->index = (int16_t)i;
        state->slot = -1;
        state->flags = ship_event_classify(script);
        Section *section = ship_circuit_nearest_section(circuit, gte, position);
        if (state->flags & 2) state->target.section = section;
        else {
            state->target.object = ship_circuit_nearest_object(circuit, position, section);
#ifndef SHIP_PSX
            state->owner_index = ship_circuit_object_index(circuit, state->target.object);
#endif
        }
        if (state->flags & 4) {
            int32_t value = ship_event_sound_slot(script);
            if (value != -1) {
                state->slot = scene->source_count;
                ScriptValue *source = &scene->sources[scene->source_count++];
                source->script = script;
                source->value = (uint8_t)value;
            }
        }
        if (state->flags & 8) ship_event_emitters_register(&scene->emitters, script);
    }
}
