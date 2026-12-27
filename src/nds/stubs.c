/* No music files, recordings or movies in this build. */
#include "music_playlist.h"
#include "music_decode.h"
#include "wipe/demo.h"
#include <string.h>
void ship_music_playlist_open(ShipMusicPlaylist *p, const ShipDisc *d, const char *a, const char *u, bool v)
{ (void)d; (void)a; (void)u; (void)v; memset(p, 0, sizeof *p); }
void ship_music_playlist_close(ShipMusicPlaylist *p) { (void)p; }
unsigned ship_music_folder_step(const ShipMusicPlaylist *p, unsigned t, int d) { (void)p; (void)d; return t; }
const ShipMusicTags *ship_music_track_labels(ShipMusicTrack *t) { (void)t; return NULL; }
ShipMusicDecoder *ship_music_track_open(ShipMusicTrack *t) { (void)t; return NULL; }
size_t ship_music_decode_read(ShipMusicDecoder *d, int16_t *s, size_t f) { (void)d; (void)s; (void)f; return 0; }
void ship_music_decode_close(ShipMusicDecoder *d) { (void)d; }
bool demo_race_preview(const char *path, LinkRaceSetup *race) { (void)path; (void)race; return false; }
bool demo_recording_path(char *path, size_t size, const char *dir, const char *name)
{ (void)path; (void)size; (void)dir; (void)name; return false; }
