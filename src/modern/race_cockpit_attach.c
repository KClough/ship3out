/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_models.h"
ObjectHeader *ship_race_cockpit_attach(ObjectHeader *source, TransformObject *parent,
                                      int32_t split)
{
    if (split) return NULL;
    source->transform->parent = parent;
    return source;
}
