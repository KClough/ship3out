#ifndef SHIP_DISC_IMPORT_H
#define SHIP_DISC_IMPORT_H

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_mutex.h>
#include <stdbool.h>

/* Extracts a CUE and its BINs, or a CD CHD, into the assets directory.
 * Publishes manifest.txt after writing the payload. Music files go under
 * music/original/, with track numbers and names from CUE CD-Text or the game's own
 * track list. They are tagged FLAC by default, or tagged PCM WAV without
 * music codecs. */
typedef struct {
    SDL_AtomicInt done, total; /* sectors */
    SDL_AtomicInt cancel;      /* set by another thread to stop early */
    SDL_Mutex *lock;           /* guards item */
    bool zip;                  /* import only; also identifies extensionless Android documents */
    char item[256];            /* what is being written now */
    char error[512];           /* why disc_import returned false */
} DiscImport;

bool disc_import(DiscImport *job, const char *image, const char *assets);
bool disc_zip_filename(const char *path);
/* Unpack into a caller-owned empty staging directory. For disc imports return
 * its descriptor path; for music imports select tracks using the supplied filter. */
bool disc_unpack_zip(DiscImport *job, const char *path, const char *stage, char descriptor[1024],
                     bool (*music)(const char *), size_t *count);

/* Move only the disc payload, leaving preferences and custom music alone. */
bool disc_move_payload(const char *from, const char *to);
bool disc_discard_tree(const char *path);

struct ShipDisc;
/* Keep a read-only image and its ISO index open until ship_disc_close. */
bool disc_image_open(DiscImport *job, const char *image, struct ShipDisc *disc);

#endif
