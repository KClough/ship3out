/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_geometry_internal.h"
#include "gte_state.h"
#include <libgte.h>

void ship_model_vertex_transform(VECTOR *out, const VariableRecordList *object,
                                  int32_t vertex, Gte *gte)
{
    SVECTOR local;
    ship_model_vertex(object, vertex, &local);
    Gte *previous = ship_psyz_gte_bind(gte);
    int flag;
    RotTrans(&local, out, &flag);
    ship_psyz_gte_bind(previous);
}
