/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"

int32_t ship_challenge_class(int32_t id, int32_t *class_out)
{
    if (id >= 14) {
        *class_out = 0;
        return id - 14;
    }
    if ((uint32_t)id - 8u < 6u) {
        *class_out = 2;
        return id - 8;
    }
    if ((uint32_t)id < 8u) {
        *class_out = 1;
        return id;
    }
    return 0;
}
