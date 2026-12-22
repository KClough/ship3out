#include "psx.h"
#include "cdda.h"
#include "file_io.h"
#include "ship_abort.h"
#include <libcd.h>
#include <string.h>

/* Called only at boot and from the frontend language page. The rear heap
 * allocation and its string pointers stay live across races and restarts. */
void ship_language_select(ShipLanguageResources *resources, u32 language)
{
    static u32 selected;
    if (language > SHIP_LANGUAGE_RUSSIAN) abort();
    if (resources->buffer && selected == language) return;

    /* Data reads displace frontend CD-DA. Resume at its absolute MSF rather
     * than letting the next music update mistake the seek for track end. */
    u_char location[8];
    bool resume = false;
    if (cdda_playing()) {
        /* A seek may not have reached an audio track yet. Let the music
         * update restart it rather than playing from a data sector. */
        resume = CdControlB(CdlGetlocP, NULL, location) && location[0] >= 2 && location[0] != 0xaa;
        cdda_stop();
    }
    char path[] = "\\LANG0.BIN;1";
    path[5] += language;
    u32 size = ship_file_size(&game.files, path);
    if (!size || size > 8384) abort();
    /* The reader rounds its last copy to a word. Keep only the selected
     * table, not the largest translation, in the permanent heap. */
    if (resources->buffer) ship_heap_free(ship_main_heap, (uintptr_t)resources->buffer);
    resources->capacity = (size + 3) & ~3u;
    resources->buffer = ship_heap_alloc_rear(ship_main_heap, resources->capacity);
    if (!resources->buffer || ship_read_file(&game.files, path, resources->buffer) != size) abort();
    if (resume) psx_music_play_at(location + 5);

    u8 *cursor = resources->buffer;
    u8 *end = cursor + size;
    resources->strings[0] = cursor;
    for (unsigned i = 1; i < 347; ++i) {
        u8 *nul = memchr(cursor, 0, end - cursor);
        if (!nul) abort();
        resources->strings[i] = cursor = nul + 1;
    }
    if (cursor != end) abort();
    resources->written = size;
    selected = language;
}
