#ifndef SHIP_MODERN_MUSIC_SOURCE_H
#define SHIP_MODERN_MUSIC_SOURCE_H

#include <SDL3/SDL.h>

typedef bool (*ShipMusicFileVisitor)(void *, const char *path, const char *relative);
typedef bool (*ShipMusicFolderVisitor)(void *, const char *folder);

/* Relative names include the selected folder, but never its ancestors. */
bool ship_music_visit_folder(const char *folder, ShipMusicFileVisitor, void *);
/* Load a folder's saved catalog, scanning only if it has no valid cache. Hidden tracks and subfolders are skipped. */
bool ship_music_visit_cached(const char *assets, const char *folder, bool verify_files, ShipMusicFileVisitor, void *);
void ship_music_sources_visit(const char *assets, ShipMusicFolderVisitor, void *);
bool ship_music_copy_preferred(const char *assets);
/* Returns LINK_MUSIC_ADDED, LINK_MUSIC_EMPTY or LINK_MUSIC_ERROR. Adding a linked
 * folder again rescans it and shows its hidden tracks and subfolders. */
int ship_music_source_add(const char *assets, const char *folder, bool copy);
/* Fill a private staging directory, then publish it using the usual copy/replace rules. */
typedef int (*ShipMusicUnpack)(const char *archive, const char *stage);
int ship_music_source_unpack(const char *assets, const char *archive, ShipMusicUnpack unpack);

/* A track Remove Music offers. `source` is the linked folder, or NULL for a copy in
 * <assets>/music. `path` is named as in playlists, "Base/Sub/Track.flac"; a copy's is
 * relative to <assets>/music. A linked folder without tracks is listed by its name alone. */
typedef struct {
    const char *source;
    char *path;
} ShipMusicEntry;
typedef struct {
    char *sources; /* the music-sources block `source` points into */
    ShipMusicEntry *items;
    size_t count;
} ShipMusicEntries;
/* Copies' tracks, then each linked folder's, each in name order with a folder's contents together. */
bool ship_music_entries(const char *assets, ShipMusicEntries *);
void ship_music_entries_free(ShipMusicEntries *);
/* For a path as listed or any folder above it: deletes copied files, hides linked ones,
 * or forgets the whole linked folder when the path has no '/'. */
bool ship_music_remove(const char *assets, const char *source, const char *path);

#endif
