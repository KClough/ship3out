/* Stream music through the PAL CD-input mix, from files or a disc image. */
#include "cdda.h"

static ShipMusicDecoder *decoder;
static ShipMusicTrack *playing;
static const ShipDisc *image_disc;
static uint64_t frame;

void cdda_stop(void)
{
    ship_music_decode_close(decoder);
    decoder = NULL;
    image_disc = NULL;
    playing = NULL;
}

bool cdda_play_track(const ShipMusicPlaylist *playlist, unsigned track)
{
    cdda_stop();
    ShipMusicTrack *entry = ship_music_track(playlist, track);
    if (!entry || entry->unavailable) return false;
    if (entry->path) {
        decoder = ship_music_track_open(entry);
        if (!decoder) return false;
    } else {
        image_disc = playlist->disc;
    }
    frame = 0;
    playing = entry;
    return true;
}

bool cdda_playing(void)
{
    return playing != NULL;
}

unsigned cdda_seconds(void)
{
    return playing ? (unsigned)(frame / 44100) : 0;
}

uint32_t cdda_position(void)
{
    /* 44.1 kHz / 75 CD sectors per second. */
    return playing ? playing->lba + (uint32_t)(frame / 588) : 0;
}

size_t cdda_take_raw(int16_t *out, size_t frames)
{
    if (!cdda_playing() || !frames) return 0;
    const size_t got = decoder ? ship_music_decode_read(decoder, out, frames) :
        image_disc->read_pcm(image_disc->image, playing->disc_track, (uint32_t)frame, frames, out);
    frame += got;
    if (!got) {
        if (!frame) playing->unavailable = true;
        cdda_stop();
    }
    return got;
}
