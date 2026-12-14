#ifndef SHIP_DISC_SOURCE_H
#define SHIP_DISC_SOURCE_H

#include "wipe/config.h"
#include "disc_import.h"
#include <SDL3/SDL_thread.h>

typedef enum { DISC_SOURCE_NONE, DISC_SOURCE_IMAGE, DISC_SOURCE_EXTRACTED, DISC_SOURCE_CLEANUP } DiscSourceMode;
typedef struct {
    DiscSourceMode mode;
    char image[4096];
} DiscSource;

bool disc_source_save(const char *assets, const DiscSource *source);

typedef struct {
    char root[sizeof ((Config *)0)->assets];
    char image[sizeof ((DiscSource *)0)->image]; /* current source; empty for extracted */
    DiscSource saved;
    DiscImport job;
    SDL_Thread *worker;
    SDL_AtomicInt done;
    uint8_t status;
} DiscSession;

/* 1 to launch, 0 on picker cancellation, -1 on a launch error. */
int disc_session_start(DiscSession *session, Config *cfg, bool game, bool emulator, const char *override, bool read_only);
void disc_session_tick(DiscSession *session);
void disc_session_command(DiscSession *session, unsigned command);
void disc_session_stop(DiscSession *session);
#endif
