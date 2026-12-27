#ifndef SHIP_GAME_MUSIC_PLAYLIST_H
#define SHIP_GAME_MUSIC_PLAYLIST_H

#include "disc.h"
#include "music_decode.h"

typedef enum { SHIP_MUSIC_TITLE, SHIP_MUSIC_ARTIST, SHIP_MUSIC_FOLDER } ShipMusicLabel;

typedef struct {
    char *path; /* NULL for a track played directly from the disc image */
    const char *relative; /* logical folder and filename, owned by path when non-NULL */
    uint32_t lba;
    unsigned disc_track;
    unsigned folder_first; /* selector value of the first track in this folder */
    bool labeled, unavailable;
#ifndef SHIP_PSX
    ShipMusicTags tags;
#endif
} ShipMusicTrack;

typedef struct {
    const ShipDisc *disc;
    ShipMusicTrack *tracks;
    unsigned count;
    bool retail_order;
} ShipMusicPlaylist;

/* Both roots are optional. When both contain the same relative music path,
 * prefer the active extraction. The music files themselves stay on disk. */
void ship_music_playlist_open(ShipMusicPlaylist *, const ShipDisc *, const char *assets, const char *user_assets, bool verify_files);
void ship_music_playlist_close(ShipMusicPlaylist *);

static inline ShipMusicTrack *ship_music_track(const ShipMusicPlaylist *playlist, unsigned track)
{
    return track >= 2 && track - 2 < playlist->count ? &playlist->tracks[track - 2] : NULL;
}

/* Jump to the first track of the neighboring folder, wrapping past the ends.
 * Shuffle is not a folder. If there is no neighboring folder, keep the selection. */
unsigned ship_music_folder_step(const ShipMusicPlaylist *, unsigned track, int direction);

/* Probe on first use, so opening the game never downloads hosted music. */
const ShipMusicTags *ship_music_track_labels(ShipMusicTrack *);
ShipMusicDecoder *ship_music_track_open(ShipMusicTrack *);

#endif
