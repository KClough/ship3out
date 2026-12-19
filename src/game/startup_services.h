/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_STARTUP_SERVICES_H
#define SHIP_GAME_STARTUP_SERVICES_H
#include "controller.h"
#include "disc.h"
#include "resident_game.h"
#include "sound_init.h"
#include <libcd.h>

typedef struct {
    ShipControllerPoll *poll;
    ShipFrame *frame;
    int32_t height;
    uint16_t *previous_buttons;
} ShipMovieInput;
/* 80116760. G-only: unrecognized pad kinds retain previous_buttons. */
int32_t ship_movie_input(ShipMovieInput *, int32_t frame, int16_t *x, int16_t *y);
/* 80117fd0. Four-byte size prefix; payload has native pointer alignment. */
void *ship_movie_allocate(ShipResidentPool pools[3], int32_t bytes);
/* 80118ea4 / 80137ed8. Manifest-backed lookup and retail TOC adjustment. */
void ship_movie_sectors(const ShipDisc *, const char *name, int32_t *start, int32_t *end);
int32_t ship_movie_toc(ShipDisc *, CdlLOC *, int32_t *count);
typedef struct {
    ShipSoundState *sound;
    int32_t *sample_map;
    int16_t (*current)[2], (*target)[2];
    uint32_t *random;
    uint8_t mode;
    void *allocation_records;
    uint8_t *const *samples;
} ShipSoundStartup;
/* Decode the same resident and circuit VAG tables without uploading samples. */
void ship_sim_resident_samples(ShipSoundState *, int32_t sample_map[64], uint8_t *const *samples);
void ship_sim_race_samples_load(ShipSoundState *, int32_t sample_map[64]);
/* 801361ac. Live resource stack and real SDK sample release/upload. */
void ship_race_samples_load(ShipSoundState *,int32_t sample_map[64]);
/* 801362a8. Real SDK initialization and resident sample uploads. */
void ship_sound_startup(ShipSoundStartup *);
#endif
