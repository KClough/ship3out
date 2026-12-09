/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_lifecycle.h"
#include "event_data.h"
#include "bios_libc.h"
#include "transform_ops.h"
#include "variable_record_ops.h"


void ship_animations_restore(ShipAnimationAssets *assets, ShipSoundSpatial *spatial,
                              ShipSoundGeometry *geometry, const ScriptValue *sources,
                              int16_t source_count, const uint8_t *configuration)
{
    if (event_updates_active != 0) {
        for (int32_t i = 0; i < assets->count; ++i) {
            EventScript *script = &assets->scripts[i];
            const ShipAnimationCopy *copy = &assets->copies[i];
            /* Retail reads a live serialized prefix, not the original object's
             * cached length: saved state0 can become script24. Widen only
             * pointer fields actually covered by that prefix (ANIM may make
             * it shorter than the object header). All event objects share
             * this header/optional embedded-transform layout. */
            size_t wire=(uint32_t)copy->state->last[0],bytes=wire;
            const size_t pointer_delta=sizeof(void *)-4;
            for(size_t boundary=28;boundary<=40;boundary+=4)
                if(wire>=boundary)bytes+=pointer_delta;
            size_t embedded_delta=copy->native_bytes-copy->wire_bytes-(sizeof(ObjectHeader)-40);
            /* TransformObject's sole pointer also gains alignment padding
             * before it on wide-pointer hosts, all covered once that field is. */
            if(wire>=112)bytes+=embedded_delta;
            ship_bios_memcpy(script->obj, copy->state->obj, bytes);
            ship_matrix_copy(&copy->state->matrix[0], &script->matrix[0]);
            ship_matrix_copy(&copy->state->matrix[1], &script->matrix[1]);
            ship_matrix_copy(&copy->state->base, &script->base);
            ObjectHeader *object = script->obj;
            ship_matrix_copy(&script->base, (MATRIX *)object->transform);
            if (script->flags & 1)
                ship_object_recolour(&object->list, animation_recolour_palette_one);
            for (unsigned channel = 0; channel < 6; ++channel) {
                if (script->active[channel] != 0) {
                    script->pos[channel] = 0;
                    script->last[channel] = script->flags & 1 ? 0xcf8 : 0;
                    script->counter[channel] = 0;
                }
            }
        }
        assets->pending = 0;
    }
    ship_sound_sources_register(spatial, geometry, sources, source_count, configuration);
}
