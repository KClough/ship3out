/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_ops.h"
#include "ship_control.h"

void ship_track_weapons_reset(Circuit *circuit, CallbackRecord weapons[30],
                               SceneNodeEntry entries[92], uint8_t *four_reserved,
                               uint8_t targeted[15])
{
    for (int32_t i = 0; i < circuit->section_count; ++i)
        ship_section_flatten(circuit, &circuit->sections[i]);
    ship_weapons_reset(weapons, entries, four_reserved, targeted);
}
