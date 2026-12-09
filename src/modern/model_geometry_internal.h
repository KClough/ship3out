#ifndef SHIP_MODERN_MODEL_GEOMETRY_INTERNAL_H
#define SHIP_MODERN_MODEL_GEOMETRY_INTERNAL_H
#include <libgte.h>
#include "model_geometry.h"

/* Odd indices rotate components in the retail packed halfword table. Host
 * table entries have already been explicitly decoded by the model loader. */
static inline void ship_model_vertex(const VariableRecordList *list, int32_t index,
                                      SVECTOR *out)
{
    const VariableRecordTableEntry *point = &list->table[index];
    if (index & 1) {
        out->vx = point->component_1_or_tpage;
        out->vy = point->component_2_or_clut;
        out->vz = point->component_0_or_depth;
    } else {
        out->vx = point->component_0_or_depth;
        out->vy = point->component_1_or_tpage;
        out->vz = point->component_2_or_clut;
    }
}
#endif
