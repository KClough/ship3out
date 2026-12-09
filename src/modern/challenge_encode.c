/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"
#include <string.h>
extern const char challenge_alphabet_e[40];
void ship_challenge_encode(CodeState *state, const uint8_t source[9], uint8_t destination[9])
{
    for (int32_t i = 0; i < 9; ++i) {
        int32_t code = 0;
        for (int32_t j = 0; j <= 37; ++j) {
            if ((uint8_t)challenge_alphabet_e[j] == source[i]) {
                code = j;
                break;
            }
        }
        destination[i] = (uint8_t)code;
    }
    memset(state->edit_indices, 0, 8);
    state->character_count = 0;
    state->alphabet_index = destination[0];
}
