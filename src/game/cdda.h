/* Music from disc images and files, mixed into the emulated CD input. */
#ifndef SHIP_GAME_CDDA_H
#define SHIP_GAME_CDDA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "music_playlist.h"

/* Start a fixed playlist entry (2..count+1). */
bool cdda_play_track(const ShipMusicPlaylist *, unsigned track);
void cdda_stop(void);
bool cdda_playing(void);
unsigned cdda_seconds(void); /* played of the track */

/* Disc sector of the next decoded sample, or zero when stopped. */
uint32_t cdda_position(void);

/* Unscaled decoded stereo frames at 44.1 kHz, zero when nothing is playing.
 * G's CD matrix and live SPU CD input gains are applied downstream. */
size_t cdda_take_raw(int16_t *out, size_t frames);

#endif /* SHIP_GAME_CDDA_H */
