/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_geometry_internal.h"
#include "ship_abort.h"
#include "gte_math.h"
uint32_t ship_model_bounds(const ObjectHeader *object, uint8_t mask,
                           VECTOR *position, unsigned vertex, Gte *gte)
{
    if (vertex > 3) abort();
    static const uint8_t strides[9] = {0,12,24,12,24,20,28,24,36};
    const uint8_t *record = (const uint8_t *)object->list.records;
    SVECTOR points[2];
    unsigned matches = 0;
    for (int32_t i = 0; i < object->list.count; ++i) {
        if (record[0] < 1 || record[0] > 8) abort();
        if (record[1] & mask) {
            ++matches;
            if (matches == 1 || matches == 5)
                ship_model_vertex(&object->list, record[16 + vertex], &points[matches != 1]);
        }
        record += strides[record[0]];
    }
    if (matches < 5) abort();
    int32_t dx = ((int32_t)points[0].vx - points[1].vx) >> 1;
    int32_t dy = ((int32_t)points[0].vy - points[1].vy) >> 1;
    int32_t dz = ((int32_t)points[0].vz - points[1].vz) >> 1;
    position->vx = (int32_t)((uint32_t)((int32_t)points[1].vx + dx) + (uint32_t)object->transform->local_tx);
    position->vy = (int32_t)((uint32_t)((int32_t)points[1].vy + dy) + (uint32_t)object->transform->local_ty);
    position->vz = (int32_t)((uint32_t)((int32_t)points[1].vz + dz) + (uint32_t)object->transform->local_tz);
    uint32_t square = (uint32_t)dx * (uint32_t)dx + (uint32_t)dy * (uint32_t)dy + (uint32_t)dz * (uint32_t)dz;
    return ship_square_root0(gte, (int32_t)square);
}
