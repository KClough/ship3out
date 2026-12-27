#include "psx.h"
#include "asset.h"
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
    if (language >= SHIP_LANGUAGE_LIMIT) abort();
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
    /* The executable starts with Latin. Reload in place only when crossing
     * scripts; both layouts address the same TIMs already in VRAM. */
    unsigned script = ship_language_script(language);
    if (script != ship_language_script(selected)) {
        char font[] = "\\FONT0.BIN;1";
        font[5] += script;
        if (ship_file_size(&game.files, font) != sizeof psx_fonts ||
            ship_read_file(&game.files, font, &psx_fonts) != sizeof psx_fonts) abort();
    }
    char path[] = "\\LANG0.BIN;1";
    path[5] = language < 10 ? '0' + language : 'A' + language - 10;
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
    for (unsigned i = 0; i < 346; ++i) {
        if (cursor == end) abort();
        u8 *text = cursor;
        if (!*cursor) {
            /* Direct byte offset to a shared NUL-terminated suffix. */
            if (end - cursor < 3) abort();
            u32 offset = ship_asset_u16(cursor + 1);
            if (offset >= size) abort();
            text = resources->buffer + offset;
        }
        u8 *nul = memchr(text, 0, end - text);
        if (!nul) abort();
        resources->strings[i] = text;
        cursor = *cursor ? nul + 1 : cursor + 3;
    }
    if (cursor != end) abort();
    resources->strings[346] = end;
    resources->written = size;
    selected = language;
}
