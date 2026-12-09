/* Retail 80137af4. Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_music.h"

int32_t ship_music_select(ShipMusicSelection *selection)
{
    if (selection->remaining == 0) selection->remaining = 0x1fffu;
    selection->random = (selection->random >> 1) ^ (selection->random << 3);
    uint32_t count = selection->random % 13u + 5u;
    for (;;) {
        if ((selection->remaining & selection->cursor) && --count == 0) break;
        selection->cursor <<= 1;
        if (selection->cursor == 0x2000u) selection->cursor = 1;
    }
    selection->remaining ^= selection->cursor;
    int32_t track = 2;
    for (uint32_t bit = 1; bit != selection->cursor; bit <<= 1) ++track;
    return track;
}
