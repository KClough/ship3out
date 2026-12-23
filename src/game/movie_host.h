#ifndef SHIP_MOVIE_HOST_H
#define SHIP_MOVIE_HOST_H
#include <stdbool.h>

/* A host may hold the movies in a format of its own. G then still streams the STR (its sound, picture numbers,
 * fades, skipping and end), but decodes no pictures. Unset (the default), or if open() is false, G decodes. */
typedef struct {
    bool (*open)(const char *name);          /* "WO3.STR"; false: not held */
    void (*show)(int picture, int x, int y); /* picture (from 1) is on display from now, at x, y of the display */
    void (*close)(void);
} ShipMovieHost;
extern ShipMovieHost ship_movie_host;

#endif
