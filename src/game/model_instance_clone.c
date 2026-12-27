/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "heap.h"
#include "ship_abort.h"
#include <string.h>
ObjectHeader *ship_model_instance_clone(const ObjectHeader *source)
{
#ifdef SHIP_PSX
    /* An instance and its transform have the same lifetime. */
    ObjectHeader *object = ship_heap_alloc_rear(ship_active_heap, sizeof *object + sizeof *object->transform);
    if (!object) abort();
    object->transform = (TransformObject *)(object + 1);
#else
    ObjectHeader *object = ship_heap_alloc_rear(ship_active_heap, sizeof *object);
    if (!object) abort();
    object->transform = ship_heap_alloc_rear(ship_active_heap, sizeof *object->transform);
    if (!object->transform) abort();
#endif
    object->list.vertex_count = source->list.vertex_count;
    object->list.table = source->list.table;
    object->list.count = source->list.count;
    object->list.records = source->list.records;
    memcpy(object->transform, source->transform, sizeof *object->transform);
    object->list.xz_radius = source->list.xz_radius;
    object->list.unknown_11 = source->list.unknown_11;
    object->next = NULL;
    memcpy(object->list.name, source->list.name, sizeof object->list.name);
    return object;
}
