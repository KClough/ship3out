/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"
#include "ship_abort.h"
void ship_pickup_weights(int16_t thresholds[2][8], uint8_t *profile, int32_t phase, uint8_t control,
                         const ChallengeResult *challenge, const uint8_t profiles[29][2][8],
                         const uint8_t enabled[2][4][8])
{
    uint8_t selected = 0;
    if (phase == 7)
        selected = control;
    else if (phase == 8) {
        switch (challenge->kind) {
        case 0: selected = (uint8_t)(challenge->slot + 4); break;
        case 1: selected = (uint8_t)(challenge->slot + 12); break;
        case 3: selected = (uint8_t)(challenge->slot + 20); break;
        }
    }
    *profile = selected;
    if (selected) {
        if (selected >= 29)
            abort(); /* past the 29 shipped profiles */
        for (unsigned i = 0; i < 2; ++i) {
            int16_t sum = 0;
            for (unsigned j = 0; j < 8; ++j)
                thresholds[i][j] = sum = (int16_t)(sum + profiles[selected][i][j]);
        }
        return;
    }
    if ((int8_t)control < 0 || (int8_t)control > 3)
        abort(); /* outside the four speed-class rows */
    for (unsigned i = 0; i < 2; ++i) {
        int16_t sum = 0;
        for (unsigned j = 0; j < 8; ++j)
            thresholds[i][j] = sum = (int16_t)(sum + enabled[i][control][j]);
    }
}
