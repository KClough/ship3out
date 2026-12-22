#ifndef SHIP_TIME_TRIAL_H
#define SHIP_TIME_TRIAL_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "recording.h"
#include "frontend_language.h"

typedef struct { int32_t clock, position[3], section; int16_t angle[3]; uint16_t phase; } ShipTrialPose;
typedef struct ShipTrialCopy {
    struct ShipTrialCopy *next;
    bool poses, card;
    char path[];
} ShipTrialCopy;
typedef struct {
    ShipTrialCopy *copies;
    uint64_t contents;
    int32_t clock;
    uint8_t track, speed, ship;
    bool detached;
} ShipTrialFile;
enum { SHIP_TRIAL_DELETE_CLOSED, SHIP_TRIAL_DELETE_NO, SHIP_TRIAL_DELETE_YES };
enum { SHIP_TRIAL_JUMP = 5 };
typedef struct {
    uint8_t header[256];
#ifdef SHIP_PSX
    uint8_t *image; /* Selected card ghost, not the racer's local replay. */
#else
    uint8_t image[16384];
#endif
    ShipTrialFile *files;
    size_t count, selected, focus;
    unsigned delete_choice;
    uint8_t track, speed, ship;
    ShipTrialPose *poses;
    size_t pose_count, cursor;
    bool loaded, detached, retail_controls;
    ShipFrontendNotice notice;
} ShipTrial;
void ship_trial_list(ShipTrial *trial);
void ship_trial_close(ShipTrial *trial);
bool ship_trial_load(ShipTrial *trial);
void ship_trial_delete(ShipTrial *trial);
/* Validate the standard image and poses received with a self-contained race demo. */
bool ship_trial_import(ShipTrial *trial, bool detached);
void ship_trial_restore(const ShipTrial *trial, Recording *remote);
#endif
