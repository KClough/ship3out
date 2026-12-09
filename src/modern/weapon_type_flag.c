/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"

uint32_t ship_weapon_type_flag(int32_t index, const CallbackRecord *weapons)
{
    switch (weapons[index].kind) {
    case 1: case 2: case 3: case 9: case 10:
        return 1;
    default:
        return 0;
    }
}
