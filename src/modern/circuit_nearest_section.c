/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
Section *ship_circuit_nearest_section(const ShipCircuitResources *resources,
    Gte *gte, const s32 position[3])
{
    u32 best_distance = 0x80000000u;
    Section *best = NULL;
    for (s32 i = 0; i < resources->circuit.section_count; ++i) {
        Section *section = &resources->circuit.sections[i];
        for (unsigned j = 0; j < 3; ++j)
            gte_write_data(gte, 9 + j, (s32)((u32)position[j] - (u32)section->pos[j]) >> 4);
        gte_execute(gte, 0x4a000028);
        u32 distance = gte_read_data(gte, 25) + gte_read_data(gte, 26) + gte_read_data(gte, 27);
        if (distance < best_distance) { best_distance = distance; best = section; }
    }
    return best;
}
