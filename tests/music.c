#define _POSIX_C_SOURCE 200809L
#include "cdda.h"
#include "music_source.h"
#include "wipe/link.h"

#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void write_wav(const char *root, const char *relative, int rate, int channels, bool tagged)
{
    char *path;
    assert(SDL_asprintf(&path, "%s/%s", root, relative) > 0);
    char *slash = strrchr(path, '/');
    *slash = '\0';
    assert(SDL_CreateDirectory(path));
    *slash = '/';
    SDL_IOStream *f = SDL_IOFromFile(path, "wb");
    assert(f);
    enum { FRAMES = 600, TAG_BYTES = 40 };
    const unsigned bytes = FRAMES * channels * 2;
    assert(SDL_WriteIO(f, "RIFF", 4) == 4);
    assert(SDL_WriteU32LE(f, 36 + bytes + (tagged ? 8 + TAG_BYTES : 0)));
    assert(SDL_WriteIO(f, "WAVEfmt ", 8) == 8);
    assert(SDL_WriteU32LE(f, 16));
    assert(SDL_WriteU16LE(f, 1) && SDL_WriteU16LE(f, (Uint16)channels));
    assert(SDL_WriteU32LE(f, (Uint32)rate) && SDL_WriteU32LE(f, rate * channels * 2));
    assert(SDL_WriteU16LE(f, channels * 2) && SDL_WriteU16LE(f, 16));
    assert(SDL_WriteIO(f, "data", 4) == 4 && SDL_WriteU32LE(f, bytes));
    for (int i = 0; i < FRAMES; ++i) {
        assert(SDL_WriteU16LE(f, 1200));
        if (channels == 2) assert(SDL_WriteU16LE(f, (Uint16)-300));
    }
    if (tagged) {
        assert(SDL_WriteIO(f, "LIST", 4) == 4 && SDL_WriteU32LE(f, TAG_BYTES));
        assert(SDL_WriteIO(f, "INFOINAM", 8) == 8 && SDL_WriteU32LE(f, 12));
        assert(SDL_WriteIO(f, "Tagged Name", 12) == 12);
        assert(SDL_WriteIO(f, "IART", 4) == 4 && SDL_WriteU32LE(f, 7));
        assert(SDL_WriteIO(f, "A Band\0", 8) == 8);
    }
    assert(SDL_CloseIO(f));
    SDL_free(path);
}

static SDL_EnumerationResult SDLCALL remove_entry(void *unused, const char *dir, const char *name)
{
    (void)unused;
    char *path;
    assert(SDL_asprintf(&path, "%s%s", dir, name) > 0);
    SDL_PathInfo info;
    assert(SDL_GetPathInfo(path, &info));
    if (info.type == SDL_PATHTYPE_DIRECTORY) assert(SDL_EnumerateDirectory(path, remove_entry, NULL));
    assert(SDL_RemovePath(path));
    SDL_free(path);
    return SDL_ENUM_CONTINUE;
}

static void add_sources(const char *root)
{
    char *assets, *a, *b, *empty, *copied;
    assert(SDL_asprintf(&assets, "%s/add-music", root) > 0);
    assert(SDL_asprintf(&a, "%s/a/Collection", root) > 0);
    assert(SDL_asprintf(&b, "%s/b/Collection", root) > 0);
    assert(SDL_asprintf(&empty, "%s/empty", root) > 0);
    assert(SDL_asprintf(&copied, "%s/music/Collection/Album/Disc/Track.wav", assets) > 0);
    write_wav(a, "Album/Disc/Track.wav", 44100, 2, true);
    write_wav(b, "Album/Disc/Track.wav", 44100, 2, false);
    assert(SDL_CreateDirectory(empty));
    assert(ship_music_copy_preferred(assets));
    assert(ship_music_source_add(assets, empty, true) == LINK_MUSIC_EMPTY);
    assert(ship_music_source_add(assets, a, true) == LINK_MUSIC_ADDED);
    assert(ship_music_source_add(assets, b, false) == LINK_MUSIC_ADDED);
    assert(!ship_music_copy_preferred(assets));
    assert(ship_music_source_add(assets, b, false) == LINK_MUSIC_ADDED);
    write_wav(a, "Album/Added.wav", 44100, 2, false);
    assert(ship_music_source_add(assets, a, true) == LINK_MUSIC_ADDED);
    char *extra;
    assert(SDL_asprintf(&extra, "%s/Album/Added.wav", a) > 0);
    assert(SDL_RemovePath(extra));
    SDL_free(extra);
    assert(ship_music_source_add(assets, a, true) == LINK_MUSIC_ADDED);

    char *original;
    assert(SDL_asprintf(&original, "%s/Album/Disc/Track.wav", a) > 0);
    assert(SDL_RemovePath(original));
    SDL_free(original);
    const ShipDisc disc = {0};
    ShipMusicPlaylist playlist;
    ship_music_playlist_open(&playlist, &disc, assets, NULL, true);
    assert(playlist.count == 2);
    const ShipMusicTrack *copy = ship_music_track(&playlist, 2);
    const ShipMusicTrack *linked = ship_music_track(&playlist, 3);
    assert(strcmp(copy->path, copied) == 0 && strncmp(linked->path, b, strlen(b)) == 0);
    assert(strcmp(ship_music_track_labels(&playlist.tracks[0])->title, "Tagged Name") == 0);
    assert(strcmp(ship_music_track_labels(&playlist.tracks[1])->title, "Track") == 0);
    ship_music_playlist_close(&playlist);
    assert(SDL_asprintf(&original, "%s/Album/Disc/Track.wav", b) > 0);
    assert(SDL_RemovePath(original));
    /* The cache doesn't discover new paths on open. Re-adding the same source
     * discovers them and retains one copy of the linked folder. */
    write_wav(b, "Album/Replacement.wav", 44100, 2, false);
    ship_music_playlist_open(&playlist, &disc, assets, NULL, false);
    assert(playlist.count == 2 && !strcmp(ship_music_track(&playlist, 3)->path, original));
    ship_music_playlist_close(&playlist);
    SDL_free(original);
    ship_music_playlist_open(&playlist, &disc, assets, NULL, true);
    assert(playlist.count == 1 && strcmp(playlist.tracks[0].path, copied) == 0);
    ship_music_playlist_close(&playlist);
    assert(ship_music_source_add(assets, b, false) == LINK_MUSIC_ADDED);
    ship_music_playlist_open(&playlist, &disc, assets, NULL, true);
    assert(playlist.count == 2);
    assert(strstr(ship_music_track(&playlist, 2)->path, "/Album/Replacement.wav"));
    assert(strcmp(ship_music_track(&playlist, 3)->path, copied) == 0);
    ship_music_playlist_close(&playlist);
    SDL_free(copied);
    SDL_free(empty);
    SDL_free(b);
    SDL_free(a);
    SDL_free(assets);
}

static bool exists(const char *root, const char *relative)
{
    char *path;
    assert(SDL_asprintf(&path, "%s/%s", root, relative) > 0);
    const bool found = SDL_GetPathInfo(path, NULL);
    SDL_free(path);
    return found;
}

static unsigned playlist_count(const char *assets)
{
    const ShipDisc disc = {0};
    ShipMusicPlaylist playlist;
    ship_music_playlist_open(&playlist, &disc, assets, NULL, true);
    const unsigned count = playlist.count;
    ship_music_playlist_close(&playlist);
    return count;
}

/* Remove Music's entries: the first `copies` from <assets>/music, the rest from `linked`. */
static void expect_entries(const char *assets, const char *linked, const char *const *paths, size_t count, size_t copies)
{
    ShipMusicEntries entries;
    assert(ship_music_entries(assets, &entries));
    assert(entries.count == count);
    for (size_t i = 0; i < count; ++i) {
        assert(strcmp(entries.items[i].path, paths[i]) == 0);
        assert(i < copies ? !entries.items[i].source : strcmp(entries.items[i].source, linked) == 0);
    }
    ship_music_entries_free(&entries);
}

static void remove_sources(const char *root)
{
    char *assets, *linked, *copied, *other;
    assert(SDL_asprintf(&assets, "%s/remove-music", root) > 0);
    assert(SDL_asprintf(&linked, "%s/linked/Library", root) > 0);
    assert(SDL_asprintf(&copied, "%s/copied/Album", root) > 0);
    assert(SDL_asprintf(&other, "%s/other/Album", root) > 0);
    write_wav(linked, "Set/One.wav", 44100, 2, false);
    write_wav(linked, "Set/Inner/Two.wav", 44100, 2, false);
    write_wav(linked, "Set B/Three.wav", 44100, 2, false);
    write_wav(copied, "Disc/Four.wav", 44100, 2, false);
    write_wav(copied, "Six.wav", 44100, 2, false);
    write_wav(other, "Five.wav", 44100, 2, false);
    write_wav(assets, SHIP_DISC_MUSIC_PATH "02 Retail.wav", 44100, 2, false);
    assert(ship_music_source_add(assets, copied, true) == LINK_MUSIC_ADDED);
    assert(ship_music_source_add(assets, linked, false) == LINK_MUSIC_ADDED);
    assert(playlist_count(assets) == 6);

    /* The extracted disc isn't offered; a folder's contents stay together. */
    const char *const all[] = {"Album/Disc/Four.wav", "Album/Six.wav", "Library/Set/Inner/Two.wav",
                               "Library/Set/One.wav", "Library/Set B/Three.wav"};
    expect_entries(assets, linked, all, SDL_arraysize(all), 2);
    /* A linked track, then a linked subfolder, leave the playlist; their files stay. */
    assert(ship_music_remove(assets, linked, "Library/Set/One.wav"));
    assert(playlist_count(assets) == 5 && exists(linked, "Set/One.wav"));
    assert(ship_music_remove(assets, linked, "Library/Set"));
    assert(playlist_count(assets) == 4 && exists(linked, "Set/Inner/Two.wav"));
    const char *const hidden[] = {"Album/Disc/Four.wav", "Album/Six.wav", "Library/Set B/Three.wav"};
    expect_entries(assets, linked, hidden, SDL_arraysize(hidden), 2);

    /* Copied tracks are deleted with the folders they leave empty. The copy's name is
     * then free for another folder, and adding the removed folder again makes a new
     * copy instead of replacing that one. */
    assert(ship_music_remove(assets, NULL, "Album/Disc/Four.wav"));
    assert(!exists(assets, "music/Album/Disc") && exists(assets, "music/Album/Six.wav") && playlist_count(assets) == 3);
    assert(ship_music_remove(assets, NULL, "Album/Six.wav"));
    assert(!exists(assets, "music/Album") && exists(copied, "Disc/Four.wav") && playlist_count(assets) == 2);
    assert(ship_music_source_add(assets, other, true) == LINK_MUSIC_ADDED);
    assert(ship_music_source_add(assets, copied, true) == LINK_MUSIC_ADDED);
    assert(exists(assets, "music/Album/Five.wav") && exists(assets, "music/Album (2)/Disc/Four.wav"));

    /* Adding the linked folder again brings back what was removed from it. */
    assert(ship_music_source_add(assets, linked, false) == LINK_MUSIC_ADDED);
    assert(playlist_count(assets) == 7);
    /* With all of its tracks hidden, the linked folder is still listed, by name. */
    assert(ship_music_remove(assets, linked, "Library/Set") && ship_music_remove(assets, linked, "Library/Set B"));
    const char *const emptied[] = {"Album/Five.wav", "Album (2)/Disc/Four.wav", "Album (2)/Six.wav", "Library"};
    expect_entries(assets, linked, emptied, SDL_arraysize(emptied), 3);
    /* Removing the linked folder itself forgets it; removing a whole copy deletes it. */
    assert(ship_music_remove(assets, linked, "Library"));
    assert(playlist_count(assets) == 4 && exists(linked, "Set/One.wav"));
    expect_entries(assets, linked, emptied, 3, 3);
    assert(ship_music_remove(assets, NULL, "Album (2)"));
    assert(!exists(assets, "music/Album (2)") && playlist_count(assets) == 2);
    SDL_free(other);
    SDL_free(copied);
    SDL_free(linked);
    SDL_free(assets);
}

int main(void)
{
    char *root;
    const char *temp = getenv("TMPDIR");
    assert(SDL_asprintf(&root, "%s/ship3out-music-XXXXXX", temp && *temp ? temp : "/tmp") > 0);
    assert(mkdtemp(root));
    char *user;
    assert(SDL_asprintf(&user, "%s/user", root) > 0);
    write_wav(root, "music/Zeta.wav", 44100, 2, false);
    write_wav(root, "music/alpha.WAV", 44100, 2, true);
    write_wav(root, "music/Group/Middle.wav", 44100, 2, false);
    write_wav(root, SHIP_DISC_MUSIC_PATH "02 Retail.wav", 44100, 2, false);
    write_wav(root, "audio/ignored.wav", 44100, 2, false);
    write_wav(user, "music/Beta.wav", 22050, 1, false);
    write_wav(user, "music/alpha.WAV", 44100, 2, false);
    write_wav(user, "music/mislabeled.txt", 44100, 2, false);
    char deep[512] = "music/Group";
    for (unsigned i = 0; i < 20; ++i) SDL_strlcat(deep, "/nested_folder", sizeof deep);
    SDL_strlcat(deep, "/Deep.wav", sizeof deep);
    write_wav(user, "music/Z Group/Deep.wav", 44100, 2, false);
    write_wav(user, deep, 44100, 2, false);
    char *bad, *cycle;
    assert(SDL_asprintf(&bad, "%s/music/broken.wav", root) > 0);
    assert(SDL_SaveFile(bad, "not audio", 9));
    assert(SDL_asprintf(&cycle, "%s/music/Group/cycle", root) > 0);
    assert(symlink(root, cycle) == 0);

    ShipDiscEntry entries[] = {{.path = SHIP_DISC_MUSIC_PATH "02 Retail.wav", .lba = 950}};
    ShipDisc disc = {.entries = entries, .track_count = 2};
    ShipMusicPlaylist playlist;
    ship_music_playlist_open(&playlist, &disc, root, user, true);
    const char *const order[] = {"alpha.WAV", "Beta.wav", "broken.wav", "Zeta.wav", "Middle.wav", "Deep.wav", "02 Retail.wav", "Deep.wav"};
    assert(playlist.count == SDL_arraysize(order));
    for (unsigned i = 0; i < playlist.count; ++i) {
        const char *path = ship_music_track(&playlist, i + 2)->path;
        assert(strcmp(strrchr(path, '/') + 1, order[i]) == 0);
    }
    assert(ship_music_folder_step(&playlist, 1, 1) == 2);
    assert(ship_music_folder_step(&playlist, 1, -1) == 9);
    assert(ship_music_folder_step(&playlist, 3, 1) == 6);
    assert(ship_music_folder_step(&playlist, 6, 1) == 7);
    assert(ship_music_folder_step(&playlist, 7, -1) == 6);
    assert(ship_music_folder_step(&playlist, 9, -1) == 8);
    assert(ship_music_folder_step(&playlist, 9, 1) == 2);
    assert(ship_music_folder_step(&playlist, 2, -1) == 9);
    const ShipMusicTags *tags = ship_music_track_labels(ship_music_track(&playlist, 2));
    assert(strcmp(tags->title, "Tagged Name") == 0 && strcmp(tags->artist, "A Band") == 0);
    tags = ship_music_track_labels(ship_music_track(&playlist, 7));
    assert(strcmp(tags->title, "Deep") == 0 && !tags->artist[0]);

    int16_t pcm[600 * 2];
    assert(cdda_play_track(&playlist, 8));
    assert(cdda_position() == 950);
    assert(cdda_take_raw(pcm, 600) == 600 && cdda_position() == 951);
    for (unsigned i = 0; i < 600; ++i) assert(pcm[2 * i] == 1200 && pcm[2 * i + 1] == -300);
    assert(cdda_take_raw(pcm, 1) == 0 && !cdda_playing());
    assert(!cdda_play_track(&playlist, 4));
    assert(cdda_play_track(&playlist, 3));
    assert(cdda_take_raw(pcm, 600) == 600);
    assert(pcm[200] > 500 && pcm[200] == pcm[201]);
    assert(cdda_take_raw(pcm, 600) == 600);
    assert(cdda_take_raw(pcm, 1) == 0 && !cdda_playing());
    ship_music_playlist_close(&playlist);

    disc.image = &disc;
    ship_music_playlist_open(&playlist, &disc, NULL, user, true);
    assert(playlist.count == 5);
    const ShipMusicTrack *original = ship_music_track(&playlist, 5);
    assert(!original->path && original->disc_track == 2 && original->lba == 950);
    assert(ship_music_folder_step(&playlist, 4, 1) == 5);
    assert(ship_music_folder_step(&playlist, 5, 1) == 6);
    ship_music_playlist_close(&playlist);
    ship_music_playlist_open(&playlist, &disc, NULL, NULL, true);
    assert(ship_music_folder_step(&playlist, 2, 1) == 2);
    assert(ship_music_folder_step(&playlist, 1, -1) == 2);
    ship_music_playlist_close(&playlist);
    disc.image = NULL;
    assert(ship_music_folder_step(&playlist, 1, 1) == 1);

    char *directory, *sample;
    assert(SDL_asprintf(&directory, "%s/zz", root) > 0 && SDL_CreateDirectory(directory));
    assert(SDL_asprintf(&sample, "%s/music/Zeta.wav", root) > 0);
    enum { FOLDERS = 300 };
    for (unsigned i = 0; i < FOLDERS; ++i) {
        char *album, *path;
        assert(SDL_asprintf(&album, "%s/%03u", directory, i) > 0 && SDL_CreateDirectory(album));
        assert(SDL_asprintf(&path, "%s/Track.wav", album) > 0);
        assert(link(sample, path) == 0);
        SDL_free(path);
        SDL_free(album);
    }
    assert(ship_music_source_add(root, directory, false) == LINK_MUSIC_ADDED);
    ship_music_playlist_open(&playlist, &disc, root, user, true);
    assert(playlist.count == SDL_arraysize(order) + FOLDERS);
    const unsigned last_track = playlist.count + 1;
    const ShipMusicTrack *last = ship_music_track(&playlist, last_track);
    assert(strstr(last->path, "/299/Track.wav") && last->folder_first == last_track);
    assert(ship_music_folder_step(&playlist, last_track, -1) == last_track - 1);
    assert(ship_music_folder_step(&playlist, last_track, 1) == 2);
    assert(cdda_play_track(&playlist, last_track));
    assert(cdda_take_raw(pcm, 600) == 600 && pcm[0] == 1200);
    cdda_stop();
    ship_music_playlist_close(&playlist);
    SDL_free(sample);
    SDL_free(directory);

    add_sources(root);
    remove_sources(root);
    assert(unlink(cycle) == 0);
    assert(SDL_EnumerateDirectory(root, remove_entry, NULL));
    assert(SDL_RemovePath(root));
    SDL_free(root);
    SDL_free(user);
    SDL_free(bad);
    SDL_free(cycle);
    puts("Music: linked and copied folders, removal, nested order, folder skips, tags, resampling, and bad-track recovery passed");
    return 0;
}
