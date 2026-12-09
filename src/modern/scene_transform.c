/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "scene_submit.h"
#include <string.h>

_Static_assert(sizeof(MATRIX) == 32, "scalar matrix layout");
_Static_assert(offsetof(TransformObject, cached_transform) == 32, "cached matrix offset");
_Static_assert(offsetof(TransformObject, transform_dirty) == 64, "dirty flag offset");

MATRIX *ship_scene_resolve_transform(Gte *gte, TransformObject *node)
{
    if (!node->parent) return (MATRIX *)node;
    MATRIX *out = (MATRIX *)node->cached_transform;
    if (node->transform_dirty) {
        MATRIX *parent = ship_scene_resolve_transform(gte, node->parent);
        const s32 position[3] = {node->local_tx, node->local_ty, node->local_tz};
        for (unsigned row = 0; row < 3; ++row) {
            u32 sum = 0;
            for (unsigned col = 0; col < 3; ++col)
                sum += (u32)position[col] * (u32)(s32)parent->m[row][col];
            out->t[row] = (u32)parent->t[row] + ((s32)sum >> 12);
        }
        ship_gte_matrix(gte, 8, parent);
        const MATRIX *local = (const MATRIX *)node;
        for (unsigned col = 0; col < 3; ++col) {
            ship_gte_load_column(gte, local, col);
            gte_execute(gte, SHIP_GTE_LLIR);
            ship_gte_store_column(gte, out, col);
        }
        node->transform_dirty = 0;
    }
    return out;
}
