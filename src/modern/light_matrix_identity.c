/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"
#include <libgte.h>

void ship_light_matrix_identity(void)
{
    MATRIX m = {.m = {{0x1000, 0, 0}, {0, 0x1000, 0}, {0, 0, 0x1000}}};
    SetLightMatrix(&m);
}
