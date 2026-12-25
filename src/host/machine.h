#ifndef SHIP_HOST_MACHINE_H
#define SHIP_HOST_MACHINE_H

#include "wipe/config.h"
#include "wipe/demo.h"
#include <sys/types.h>
#include <SDL3/SDL.h>

typedef struct ClassicPresent ClassicPresent;

/* SDL drains independently of G's PAL replies and the window's present waits.
 * On Switch allow two fields plus one 10 ms device request before submission. */
#ifdef __SWITCH__
#define SHIP_AUDIO_QUEUE_MS 50
#elif defined(__ANDROID__)
#define SHIP_AUDIO_QUEUE_MS 24
#endif

/* Arrival times of the last few seconds' events, for a rate measured between
 * events rather than counted over a window. */
#define RATE_RING    256
#define RATE_SPAN_NS 4000000000ull
#define RATE_DEAD_NS 500000000ull

typedef struct { uint64_t ns[RATE_RING]; size_t n, at; } RateRing;

/* ---- the machines ------------------------------------------------------- */

enum { SRC_SPU, SRC_CD, SRC_XA, SRC_COUNT };
typedef enum { ROUTE_MUTE, ROUTE_STEREO, ROUTE_LEFT, ROUTE_RIGHT } Route;

/* Frames with the pad let go once the menu is up, so the picture parked on
 * is the menu and not the loading screen still being shown. */
#define MENU_SETTLE 20

typedef struct MachineThread MachineThread;

typedef struct {
    ClassicPresent *renderer;
    uint8_t *native;
    size_t native_cap;
    uint64_t motion, texture, epoch;
    uint32_t serial, width, height;
    unsigned scale, requested;
    double blend;
    ColourMode color;
    bool pal, dirty;
} ClassicCache;

typedef struct {
    const char *name;
    MachineKind kind;
    pid_t       pid;
    int         fd;
    MachineThread *thread;     /* G in this process, instead of pid and fd */
    LinkFrame   last;
    uint8_t    *rgb;
    size_t      rgb_cap;
    uint8_t    *video;
    size_t      video_cap;
    uint64_t    video_version;
    uint32_t    video_pitch;
    int         settle;        /* -1 until the menu is first seen */
    int         seam;          /* seams passed: the first menu, then every line and every menu after a race */
    DemoPart    part;
    uint32_t    race_k;        /* race frames since the line */
    bool        asked;
    uint32_t    sent;          /* port 0 low half, port 1 high half */
    uint32_t    input_delay;   /* controller sample from the previous field */
    bool        late_poll;     /* P's first pair of updates straddled an extra blank */
    LinkControllers controllers, delayed_controllers;
    bool        sent_race_actions, delayed_race_actions;
    LinkPhase   sent_phase;    /* where it was when `sent` was read */
    uint32_t    sent_screen;
    uint32_t    line_frame, line_clock;
    uint32_t    start_clock;   /* the race clock on race frame 0 */
    uint32_t    start_sounds;  /* E's sound updates on race frame 0 */
    uint32_t    start_updates; /* E's update samples on race frame 0 */
    uint32_t    restarts;      /* in-race restarts seen */
    bool        resuming;      /* in the first race frames after the last restart */
    uint32_t    resume_k;      /* the race frame the last restart's race began on */
    uint32_t    resume_clock[2]; /* the race clock then and on the next race frame */
    uint32_t    resume_sounds; /* E's sound updates on that next race frame */
    uint32_t    resume_updates; /* E's update samples on that next race frame */
    bool        catch_up;      /* runs the next turn as an extra field, the reference held */
    bool        wait;          /* parked the next turn, ahead of the reference's race clock */
    uint32_t    starts;        /* race session starts seen */
    DemoCursor  cursor;
    SDL_AudioStream *stream[SRC_COUNT];
    uint32_t    xa_rate, xa_serial;
#ifdef SHIP_AUDIO_QUEUE_MS
    struct {
        bool spu_primed;
        unsigned pending_underruns, underruns, clipped;
        int lead_us, min_us, max_us;
        float filtered_us, correction;
        uint64_t report_ns;
    } audio;
#endif
    SDL_Texture *texture;
    int         tex_w, tex_h;
    uint32_t    tex_display;   /* nonzero only for a reusable Classic race page */
    uint64_t    hash;          /* computed only for explicit picture verification */
    bool        hash_valid;
    ClassicCache *classic_rgb; /* Rendered RGB; LinkFrame dimensions stay native. */
    RateRing    frames, physics;
    uint8_t    *semantic;      /* the frame's semantic samples, last.semantic_bytes long */
    LinkPsxTick *psx;          /* optional guest probes, last.psx_count entries */
    int16_t    *pcm[SRC_COUNT]; /* the frame's sound per source, as the link sent it */
    LinkSpuWrite *spu_writes;  /* the frame's SPU writes, last.spu_writes long */
    uint8_t    *spu_state;     /* last.spu_state_bytes long */
    uint8_t    *scene;         /* last.scene_bytes long */
    LinkMenu    *menu;          /* output-resolution binding rows, game only */
    LinkRaceSetup race_setup;  /* last.race_setup, at the line of a live race */
    uint8_t    *race_ghost;
    char recording_name[LINK_RECORDING_NAME];
    size_t      race_ghost_cap;
    bool        entered;       /* race demo: reached the line */
    uint32_t    sent_dev;            /* dev: DEV_* bits sent with `sent` */
    uint32_t    unplug_delay;        /* dev: non-E DEV_UNPLUG bits from the previous field */
} Machine;

/* --compare off: a live pad stamped with G's clock (CPU ticks). */
typedef struct {
    uint64_t ticks;
    uint32_t pad, unplug;
    LinkControllers devices;
} HeldPad;
#define HELD_PADS 64u

#endif
