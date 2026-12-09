/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_widgets.h"
int32_t ship_hud_icon_frame(int32_t kind, int32_t phase, int32_t timer5, int32_t timer11)
{
    if (kind != 5 && kind != 11)
        return 0;
    int32_t angle = (phase >> 3) & 7, value = kind == 5 ? timer5 : timer11;
    if (angle >= 4)
        angle = 7 - angle;
    if (value) {
        angle = ((120 - value) * 11) / 120 + 5;
        if (angle >= 17)
            angle = 16;
    }
    return angle;
}
