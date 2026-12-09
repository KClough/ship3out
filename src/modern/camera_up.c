/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
#include <libgte.h>
void ship_camera_up(int32_t out[3], const Ship *ship)
{
    int16_t sx = rsin(ship->angle[0]), sy = rsin(ship->angle[1]), sz = rsin(ship->angle[2]);
    int16_t cx = rcos(ship->angle[0]), cy = rcos(ship->angle[1]), cz = rcos(ship->angle[2]);
    out[0] = ((cx * sz) >> 12) - ((((sx * sy) >> 12) * cz) >> 12);
    out[1] = (cy * cz) >> 12;
    out[2] = ((sx * sz) >> 12) + ((((cx * sy) >> 12) * cz) >> 12);
}
