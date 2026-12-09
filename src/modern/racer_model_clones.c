/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "ship_abort.h"

void ship_racer_model_clones(SceneNodeEntry entries[92], TransformObject *parent,
                             const uint8_t ship_by_slot[16], uint8_t count, const Ship ships[15])
{
    if (count > 16)
        abort(); /* past the sixteen grid slots */
    for (unsigned slot = 0; slot < count; ++slot) {
        const uint8_t ship = ship_by_slot[slot];
        if (ship >= 15)
            abort(); /* past the fifteen ships */
        if (ships[ship].cls >= 8)
            abort(); /* past the eight class models */
        ObjectHeader *model = ship_model_instance_clone(entries[45 + ships[ship].cls].node);
        entries[53 + ship].node = model;
        model->transform->parent = parent;
        entries[53 + ship].reserved = 0;
        model = ship_model_instance_clone(entries[68 + ships[ship].cls].node);
        entries[76 + ship].node = model;
        model->transform->parent = parent;
        entries[76 + ship].reserved = 0;
    }
}
