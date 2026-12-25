#ifndef SHIP_HOST_TURN_H
#define SHIP_HOST_TURN_H

#include "state.h"

typedef enum { TURN_PROCEED, TURN_SKIP, TURN_STOP } TurnResult;

/* Viewer and restore decisions, valid before input sampling. */
typedef struct {
    bool time_enabled;
    const Demo *viewer;
    const LinkFrame *last;
    uint32_t rewind_word;
    bool restore_start;
    bool viewing;
    bool restart_viewer;
    bool racing_now;
    bool watch_requested;
    const Demo *playback;
    bool playing;
    bool settings_available;
#ifdef SHIP_LAB
    uint64_t rewind_start;
    bool branch;
#endif
} PlaybackTurn;

/* The input sent to G and the values needed to record that same field. */
typedef struct {
    LinkSettings settings;
    uint8_t text[LINK_TEXT_KEYS];
    uint32_t menu_tap;
    bool action_menu;
    bool menu_hints;
    LinkInputMenu input_menu;
    uint32_t legacy_pad;
    uint32_t legacy_dev;
    LinkControllers legacy_controllers;
    uint32_t finishes;
    uint32_t recorded_word;
    bool blind_idle;
} FieldInput;

/* Per-machine routing for the initial request and the optional seam release. */
typedef struct {
    int met;
    bool lockstep;
    bool scene_publish;
    bool skip_view;
    bool classic_checkpoints;
    bool legacy_checkpoints;
    uint32_t scene_picture;
    bool capture_classic;
    bool parked[MAX_MACHINES];
    bool holding[MAX_MACHINES]; /* parked at its line: asked after the reference */
    bool release[MAX_MACHINES];
} DispatchPlan;

/* Scratch shared by the stages of one host turn. The producing stage writes
 * each value before use; render-only turns bypass input and worker payloads. */
typedef struct {
    Machine *ref;
    PlaybackTurn replay;
    FieldInput field;
    DispatchPlan dispatch;

#ifdef __SWITCH__
    int present_ready;
#endif
    uint64_t perf_mark;
    uint64_t decode_ns;
    bool escape_pressed;
    uint16_t watch_pressed;
#ifdef SHIP_TOUCH_PAD
    uint32_t touch_time_pressed;
#endif

    HostInputs inputs;
    bool hotkey[LINK_HOTKEYS];

    bool profiling;
    bool switchable;
    uint32_t classic_distance;
    bool use_r;
    bool use_classic;
    bool independent;
    bool scene_capture;

    LinkAdapters adapter_prompt;
    bool text_was;
    uint32_t music_sources;
    uint8_t disc_status;
    bool menu_back;
    bool in_menu;
    unsigned menu_port;
    bool capturing;

    bool shuttling;
    bool fast;

    bool live_solo;
    bool live_decoupled;
    bool live_solo_r;
    bool replay_rate;
    unsigned race_steps;
    bool paced;
    bool race_sync;
    uint64_t turn_ns;
    bool keyboard_step;
    bool force_present;
    bool dragging;
    bool advance;
    bool race_sample;
    bool capture_frame;
    bool final_frame;
    bool demo_finished;
    bool overlapping;
    bool display_paced;
    uint64_t present_period;
    uint64_t blend_ns;
    unsigned draws;
    bool sparse_classic;
    int classic_limit;
    unsigned classic_raster;
    uint64_t sample_ns;
    const Machine *sim;
    bool seek_sample;
    bool was_menu;
    bool menu_picture;
    bool menu_changed;
    uint32_t previous_scene;
    int16_t previous_offset[2];
    bool reduce_lag;
    bool poll_gamepads;
    uint64_t request_ns;
    uint32_t e_digital;

    LinkControllers controllers;
    uint32_t live;
} HostTurn;

#endif
