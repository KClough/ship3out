#ifndef SHIP_MODERN_MODEL_WINDING_H
#define SHIP_MODERN_MODEL_WINDING_H
#include "object_header.h"
#include <stdbool.h>
#include "variable_record_ops.h"

static inline void ship_model_reverse_vertices(ObjectHeader *object)
{
    s16 *vertices = (s16 *)object->list.table;
    for (unsigned i = 0; i < (unsigned)object->list.vertex_count + 1; i += 2) {
        vertices[i * 3] = (s16)(0u - (u16)vertices[i * 3]);
        vertices[i * 3 + 4] = (s16)(0u - (u16)vertices[i * 3 + 4]);
    }
}
static inline void ship_model_reverse_primitive(u8 *record, bool event)
{
    switch (record[0]) {
    case 1: case 5: ship_winding_swap3(record + 4); break;
    case 3: case 7: ship_winding_swap4(record + 4); break;
    case 2: ship_winding_swap3(record + (event ? 4 : 16)); ship_winding_swap_uv3(record); break;
    case 4: ship_winding_swap4(record + 16); ship_winding_swap_uv4(record); break;
    case 6: ship_winding_swap3(record + 12); ship_winding_swap_colours3(record); ship_winding_swap_uv3(record); break;
    case 8: ship_winding_swap4(record + 16); ship_winding_swap_uv4(record); ship_winding_swap_colours4(record); break;
    }
}
#endif
