/* Retail 801182f4; src/modern/UPSTREAM_NOTICE. */
#include "movie_stream.h"
#include <libcd.h>
#include <stdio.h>
#include "ship_abort.h"

uint32_t *ship_movie_next(MovieState *movie, int32_t *fade)
{
    u_long *next, *words;
    int count = 2000;
    while (StGetNext(&next, &words) != 0)
        if (--count == 0) return NULL;
    ship_movie_accept(movie, fade, (const StHEADER *)words);
    return (uint32_t *)next;
}

void ship_movie_accept(MovieState *movie, int32_t *fade, const StHEADER *header)
{
    movie->frame = (int32_t)header->frameCount;
    if (!header->frameCount) {
        CdlLOC location = header->loc;
        fprintf(stderr, "[M] invalid STR frameCount=0: movie LBA %d..%d, sector %d, header id=0x%x size=%u dimensions=%ux%u\n",
                movie->start, movie->end, CdPosToInt(&location),
                (unsigned)header->id, (unsigned)header->frameSize,
                (unsigned)header->width, (unsigned)header->height);
        abort();
    }
    CdlLOC location = header->loc;
    int32_t sector = CdPosToInt(&location);
    uint32_t rate = ((uint32_t)sector - (uint32_t)movie->start)
        * ((uint32_t)movie->fade_frames + 8u) / header->frameCount;
    movie->rate = (int32_t)rate;
    if (sector >= (int32_t)((uint32_t)movie->end - rate)) {
        if (!*fade) *fade = 1;
        movie->state = -1;
    }
    uint32_t width = movie->scaled ? (header->width * 3u) >> 1 : header->width;
    movie->buffers[1].w = movie->buffers[0].w = (int16_t)width;
    movie->buffers[1].h = movie->buffers[0].h = (int16_t)header->height;
    movie->slice_h = (int16_t)header->height;
}
