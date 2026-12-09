/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_selection.h"

bool ship_track_alternate(int32_t id)
{
    return id == 16 || id == 19 || id == 22;
}
