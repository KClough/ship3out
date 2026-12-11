#define _POSIX_C_SOURCE 200809L
#include "music_playlist.h"
#include "wipe/log.h"
#ifndef __EMSCRIPTEN__
#include "music_source.h"
#endif

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *path;
    const char *relative, *name;
    unsigned source, disc_track;
} Candidate;

typedef struct {
    Candidate *files;
    size_t count, capacity;
    const char *folder_prefix;
    const char *cache;
    unsigned source;
    bool verify_files;
} Scan;

static void add_candidate(Scan *scan, Candidate file)
{
    if (scan->count == scan->capacity) {
        size_t capacity = scan->capacity ? 2 * scan->capacity : 32;
        Candidate *grown = SDL_realloc(scan->files, capacity * sizeof *grown);
        if (!grown) {
            SDL_free(file.path);
            return;
        }
        scan->files = grown;
        scan->capacity = capacity;
    }
    scan->files[scan->count++] = file;
}

static bool add_file(void *data, const char *path, const char *relative)
{
    Scan *scan = data;
    const size_t path_size = strlen(path) + 1, prefix = scan->folder_prefix ? strlen(scan->folder_prefix) : 0;
    const size_t relative_size = strlen(relative) + 1;
    char *stored = SDL_malloc(path_size + prefix + relative_size);
    if (!stored) return false;
    memcpy(stored, path, path_size);
    char *name = stored + path_size;
    if (prefix) memcpy(name, scan->folder_prefix, prefix);
    memcpy(name + prefix, relative, relative_size);
    add_candidate(scan, (Candidate){.path = stored, .relative = name, .name = strrchr(name, '/') + 1,
                                    .source = scan->source});
    return true;
}

#ifdef __EMSCRIPTEN__
static void scan_music(Scan *scan, const char *assets)
{
    char *path;
    if (SDL_asprintf(&path, "%s/music-index", assets) < 0) return;
    FILE *index = fopen(path, "rb");
    SDL_free(path);
    if (!index) return;
    const unsigned base_source = scan->source;
    bool ok = true;
    char *location = NULL, *relative = NULL;
    size_t location_size = 0, relative_size = 0;
    ssize_t length;
    while (ok && getdelim(&location, &location_size, '\0', index) > 0 &&
           (length = getdelim(&relative, &relative_size, '\0', index)) > 0) {
        if (relative[length - 1] != '\0' || strncmp(relative, "music/", 6) || !ship_music_decode_supported(relative)) continue;
        if (SDL_asprintf(&path, "%s/%s", assets, location) < 0) break;
        scan->source = strcmp(location, relative) ? 2 : base_source;
        ok = add_file(scan, path, relative);
        SDL_free(path);
    }
    scan->source = base_source;
    free(location);
    free(relative);
    fclose(index);
}
#else
static bool scan_linked_folder(void *data, const char *folder)
{
    Scan *scan = data;
    ++scan->source;
    /* A removable drive or a revoked document grant must not hide other sources. */
    ship_music_visit_cached(scan->cache, folder, scan->verify_files, add_file, scan);
    return true;
}

static void scan_music(Scan *scan, const char *assets)
{
    char *path;
    if (SDL_asprintf(&path, "%s/music", assets) < 0) return;
    ship_music_visit_cached(scan->cache, path, scan->verify_files, add_file, scan);
    SDL_free(path);
}
#endif

static int by_folder(const Candidate *left, const Candidate *right)
{
    const size_t ln = (size_t)(left->name - left->relative), rn = (size_t)(right->name - right->relative);
    /* Ignore the final slash when comparing parent paths. Keep differently
     * cased folders distinct on a case-sensitive filesystem. */
    const size_t n = (ln < rn ? ln : rn) - 1;
    int order = SDL_strncasecmp(left->relative, right->relative, n);
    if (order) return order;
    if (ln != rn) return ln < rn ? -1 : 1;
    return strncmp(left->relative, right->relative, n);
}

static int by_folder_and_name(const void *a, const void *b)
{
    const Candidate *left = a, *right = b;
    int order = by_folder(left, right);
    if (!order) order = SDL_strcasecmp(left->name, right->name);
    if (!order) order = strcmp(left->name, right->name);
    if (!order) order = (int)left->disc_track - (int)right->disc_track;
    if (!order) order = (int)left->source - (int)right->source;
    return !order && left->path && right->path ? strcmp(left->path, right->path) : order;
}

void ship_music_playlist_open(ShipMusicPlaylist *playlist, const ShipDisc *disc, const char *assets, const char *user_assets, bool verify_files)
{
    Scan scan = {.cache = user_assets && *user_assets ? user_assets : assets, .verify_files = verify_files};
    if (assets && *assets) scan_music(&scan, assets);
    if (user_assets && *user_assets && (!assets || strcmp(assets, user_assets))) {
        scan.source = 1;
        scan_music(&scan, user_assets);
    }
#ifndef __EMSCRIPTEN__
    scan.source = 1;
    scan.folder_prefix = "music/";
    if (assets && *assets) ship_music_sources_visit(assets, scan_linked_folder, &scan);
    if (user_assets && *user_assets && (!assets || strcmp(assets, user_assets)))
        ship_music_sources_visit(user_assets, scan_linked_folder, &scan);
#endif
    if (disc->image) {
        static const char original[] = SHIP_DISC_MUSIC_PATH;
        for (unsigned track = 2; track <= disc->track_count; ++track)
            add_candidate(&scan, (Candidate){.relative = original, .name = original + sizeof original - 1,
                                            .disc_track = track});
    }
    if (scan.count > 1) qsort(scan.files, scan.count, sizeof *scan.files, by_folder_and_name);
    *playlist = (ShipMusicPlaylist){.disc = disc};
    if (scan.count) playlist->tracks = SDL_calloc(scan.count, sizeof *playlist->tracks);
    if (playlist->tracks) {
        const Candidate *folder = NULL;
        unsigned first = 0;
        for (size_t i = 0; i < scan.count; ++i) {
            Candidate *file = &scan.files[i];
            if (file->path && file->source < 2 && i && !strcmp(file->relative, scan.files[i - 1].relative)) continue;
            if (!folder || by_folder(folder, file)) {
                folder = file;
                first = playlist->count + 2;
            }
            ShipMusicTrack *track = &playlist->tracks[playlist->count++];
            track->folder_first = first;
            track->path = file->path;
            track->relative = file->relative;
            file->path = NULL;
            if (file->disc_track) {
                track->disc_track = file->disc_track;
                track->lba = disc->entries[disc->audio_tracks[file->disc_track]].lba;
            } else if (!disc->image && file->source == 0) {
                for (unsigned j = 2; j <= disc->track_count; ++j) {
                    const ShipDiscEntry *entry = &disc->entries[disc->audio_tracks[j]];
                    if (strcmp(file->relative, entry->path)) continue;
                    track->disc_track = j;
                    track->lba = entry->lba;
                    break;
                }
            }
        }
        playlist->retail_order = playlist->count == 13;
        for (unsigned i = 0; playlist->retail_order && i < playlist->count; ++i)
            playlist->retail_order = playlist->tracks[i].disc_track == i + 2;
    }
    for (size_t i = 0; i < scan.count; ++i) SDL_free(scan.files[i].path);
    SDL_free(scan.files);
}

unsigned ship_music_folder_step(const ShipMusicPlaylist *playlist, unsigned track, int direction)
{
    const unsigned last = playlist->count + 1;
    if (last == 1) return 1;
    const ShipMusicTrack *entry = ship_music_track(playlist, track);
    if (!entry) return direction < 0 ? ship_music_track(playlist, last)->folder_first : 2;
    unsigned first = entry->folder_first, target;
    if (direction < 0) {
        target = ship_music_track(playlist, first == 2 ? last : first - 1)->folder_first;
    } else {
        for (target = track + 1; target <= last; ++target)
            if (ship_music_track(playlist, target)->folder_first != first) break;
        if (target > last) target = 2;
    }
    return target == first ? track : target;
}

void ship_music_playlist_close(ShipMusicPlaylist *playlist)
{
    for (unsigned i = 0; i < playlist->count; ++i) SDL_free(playlist->tracks[i].path);
    SDL_free(playlist->tracks);
    *playlist = (ShipMusicPlaylist){0};
}

ShipMusicDecoder *ship_music_track_open(ShipMusicTrack *track)
{
    if (track->unavailable) return NULL;
    ShipMusicDecoder *decoder = ship_music_decode_open(track->path, track->relative, track->labeled ? NULL : &track->tags);
    if (!track->labeled) {
        if (!track->tags.title[0]) {
            const char *name = strrchr(track->relative, '/') + 1;
            const char *ext = strrchr(name, '.');
            const size_t length = SDL_min(ext == name ? strlen(name) : (size_t)(ext - name), sizeof track->tags.title - 1);
            memcpy(track->tags.title, name, length);
            track->tags.title[length] = '\0';
        }
        track->labeled = true;
    }
    if (!decoder) {
        track->unavailable = true;
        log_printf(stderr, LOG_WARNING, "cannot play music: %s\n", track->path);
    }
    return decoder;
}

const ShipMusicTags *ship_music_track_labels(ShipMusicTrack *track)
{
    if (!track->labeled) ship_music_decode_close(ship_music_track_open(track));
    return &track->tags;
}
