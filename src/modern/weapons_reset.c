/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"
#include <string.h>

void ship_weapons_reset(CallbackRecord weapons[30], SceneNodeEntry entries[92], uint8_t *four_reserved,
                        uint8_t targeted[15])
{
    for (unsigned i = 0; i < 30; ++i) {
        weapons[i].active = 0;
        weapons[i].kind = 0;
    }
    for (unsigned i = 0; i < 92; ++i)
        entries[i].reserved = 0;
    *four_reserved = 0;
    memset(targeted, 0, 15);
}
