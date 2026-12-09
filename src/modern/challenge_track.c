/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"

extern const uint8_t challenge_track_map[8];

int32_t ship_challenge_track(int32_t index, int32_t class_id)
{
    if (class_id == 2)
        return (int32_t)((uint32_t)index + 8u);
    if (class_id == 0)
        return (int32_t)((uint32_t)index + 14u);
    if (class_id == 1)
        return challenge_track_map[index];
    return 1;
}
