#ifndef SHIP_HOST_STATE_H
#define SHIP_HOST_STATE_H

#include "machine.h"
#include "player.h"
#include "profile_types.h"
#include "../cli.h"
#include "../host_input.h"
#include "../menu_touch.h"
#include "../osd.h"
#include "../psx_compare.h"
#include "../r/r_gpu.h"
#include "wipe/semantic.h"
#ifndef __EMSCRIPTEN__
#include "../disc_source.h"
#include "../music_setup.h"
#endif
#ifdef SHIP_RELEASE
#include "../update/host.h"
#endif
#include "devices.h"
#include "gpu_types.h"
#include "wipe/dev.h"
#ifdef SHIP_LAB
#include "../lab/harness_types.h"
#define HOST_DEV(host, field) ((host)->dev->field)
#define HOST_LAB_ACTIVE(player) ((player)->lab != NULL)
#define HOST_LAB(player, field) (HOST_LAB_ACTIVE(player) && (player)->lab->field)
#else
#define HOST_DEV(host, field) 0
#define HOST_LAB_ACTIVE(player) 0
#define HOST_LAB(player, field) 0
#endif
#include "capture_types.h"

enum { REF = 0, MAX_MACHINES = MACHINE_COUNT };

/* A ticket reserves the current decoded bank, not a second copy. The
 * worker may fill the reply pipe, but only receive() can replace it. */
typedef struct {
    bool ready;
    uint64_t blend_ns, period, due_ns;
} PresentTicket;

typedef struct {
    size_t gamepad_slots;
    HostGamepad gamepads[LINK_PAD_SLOTS];
    HostRoute route;
    HostKeyboards keyboards;
    bool keyboard_last[2];
    bool hotkey_held[LINK_HOTKEYS];
    uint32_t hotkey_release; /* hotkeys that must be let go before they act again */
    MenuRepeat menu_held_repeat;
    uint64_t step_repeat[LINK_HOTKEYS];
#ifdef SHIP_TOUCH_PAD
    TouchPad touch_pad;
#endif
    InputRoute menu_route;
    HostCapture capture;
    bool capture_consumed;
    SDL_Scancode blocked_key;
    unsigned keyboard_steps;
    uint16_t escape_button;
    bool system_back_pending;
    MenuTouch menu_touch;

    bool text_mode; /* G has a text field up: SDL text input is on */
    TypedKeys typed;
} HostControls;

typedef struct {
    uint64_t next_frame_ns;
    uint64_t field_period;
    uint64_t event_ticks;
    uint64_t event_ns;
    uint64_t next_present_ns;
    uint64_t refresh;
#ifdef __EMSCRIPTEN__
    unsigned web_frame_seen;
#endif
    RFpsMode r_fps;
    bool r_paced;
    bool r_sync_requested;
    bool r_vsync;
    bool r_menu_pacing;
    unsigned r_catchup_fields;
    uint64_t draw_cost_ns;

    PresentTicket ticket;
    bool pipeline;
#ifdef __ANDROID__
    Uint32 android_frame_event;
    uint64_t android_frame_ns;
    float android_rate;
    bool android_rate_set;
    uint64_t hint_start;
    uint64_t hint_wait;
#endif
} HostTiming;

typedef struct {
    int classic_cell;

    int focus;
    int r_machine;
    Machine *classic_output;
    const Machine *classic_picture;
    Machine *scene_source;
    DecodedScene r_scene;
    DecodedScene *frozen;
    DecodedScene *pending_bank;
    RSample r_sample;
    ClassicCache classic_cache;
    DecodedScene *classic_scene;
    bool solo_r;
    bool requested_r;
    bool save_presentation;
    bool announce_switch;
    bool changing_bank;
    uint32_t glow_seed;
    uint64_t renderer_notice;
    bool r_traced;
    bool r_diagnostic;

    SDL_Window *window;
    SDL_GPUDevice *gpu;
    SDL_Renderer *renderer;
    RGpu *r_gpu;
    GpuAdapter adapters[GPU_ADAPTERS_MAX];
    unsigned adapter_count;
    int selected_adapter;
    int r_texture_limit;

    int scene_machine;
    unsigned r_clamped_request;
    int race_source_w;
    int race_source_h;
    bool box_unavailable;
} HostDisplay;

typedef struct {
    char screenshots[1024];
    const char *shot_dir;
    const char *desync_dir;

    bool starts_bad;
    const char *audit_path;
    FILE *audit;
    uint64_t physics_ns;
    uint64_t physics_steps;
    uint32_t sample_crc;
    bool compare_psx;
    const char *comparison;
    uint32_t mirror_samples[SEM_AT_COUNT];
    uint32_t mirror_crc;
    uint32_t mirror_presents;
    bool check_classic;
    ClassicComparison classic_stats;
    const char *pattern;
    const char *draw_count;
    uint32_t sampled_scene;
    unsigned dropped;
    unsigned repeated;
    bool recreated;
    RetainedProbe *probe;
    uint32_t r_fields[3];
    uint32_t r_largest;
    uint32_t r_dropped;
    uint32_t r_shot_frame;
    uint32_t r_drawn_frame;
    uint64_t r_record_ns;
    uint64_t r_projection;
    uint64_t r_draw_ns;
    uint64_t r_bytes;
    uint64_t r_scene_rgb_bytes;

    bool shot_failed; /* Keep playing and attempt the remaining scheduled shots. */
    RateRing pictures[VIEW_CELLS_MAX];
    uint32_t displayed[VIEW_CELLS_MAX];
    uint64_t last_race_present;
    OsdMode presented_osd;
    uint64_t profiled_gpu_frame;

    uint32_t compared[MAX_MACHINES];
    uint32_t different[MAX_MACHINES];
    uint32_t last_different[MAX_MACHINES];
    /* Per-candidate episodes share one sequence of screenshot numbers. */
    unsigned desyncs[MAX_MACHINES];
    unsigned desync_episodes;
    uint32_t desync_from[MAX_MACHINES];
    bool picture_diverged[MAX_MACHINES];
    /* Exclude menus and the loading screen until racing pictures resume. */
    bool menu_up[MAX_MACHINES];
    bool loading_up[MAX_MACHINES];
    uint32_t checks_seen[MAX_MACHINES];
    uint32_t checks_bad[MAX_MACHINES];
    uint32_t checks_menu[MAX_MACHINES];
    Semantic *semantic[MAX_MACHINES];
    bool semantic_any;
    char default_desync_dir[1024];
    PsxComparison *psx;
    ClassicComparison psx_pixels;
    unsigned pal_scanouts;
    PerfCapture perf;
    uint64_t perf_replies;
} HostDiagnostics;

/* Fixed by the session plan. Renderer switches do not change worker roles. */
typedef struct {
    int count;
    int e_machine;
    int p_machine;
    bool pair;
    bool game_only;
    bool solo_game;
    unsigned pad_count;
    bool dual_scene;
    int sim_machine;
    bool mirror_r;
    bool check_mirror;
    bool sparse_mirror;
    bool no_renderer;
} HostTopology;

/* One session owns the workers and their backing storage. Pointers into this
 * object stay valid until shutdown; never move it after configuration. */
typedef struct {
    HostPlayback player;
    HostControls controls;
    HostTiming timing;
    HostDisplay display;
    HostDiagnostics diag;

    Cli cli;
    Config cfg;
    VideoProfile *classic;
    VideoProfile *r_profile;
    VideoProfile *profile;
    bool turbo;

#ifdef SHIP_LAB
    Dev *dev;
#endif
    char exe[1024];
    Machine machines[MAX_MACHINES + 1];
    HostTopology topology;
    HeldPad held[HELD_PADS];
    unsigned held_n;

    const char *card;
    char card_dir[1024];
    char card_file[2][1070];

#ifndef __EMSCRIPTEN__
    bool has_game;
    DiscSession disc;
    bool read_only_assets;
#endif

#ifdef SHIP_RELEASE
    StartupUpdate update;
    bool update_supported;
#endif
#ifndef __EMSCRIPTEN__
    MusicSetup music_setup;
#endif
    unsigned long frames;
    unsigned long race_samples;
    unsigned long player_substeps;
    bool running;
    bool failed;
    bool paused;
    bool step;
    OsdMode osd_mode;
    Osd osd;
} Host;

#endif
