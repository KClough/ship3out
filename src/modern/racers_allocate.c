/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
#include "heap.h"
#include "transform_ops.h"
#include "ship_abort.h"
#include <string.h>

void ship_racers_allocate(ShipRacerRuntime *runtime, int32_t count)
{
    runtime->count = (uint16_t)count;
    if (runtime->count > runtime->capacity) abort();
    for (uint16_t i = 0; i < runtime->count; ++i) {
        Racer *racer = &runtime->racers[i];
        ship_racer_feedback_reset(&racer->feedback);
        racer->local_view_slot = 0;
        racer->participant_enabled = 0;
        racer->control_type = 1;
        racer->ship_index = (uint8_t)i;
        racer->camera = ship_heap_alloc_rear(ship_active_heap, sizeof *racer->camera);
        if (!racer->camera) abort();
        racer->recording.bits = NULL;
        racer->unknown_d4 = 0;
        racer->engine_trail_bank = NULL;
        TransformObject *object = ship_view_allocate();
        racer->camera->object = (ViewObject *)object;
        TransformObject *rotation = ship_view_allocate();
        racer->camera_transform = (ViewObject *)rotation;
        if (!object || !rotation) abort();
        ship_view_position(racer->camera->object, 0, 0, 0);
        ship_transform_camera_rotation(object, 0, 0, 0);
        ship_view_position(racer->camera_transform, 0, 0, 0);
        ship_transform_camera_rotation(rotation, 0, 0, 0);
        racer->camera->object->rotation = (MATRIX *)rotation;
        if (i == runtime->primary) {
            racer->remote.bits = ship_heap_alloc_rear(ship_active_heap, 0x3000);
            if (!racer->remote.bits) abort();
            memset(racer->remote.bits, 0, 0x3000);
        }
    }
    ship_racers_reset(runtime);
}
