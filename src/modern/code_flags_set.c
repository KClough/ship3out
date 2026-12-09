/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"

void ship_code_flags_set(CodeState *state)
{
    for (unsigned i = 0; i < 9; ++i)
        state->flags[i] = 1;
}
