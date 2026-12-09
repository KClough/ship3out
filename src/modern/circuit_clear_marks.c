/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_ops.h"

void ship_circuit_clear_marks(Circuit *circuit)
{
    for (int32_t i = 0; i < circuit->section_count; ++i)
        circuit->sections[i].wave_mark = 0;
}
