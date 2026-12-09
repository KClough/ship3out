/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"
#include "ship_abort.h"
extern const int32_t challenge_craft_order[8];
int32_t ship_challenge_craft_order(int32_t index)
{
    if (index < 0 || index > 7)
        abort();
    return challenge_craft_order[index];
}
