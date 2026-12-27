#ifndef SHIP_CLI_H
#define SHIP_CLI_H

#include "wipe/config.h"
#include "wipe/demo.h"

typedef struct { uint32_t lo, hi; } FrameRange;

#ifdef SHIP_VIDEO
extern int video_width, video_height;
#endif

typedef struct {
    const char *config, *data_dir, *recordings_dir;
    const char *r_backend;
    const char *import_image, *play_image, *psx_disc, *record, *replay;
#ifdef SHIP_LAB
    const char *lab, *lab_trace, *dev_fifo;
#endif
    const char *shot, *shot_dir, *desync_dir, *perf_csv;
    FrameRange *ranges;
    size_t range_count;
    unsigned long frames;
    unsigned race_view;
    uint32_t replay_race;
    bool no_save, isolated, headless, print_config, list_adapters;
    bool verbose, g_process, os_file_picker, legacy, no_verify, decoupled;
    Demo *recorded; /* --replay-settings: loaded before video overrides */
} Cli;

/* Returns -1 to launch, otherwise the exit status. The caller frees ranges. */
int cli_parse(Cli *cli, Config *cfg, int argc, char **argv);

#endif
