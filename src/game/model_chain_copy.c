/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "heap.h"
#include "ship_abort.h"
#include <string.h>

#include <stdbool.h>
/* 801316a0 accepts the full resident primitive dialect, unlike the draw
 * helper's deliberately zero-stride unsupported kinds. */
static size_t copy_chain(const ObjectHeader *source, uint8_t *destination)
{
    static const uint8_t strides[24] = {
        0,12,24,12,24,20,28,24,36,0,14,14,14,26,18,30,26,38,34,50,56,14,28,40};
    size_t used = 0;
    ObjectHeader *previous = NULL;
    for (const ObjectHeader *from = source; from; from = from->next) {
        const uint8_t *records = (const uint8_t *)from->list.records;
        size_t primitive_bytes = 0;
        for (int32_t i = 0; i < from->list.count; ++i) {
            uint8_t kind = records[primitive_bytes];
            if (kind >= sizeof strides || !strides[kind]) abort();
            primitive_bytes += strides[kind];
        }
#ifdef SHIP_PSX
        /* Race previews only remap the root palette. Share all vertices
         * and the untouched brake records with the resident class model. */
        const size_t table_bytes = 0;
        const bool private_records = from == source;
        if (!private_records) primitive_bytes = 0;
#else
        const bool private_records = true;
        const size_t table_bytes = ((from->list.vertex_count + 2u) & ~1u) *
                                   sizeof(VariableRecordTableEntry);
#endif
        const size_t padding = (0u - used) & (_Alignof(ObjectHeader) - 1u);
        const size_t bytes = sizeof(ObjectHeader) + sizeof(TransformObject) +
                             table_bytes + primitive_bytes;
        if (used > UINT32_MAX - padding || bytes > UINT32_MAX - used - padding) abort();
        used += padding;
        if (destination) {
            ObjectHeader *object = (ObjectHeader *)(destination + used);
            memcpy(object, from, sizeof *object);
            object->transform = (TransformObject *)(object + 1);
            memcpy(object->transform, from->transform, sizeof *object->transform);
            uint8_t *payload = (uint8_t *)(object->transform + 1);
#ifndef SHIP_PSX
            object->list.table = memcpy(payload, from->list.table, table_bytes);
#endif
            if (private_records)
                object->list.records = memcpy(payload + table_bytes, from->list.records, primitive_bytes);
            object->next = NULL;
            if (previous) previous->next = object;
            previous = object;
        }
        used += bytes;
    }
    return used;
}

ObjectHeader *ship_model_chain_copy(heap_blk *heap, const ObjectHeader *source)
{
    if (!source) return NULL;
    size_t bytes = copy_chain(source, NULL);
    void *destination = ship_heap_alloc_rear(heap, (uint32_t)bytes);
    if (!destination) abort();
    copy_chain(source, destination);
    return destination;
}
