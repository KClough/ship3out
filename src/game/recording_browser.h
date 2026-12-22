#ifndef SHIP_RECORDING_BROWSER_H
#define SHIP_RECORDING_BROWSER_H

#include "wipe/link.h"
#include "frontend_language.h"
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

typedef struct {
    char name[LINK_RECORDING_NAME];
    time_t modified;
    unsigned mode, league, speed, track, team[2];
} ShipRecordingFile;

typedef struct {
    ShipRecordingFile *files;
    size_t count, selected, focus;
    unsigned delete_choice;
    bool open, request;
    ShipFrontendNotice notice;
} ShipRecordingBrowser;

void ship_recording_browser_list(ShipRecordingBrowser *browser);
void ship_recording_browser_close(ShipRecordingBrowser *browser);
void ship_recording_browser_delete(ShipRecordingBrowser *browser);

#endif
