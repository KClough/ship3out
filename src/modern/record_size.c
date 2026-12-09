/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

uint32_t ship_record_size(uint32_t tag)
{
    switch (tag & 0xffu) {
    case 1: case 3: return 12;
    case 5: return 20;
    case 6: return 28;
    case 2: case 4: case 7: return 24;
    case 8: return 36;
    default: return 0;
    }
}
