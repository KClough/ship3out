/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "scene_submit.h"

_Static_assert(sizeof(MATRIX) == 32, "scalar matrix layout");
_Static_assert(offsetof(TransformObject, cached_transform) == 32, "cached matrix offset");
_Static_assert(offsetof(TransformObject, transform_dirty) == 64, "dirty flag offset");

MATRIX *ship_scene_resolve_transform(Gte *gte, TransformObject *node)
{
    if (!node->parent) return (MATRIX *)node;
    MATRIX *out = (MATRIX *)node->cached_transform;
    if (node->transform_dirty) {
        const MATRIX *parent = ship_scene_resolve_transform(gte, node->parent);
        ship_gte_compose_transform(gte, parent, (const MATRIX *)node, out);
        node->transform_dirty = 0;
    }
    return out;
}
