/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_ops.h"
#include <stdint.h>

Section *ship_section_next(const Circuit *circuit, Section *section)
{
    /* Retail compares sections+count-1 < section+1 as addresses; in the
     * unwrapped range that is this width-independent index comparison. */
    const int64_t index = section - circuit->sections;
    return index + 1 > (int64_t)circuit->section_count - 1 ? circuit->sections : section + 1;
}
