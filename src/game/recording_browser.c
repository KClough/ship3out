#include "recording_browser.h"
#include "wipe/demo.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int newest_first(const void *a, const void *b)
{
    const ShipRecordingFile *left = a, *right = b;
    if (left->modified != right->modified) return left->modified > right->modified ? -1 : 1;
    return strcmp(right->name, left->name);
}

void ship_recording_browser_close(ShipRecordingBrowser *browser)
{
    free(browser->files);
    *browser = (ShipRecordingBrowser){0};
}

void ship_recording_browser_list(ShipRecordingBrowser *browser)
{
    ship_recording_browser_close(browser);
    browser->open = true;
    const char *directory = getenv("SHIP3OUT_RECORDINGS");
    DIR *dir = opendir(directory);
    if (!dir) return;
    size_t capacity = 0;
    for (const struct dirent *item; (item = readdir(dir));) {
        char path[1024 + LINK_RECORDING_NAME];
        struct stat st;
        LinkRaceSetup race;
        if (!demo_recording_path(path, sizeof path, directory, item->d_name) ||
            stat(path, &st) || !S_ISREG(st.st_mode) || !demo_race_preview(path, &race)) continue;
        if (browser->count == capacity) {
            size_t next = capacity ? capacity * 2 : 16;
            ShipRecordingFile *files = realloc(browser->files, next * sizeof *files);
            if (!files) {
                browser->notice = PORT_FE_RECORDING_LIST_ERROR;
                break;
            }
            browser->files = files;
            capacity = next;
        }
        ShipRecordingFile *file = &browser->files[browser->count++];
        *file = (ShipRecordingFile){
            .modified = st.st_mtime, .mode = race.mode, .league = race.league,
            .speed = race.speed, .track = race.track, .team = {race.team[0], race.team[1]},
        };
        strcpy(file->name, item->d_name);
    }
    closedir(dir);
    if (browser->count) qsort(browser->files, browser->count, sizeof *browser->files, newest_first);
}

void ship_recording_browser_delete(ShipRecordingBrowser *browser)
{
    const size_t selected = browser->selected;
    char path[1024 + LINK_RECORDING_NAME];
    const bool removed = demo_recording_path(path, sizeof path, getenv("SHIP3OUT_RECORDINGS"),
                                             browser->files[selected].name) && remove(path) == 0;
    ship_recording_browser_list(browser);
    if (browser->count) browser->focus = browser->selected = selected < browser->count ? selected : browser->count - 1;
    browser->notice = removed ? PORT_FE_RECORDING_DELETED : PORT_FE_RECORDING_DELETE_ERROR;
}
