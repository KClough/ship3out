/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "model_geometry.h"
void ship_model_origin(const VariableRecordList *list, uint8_t mask, SVECTOR *out)
{
    SVECTOR vertices[4], center = {0, 0, 0, 0};
    ship_model_vertices(list, mask, vertices, &center);
    out->vx = center.vx; out->vy = center.vy; out->vz = center.vz;
}
