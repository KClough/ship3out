#ifndef SHIP_MUSIC_SETUP_H
#define SHIP_MUSIC_SETUP_H

#include <SDL3/SDL.h>
#include "wipe/link.h"
#include "modern/music_source.h"

/* A Remove Music row: a copy, a linked folder, a subfolder or a track. Its name is
 * the entry's path[start, end); the path up to `end` is what removing it removes. */
typedef struct {
    uint32_t entry, start, end;
    bool track;
} MusicRow;

typedef struct {
    const char *assets;
    uint32_t event, revision;
    uint8_t status;
    char *folder;            /* Add: the chosen folder. Remove: the path being confirmed */
    bool zip;
    bool copy, os_file_picker, inside, removed; /* inside: browsing a copy or linked folder, not the list of them */
    SDL_AtomicInt result;
    SDL_Thread *worker;
    LinkMusicPicker picker;  /* the rows M draws; count is 0 while closed */
    char directory[4096];    /* Add: the browsed folder with a trailing '/', empty after the system picker.
                              * Remove: the browsed path, as `folder` names them */
    char *folder_focus;      /* Add: child to refocus after listing its parent. */
    char **entries;          /* SDL_GlobDirectory's block; the first `folders` are subfolders */
    ShipMusicEntries added;  /* Remove Music's tracks, while picker.removing */
    const char *place;       /* the browsed linked folder in `added`, NULL for a copy */
    MusicRow *rows;          /* Remove: the `folders` rows below the actions */
    size_t folders, top, folder_selected, folder_top; /* folder_*: the list row a confirmation came from */
    unsigned actions;        /* rows above the subfolders */
} MusicSetup;

void music_setup_init(MusicSetup *, const char *assets, bool os_file_picker);
void music_setup_command(MusicSetup *, SDL_Window *, LinkInputCommand);
bool music_setup_event(MusicSetup *, const SDL_Event *);
uint32_t music_setup_state(MusicSetup *);
void music_setup_close(MusicSetup *);

#endif
