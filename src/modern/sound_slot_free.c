/* 801225f8: sound slot scan without changing any voice bookkeeping. */
#include "sound_state.h"
#include <stddef.h>

_Static_assert(sizeof(ShipSoundSlot) == 32, "guest sound-slot stride");
_Static_assert(offsetof(ShipSoundSlot, flags) == 8,
               "guest sound-slot in-use flags");

int32_t ship_sound_free_slot(const ShipSoundSlot slots[24])
{
    for (int32_t i = 0; i < 24; ++i) {
        if (!(slots[i].flags & 1u)) {
            return i;
        }
    }
    return -1;
}
