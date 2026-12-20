#include "file_io.h"
#include "psx.h"
#include "cdda.h"
#include <ctype.h>
#include <libcd.h>
#include <stdlib.h>
#include <string.h>

/* Only data access is fenced. CD-DA playback uses the separate control
 * commands below and remains available throughout a race. */
bool psx_racing;

static bool find_file(const char *path, CdlFILE *file)
{
    if (psx_racing) return false;
    if (path[0] && path[1] == ':') path += 2;
    char name[64];
    size_t i = 0;
    for (; path[i]; i++) {
        if (i + 1 >= sizeof name) return false;
        name[i] = toupper((unsigned char)path[i]);
    }
    name[i] = 0;
    char *leaf = strrchr(name, '\\');
    if (leaf && !strncmp(leaf + 1, "TRACK", 5))
        memmove(leaf + 1, leaf + 6, strlen(leaf + 6) + 1);
    return CdSearchFile(file, name) != NULL;
}

bool ship_files_length(const ShipFiles *files, const char *path, uint32_t *length)
{
    CdlFILE file;
    if (!find_file(path, &file)) return false;
    *length = file.size;
    return true;
}

ShipFile *ship_file_open(ShipFiles *files, const char *path, bool *missing)
{
    CdlFILE file;
    bool found = find_file(path, &file);
    if (missing) *missing = !found;
    if (!found) return NULL;
    for (unsigned i = 0; i < SHIP_FILE_HANDLES; i++) {
        ShipFile *handle = &files->handles[i];
        if (handle->lba) continue;
        *handle = (ShipFile){.size = file.size, .lba = CdPosToInt(&file.pos)};
        return handle;
    }
    return NULL;
}

uint32_t ship_file_read(ShipFile *file, void *destination, uint32_t sectors)
{
    if (psx_racing) return 0;
    const uint32_t remaining = file->size - file->offset;
    uint32_t bytes = sectors * SHIP_FILE_SECTOR;
    if (bytes > remaining) bytes = remaining;
    if (bytes) {
        CdlLOC pos;
        CdIntToPos(file->lba + file->offset / SHIP_FILE_SECTOR, &pos);
        if (!CdControl(CdlSetloc, (u_char *)&pos, NULL) ||
            !CdRead((bytes + 2047) / 2048, destination, CdlModeSpeed) || CdReadSync(0, NULL) != 0)
            return 0;
        file->offset += bytes;
    }
    memset((uint8_t *)destination + bytes, 0, sectors * SHIP_FILE_SECTOR - bytes);
    return sectors;
}

void ship_file_close(ShipFile *file)
{
    *file = (ShipFile){0};
}

/* The game reads the early banks from CD. The SDK's tables and mutable
 * initialized data already occupy their original addresses in the EXE. */
bool psx_load_banks(ShipGame *game)
{
    const char *path = "\\STARTUP.BIN;1";
    const uint32_t size = ship_file_size(&game->files, path);
    static ShipGameHeaps storage __attribute__((section(".bss.psx_temp")));
    _Static_assert(offsetof(ShipGameHeaps, boot.pages) - offsetof(ShipGameHeaps, boot.banks) == 0xb7000,
                   "startup image layout");
    _Static_assert(sizeof storage.boot <= sizeof storage.temp_heap, "boot storage exceeds temp heap");
    if (size != sizeof storage.boot.banks + sizeof storage.boot.uploads ||
        ship_read_file(&game->files, path, storage.temp_heap + sizeof storage.boot.code) != size) return false;
    game->heaps = &storage;
    game->executable = (ShipExecutableData){storage.temp_heap + sizeof storage.boot.code, 0x80010000, size};
    return true;
}

static bool playing;

void psx_music_init(ShipGame *game)
{
    static ShipMusicTrack tracks[98];
    int count = CdGetToc(game->music_toc);
    if (count <= 1) return;
    game->music_toc_count = count;
    for (int i = 2; i <= count; ++i)
        tracks[i - 2] = (ShipMusicTrack){.disc_track = i, .folder_first = 2};
    game->playlist = (ShipMusicPlaylist){.tracks = tracks, .count = count - 1, .retail_order = count == 14};
}

bool cdda_play_track(const ShipMusicPlaylist *playlist, unsigned track)
{
    if (!ship_music_track(playlist, track)) return false;
    u_char mode = CdlModeDA | CdlModeAP;
    u_char number = (track / 10) * 16 + track % 10;
    playing = CdControlB(CdlSetmode, &mode, NULL) && CdControlB(CdlPlay, &number, NULL);
    return playing;
}

bool cdda_playing(void)
{
    u_char result[8];
    return playing && CdControl(CdlNop, NULL, result) && (result[0] & (CdlStatPlay | CdlStatSeek));
}

void cdda_stop(void)
{
    if (playing) CdControlB(CdlPause, NULL, NULL);
    playing = false;
}
