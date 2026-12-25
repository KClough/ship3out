/* Game entry: retail main 80116128 on one machine thread.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_MAIN_H
#define SHIP_GAME_MAIN_H
#include "controller_driver.h"
#include "display.h"
#include "executable_data.h"
#include "frame.h"
#include "frame_present.h"
#include "racer_runtime.h"
#include "racer_projection.h"
#include "loading_screen.h"
#include "game_race.h"
#include "hud_widgets.h"
#include "frontend_race.h"
#include "sound_engine.h"
#include "sound_music.h"
#include "music_playlist.h"
#include "control_map.h"
#include "startup_assets.h"
#include "startup_services.h"
#include "text_resources.h"
#include "nfe_runtime.h"
#include "race_session.h"
#include "challenge_result.h"
#include "port_settings.h"
#include "text_input.h"
#include "motion_step.h"
#include "race_schedule.h"
#ifndef SHIP_PSX
#include "race_reports.h"
#endif
#include "wipe/scene.h"

/* Retail temp heap 80010000..800e2d00 (its 80053dc8 prefix holds startup
 * data) is 844 KiB; retail main heap 801eebcc..801fec00 is 64 KiB. Native
 * records and packets are wider (a race's FT4 pools alone outgrow the retail
 * span) and native has no 2 MB map, so both are sized generously. The temp
 * heap's extra 128 KiB holds PAL 2X-8X's wider event ring (effects.h). */
#ifndef SHIP_HEAP_TEMP_OVERRIDE
enum {
#ifdef SHIP_PSX
    /* The CD window grows from the front, opposite resident course data.
     * Both frame pages live in the main heap, including split play. */
    SHIP_GAME_TEMP_BYTES = 0xa4000,
    SHIP_GAME_MAIN_BYTES = 0x4e000,
#else
    SHIP_GAME_TEMP_BYTES = 0x220000,
    SHIP_GAME_MAIN_BYTES = 0x400000,
#endif
};
#else
/* A small target (the DS) sizes both heaps from its measured peaks. */
enum {
    SHIP_GAME_TEMP_BYTES = SHIP_HEAP_TEMP_OVERRIDE,
    SHIP_GAME_MAIN_BYTES = SHIP_HEAP_MAIN_OVERRIDE,
};
#endif

typedef struct {
    ShipOrderingTag ot[2][1074];
    uint8_t packets[2][81920];
} ShipBootPages;

/* The console reuses the course arena for CD transfers. */
typedef struct {
#ifdef SHIP_PSX
    uint8_t *temp_heap;
    uint32_t temp_bytes;
#else
    _Alignas(16) uint8_t temp_heap[SHIP_GAME_TEMP_BYTES];
    _Alignas(16) uint8_t main_heap[SHIP_GAME_MAIN_BYTES];
#endif
} ShipGameHeaps;

struct ShipGame;
typedef void (*ShipDrawAudit)(const struct ShipGame *, const char *stage, bool entering);

#ifdef SHIP_LAB
/* Optional native replay trace, sampled after pad selection and calibration. */
typedef struct {
    uint64_t pad[2];
    uint32_t brakes;
    int32_t polls;
    unsigned latch;
} ShipInputAudit;
#endif

/* Supplied by the interactive application. The simulator has no host. */
typedef struct {
    ShipDisplay display;
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    ShipBootPages boot;
#endif
    ShipFrame frame;
    ShipFramePresentation presentation;
    ShipControllerDriver controller;
    ShipResourceRuntime resources;
    ShipLoadingScreen loading;
    OT_TYPE *resource_tables[2];
    uint8_t view_status[2];
    ShipFontResources fonts;
    POLY_FT4 text_packets[SHIP_TEXT_PACKETS];
    ShipRenderer renderer;
    ShipGameRenderer game_renderer;
    ShipFrontendRuntime frontend;
    _Alignas(8) uint8_t spu_records[129 * 8];
    uint8_t *texture_images[400];
    ShipHudQuads hud_quads;
    ShipRaceVisual race_visual;
    ShipRaceSignals signals;
#if SHIP_SCENE_RECORDER
    ShipSceneSignals scene_signals;
    ShipFullEffects full_storage;
#endif
    ShipDrawAudit audit;
#ifdef SHIP_LAB
    ShipInputAudit *input_audit;
#endif
} ShipGameHost;

typedef struct ShipGame {
    ShipGameHost *host;
    ShipGameHeaps *heaps;
    ShipRaceSession session;
    ShipViewport views[3][2]; /* local players and overlay, two page identities */
    bool fixed_race; /* explicit detached timing policy */
    /* Disc-backed files replace CdInit and the CD callbacks. */
    char root[1024];
    ShipFiles files;
    ShipDisc disc;
    ShipExecutableData executable;

    ShipControllerPoll poll;
    ShipRaceClock race_clock; /* saved alongside the input latch in race_memory */
#ifndef SHIP_PSX
    ShipRaceReports reports;
#endif
    ShipControlMap controls;
    bool immediate_race_input;
    ShipMotionStep motion_step;
    uint32_t physics_steps; /* completed race physics steps since the last host request */
    unsigned presentation_steps; /* can lead the camera even for a PAL-only recording */
    uint16_t motion_players; /* ships that actually took the first substep */
    uint16_t motion_held;    /* of those, players the countdown held at the update's start */
    uint16_t motion_ai;      /* AI ships that took it */
    uint32_t motion_weapons; /* weapon records whose PAL update flew phase 0 */

    ShipSoundState sound;
    uint8_t *samples[65];
    ShipSoundSpatial spatial;
    ShipSoundGeometry sound_geometry;
    ShipSoundEngine sound_engine;
    uint32_t sound_random;
    uint8_t sound_mode;
    ShipMusicSelection music;
    ShipMusicPlaylist playlist;
    unsigned *shuffle_order, shuffle_capacity, shuffle_remaining;
    unsigned music_folder, shuffle_folder, saved_music_folder;
    unsigned music_extended, saved_music_extended;
    unsigned music_track, music_mode;
    /* 8018f034/8018f094: adjusted music TOC and its count. */
    CdlLOC music_toc[101];
    int32_t music_toc_count;
    ShipBiosRandom bios_random;
    uint32_t random_master;    /* 80173a90: persisted master seed */
    int32_t random_pickup;     /* 80173a98: independent pickup stream */
    int32_t random_query;      /* 80173a8c: mixed into 80104a1c/48/74 */
    int32_t clip_width, clip_height; /* 80173a9c/80173aa0 */
    /* Main's stack roster entry (801fff10), published through 801d1b7c. */
    RosterEntry entry;
    /* 801d1b80: MainFeLoop's result, 8012268c's mode (0 after a race pick). */
    int32_t frontend_result;
    /* Persisted challenge result, scores and tallies (8018ad40, 8017c484, 8018ad64). */
    ChallengeResult challenge;
    uint32_t challenge_scores[16];
    uint8_t challenge_tallies[0x24], league[0xac];

    /* Persistent startup resources (80104ac4, 8012482c). */
    QuadTextureResource *texture_table[(0x801a5810 - 0x801a4b90) / 4];
    TexturePositionPair alternate_palettes[60];
    RandomEntry random_entries[32];
    EventScript droid;
    ShipTextureStore textures;
    ShipTextureBatch texture_batch;
    ShipHudResources hud;
    ShipStartupModels models;
    ShipAnimationAssets animations;
    ShipStartupAssets assets;

    Gte sim_gte;                /* Race arithmetic; never projection or particle scratch. */
    Gte view_gte;               /* Authored player visibility, independent of the output lens. */
    Gte gte;                    /* SDK, resource construction and presentation. */
    Gte *previous_gte;
    ShipHudFlash hud_flash;
    ShipRacerRuntime racers;
    ShipLanguageResources language;
    int32_t display_mode;
    int32_t movie_start[5], movie_end[5];
    uint16_t movie_buttons;     /* 801d1b84: movie skip edge history */
    int32_t text_shade;          /* 80173f9c */
    /* Frontend record colour cursor 8017be9c. */
    uint32_t record_color;
    ShipGameRace race;
    ShipPortSettings port_settings;
    /* A race demo resumes via the normal pause exit, never by sending menu buttons.
     * `updates` counts the pause updates within this ask, `resumed` is its exit. */
    struct {
        bool blind, watching, director, hide_hud, hide_music_title, practice;
        bool save_requested, save_offered;
        bool native_replay, replay_requested;
        uint32_t save_status;
        uint32_t updates;
        LinkRaceResume resume, resumed;
    } race_menu;
    ShipTextInput text;         /* typed keys an editor has not taken yet */
} ShipGame;

/* Audit both sides of the handoff and individual producers inside draw.
 * Bodies must not exit early. */
#if defined(SHIP_NO_DISPLAY) || defined(SHIP_PSX)
#define SHIP_EMIT(g, label, ...) do { __VA_ARGS__; } while (0)
#else
#define SHIP_EMIT(g, label, ...) do { \
    const ShipGame *const source_ = (g); \
    const ShipDrawAudit audit_ = source_->host ? source_->host->audit : NULL; \
    if (audit_) audit_(source_, label, true); \
    __VA_ARGS__; \
    if (audit_) audit_(source_, label, false); \
} while (0)
#endif

/* The standalone link has no packet producers. In the application the
 * visual owner also determines whether this update records a picture. */
static inline bool ship_game_capturing(const ShipGame *game)
{
#ifdef SHIP_NO_DISPLAY
    (void)game;
    return false;
#else
    return game->race.visual != NULL;
#endif
}

static inline ShipFullEffects *ship_game_full_effects(const ShipGame *game)
{
    return game->race.signals ? game->race.signals->full_effects : NULL;
}

/* One latched logical input per player. Source storage need only survive
 * the call: decoding and edge detection belong to the simulation. */
typedef struct {
    const uint8_t *pad[2];
    uint16_t brakes[2];
    int32_t polls;
} ShipRaceInput;

typedef enum { SHIP_RACE_STAY, SHIP_RACE_LEAVE, SHIP_RACE_RESET } ShipRaceExit;
typedef struct {
    ShipRaceExit exit;
    bool running, substep_actions, finished, classified;
} ShipRaceTick;

/* No waiting or submission in these calls. The host supplies the clock at
 * the two retail sampling boundaries, which can straddle a controller poll. */
void ship_game_race_begin_tick(ShipGame *);
bool ship_game_race_controls(ShipGame *, const ShipRaceInput *);
ShipRaceTick ship_game_race_tick(ShipGame *, int32_t (*clock)(ShipGame *));
bool ship_game_race_can_step(const ShipGame *);
typedef enum { SHIP_STEP_SKIP, SHIP_STEP_SAMPLE, SHIP_STEP_CAMERA, SHIP_STEP_MOTION } ShipRacePhase;
ShipRacePhase ship_game_race_phase(const ShipGame *, const ShipRaceTick *);
void ship_game_race_clear_delay(ShipGame *);
bool ship_game_race_frame(ShipGame *, ShipRaceTick *);
#ifdef SHIP_PSX
bool ship_game_race_complete(ShipGame *, bool skip_scene, void (*before_submit)(unsigned), unsigned update);
#else
struct ShipRaceOutput;
ShipRaceCommit ship_game_race_plan(const ShipGame *, unsigned update, unsigned early, ShipRaceBoundary);
bool ship_game_race_complete(ShipGame *, const struct ShipRaceOutput *, ShipRaceCommit);
bool ship_game_race_present(ShipGame *, bool skip_scene, ShipRaceCommit);
#endif
int32_t ship_game_race_clock(ShipGame *);

static inline bool ship_game_race_substep_actions(const ShipGame *game)
{
    return game->fixed_race && game->motion_step.count > 1 &&
           game->immediate_race_input && game->race.playback_mode == 1 && !game->frontend_result;
}

const char *ship_settings_title(const ShipGame *, ShipSettingsPage);
void ship_game_step_language(ShipGame *, int direction, bool paused);
ShipSettingsAction ship_port_settings_input(ShipGame *, ShipSettingsPage, const ShipMenuInput *, bool paused);
void ship_port_settings_draw(const ShipGame *, ShipSettingsPage, ShipExtendedTextRenderer *, const ShipMenuText *pause);
void ship_port_settings_hint(const ShipGame *, ShipExtendedTextRenderer *, bool paused, int x, int y, int color);

bool ship_game_save_exists(void);
ShipSaveStatus ship_game_save(ShipGame *game, bool write);
void ship_game_autoload(ShipGame *game);
#ifndef SHIP_PSX
#ifndef SHIP_DS
/* With frontend.card_auto: the card save carries only the player names and
 * progress; its settings stay as they were, or as retail defaults in a new
 * save. ship_game_card_defaults takes those defaults before ship3out.cfg's
 * options apply; the first front end loads the save; ship_game_autosave
 * writes it whenever names or progress change. False when a write failed. */
void ship_game_card_defaults(const ShipGame *game);
#endif
bool ship_game_autosave(const ShipGame *game);
#endif

/* Opens `assets` (manifest.txt and files/) and applies retail initialized
 * data. The game must stay at this address: frame and controller bind it. */
bool ship_game_open(ShipGame *game, ShipGameHost *host, const char *assets);
/* With image, use it instead of extracted assets. Takes ownership and clears
 * *image even on failure. For this case assets may be NULL. */
bool ship_game_open_source(ShipGame *game, ShipGameHost *host, const char *assets, ShipDisc *image);
void ship_game_close(ShipGame *game);
/* Main through language selection, before the first boot movie (80115f34).
 * Starts the G clock's audio with CD-DA; music_seed 0 uses the PAL counter. */
void ship_game_boot(ShipGame *game, uint32_t music_seed);
/* Direct STR/XA files, native VLC/MDEC and PAL presentation (80115f34). */
extern const char *const ship_movie_names[5];
int32_t ship_game_movie(ShipGame *game, unsigned index);
/* HITOMI explicitly requests both reward clips in frontend framing. */
void ship_game_movie_cheat(ShipGame *game);
/* 80115d1c: in-race movie framing and restoration of both retained quad banks. */
int32_t ship_game_reward_movie(ShipGame *game, unsigned index);
/* Main after the boot movies up to the first frontend call (801179b8).
 * The SIO link driver (80113c5c, 80115730's 8016192c) has no PC port and is
 * not installed; the CD path table (800f8444) is replaced by ShipFiles. */
void ship_game_startup(ShipGame *game);
/* 80115730's session state; the PC port does not install the SIO driver. */
void ship_game_session_reset(void);
/* Refresh the resource runtime from the live frame owner before using it. */
ShipResourceRuntime *ship_game_resources(ShipGame *game);
/* The frontend call (801179b8) up to MainFeLoop (800dc0b0). NFE code is
 * linked natively; MainFeLoop still consumes NFE.PB's resource entries. */
void ship_game_frontend_open(ShipGame *game);
/* MainFeLoop's startup through its page-bank construction (800d5b54). */
void ship_game_frontend_begin(ShipGame *game);
/* Rebuilds the same page bank after language selection without reloading assets. */
void ship_game_frontend_pages_refresh(ShipGame *game);
void ship_game_frontend_apply_controls(ShipGame *, const uint8_t *bindings);
/* Continues MainFeLoop through its textures, pad sample, icons, text and
 * editable controls; leaves the resource/scene/sound finish to its caller. */
void ship_game_frontend_assets(ShipGame *game);
/* Completes MainFeLoop initialization; the next step is its first frame. */
void ship_game_frontend_finish(ShipGame *game);
/* Native track selection and decoded playback; no CD-ROM transport. */
void ship_game_music_update(ShipGame *game);
void ship_game_music_reload(ShipGame *game, const char *assets);
unsigned ship_game_music_selected(const ShipGame *game);
void ship_game_music_select(ShipGame *game, unsigned track);
void ship_game_music_label(const ShipGame *, unsigned track, ShipMusicLabel kind, char *text, size_t size);
/* "ARTIST - TITLE", or the title alone for a track without an artist. */
void ship_game_music_song(const ShipGame *, unsigned track, char *text, size_t size, bool uppercase);
bool ship_game_music_choose(ShipGame *, const ShipMenuInput *);
/* 801380cc: four gain steps, pause CD-DA and restore the gain after PAL waits. */
void ship_game_music_fade(ShipGame *game);
/* First frame through input, names and availability, before menu drawing. */
void ship_game_frontend_poll(ShipGame *game);
void ship_game_frontend_prepare_input(ShipGame *game);
/* 800d4d04: the current screen's drawer, item list and legend (800c7908).
 * Screens without a native drawer abort. Input and frame submission remain
 * explicit caller operations. */
void ship_game_frontend_draw(ShipGame *game);
/* MainFeLoop's per-frame navigation, confirm/cancel, start-screen and
 * attract accounting, including the attract movie and the demo-race exit.
 * Screen handlers not yet native abort. */
void ship_game_frontend_input(ShipGame *game);
/* The page selections 800c05b0/800c066c read (mode and track). */
ShipFrontendSelection ship_game_frontend_selection(const ShipFrontendMenuPage *pages);
/* MainFeLoop's fade step, real draw/present queue and card-poll counter. */
void ship_game_frontend_present(ShipGame *game);
/* MainFeLoop's exits: the normal one (loading transition, calibration,
 * texture release and five PAL waits) and the attract demo race's entry
 * setup (random course pick, grid and unlock-gated course advance). */
void ship_game_frontend_end(ShipGame *game);
/* 8012268c through its archived circuit/face-slot resource consumption. */
void ship_game_race_resources(ShipGame *game);
/* The 800fd484 owners as retail's globals bind them (ships, grid, challenge,
 * championship, settings and race limits); phase and link status are copies
 * the caller publishes back when the callee changes them. */
ShipRaceSetup ship_game_race_owners(ShipGame *game);
/* 8012268c's models, markers, lap/grid and initial controls, before trails. */
void ship_game_race_build(ShipGame *game);
/* 80145744: racer reset rings, glow state and mutable trail meshes. */
void ship_game_race_trails(ShipGame *game);
/* 80154484..800efee4: weights/spawns, pad sync, recording and rescue droids. */
void ship_game_trial_save(ShipGame *game);
void ship_game_trial_pose(ShipGame *game, unsigned phase);
void ship_game_race_begin(ShipGame *game);
/* 801406c4: weather/backdrop, debris/trail rings, events, particles, trail order. */
void ship_game_race_scene(ShipGame *game);
/* 800f8464..800edec0: birds, racer clones, texture banks, output list,
 * camera routes, loading end, frame mask/buffers, clip extents and dither. */
void ship_game_race_setup(ShipGame *game);
/* 80124954: release race resources and restore persistent menu ownership. */
void ship_game_race_unload(ShipGame *game);
void ship_game_race_leave(ShipGame *game, bool reset_session);
/* Drain the race's render queue and transition back to loading. */
void ship_game_race_exit(ShipGame *game, bool reset_session);
/* 80116128 after MainFeLoop: 80102770's progress reset; round 0. */
void ship_game_race_session(ShipGame *game);
/* 80116128 after an unloaded race: the next championship round (phase 6),
 * the pause menu's next course (80175ee4: its track, entry phase) or next
 * challenge (80175ee5: phase 8). False returns to the menu. */
bool ship_game_race_next(ShipGame *game);
/* 8012268c's outer-loop prefix: 8012bb58 restart, animation/droid restore,
 * recording begin/restart, marker clear, challenge start and collision mode,
 * up to its first frame (80134c80). The challenge-class branch aborts. */
void ship_game_race_reset(ShipGame *game, int32_t mode, int32_t poll_clock);
void ship_game_race_restart(ShipGame *game, int32_t mode, int32_t poll_clock);
/* One race frame's input phase: feedback lanes, frame clock, music, output
 * and particle free lists, effect banks, controller history (speed_scale),
 * control decode/recording (801344f8) and the attract-mode idle exit.
 * False when the attract race quit (8012bffc(1), sound 7) ended the race. */
bool ship_game_race_frame_input(ShipGame *game);
void ship_game_race_simulation_init(ShipGame *);
void ship_game_race_frame_ships(ShipGame *);
/* Phase 1..count-1 of the players' and AI ships' motion. False when no ship moved. */
bool ship_game_race_integrate(ShipGame *, unsigned phase, const ShipRaceInput *);
bool ship_game_race_substep(ShipGame *, unsigned phase);
/* steps: the published substeps per PAL update (a replay's may exceed motion_step's). */
void ship_game_watch_prepare(const ShipGame *);
void ship_game_race_motion(const ShipGame *, SceneRaceMotion *, SceneRaceMotion *anchor, unsigned phase, unsigned steps);
void ship_game_race_frame_progress(ShipGame *, int32_t poll_clock);
bool ship_game_race_frame_finish(ShipGame *); /* a completed trial needs saving */
void ship_game_race_event_time(ShipGame *, int32_t poll_clock);
void ship_game_race_frame_post(ShipGame *);
void ship_game_race_frame_effects(ShipGame *);
void ship_game_race_frame_world(ShipGame *);
void ship_game_race_publish_world(ShipGame *);
ShipRaceExit ship_game_race_frame_feedback(ShipGame *, uint8_t *actuators);
void ship_game_race_view_begin(const ShipGame *);
typedef struct { int32_t first, second; } ShipEnginePair;
void ship_game_race_engine_sound(ShipGame *, int32_t view, ShipEnginePair engines);
void ship_game_race_pause(ShipGame *);
void ship_game_race_results(ShipGame *);
/* 8012c100 from 8012ba1c: the countdown's two text lines (0x109, 0xea). */
void ship_game_race_countdown_text(const ShipGame *);
/* The playing track's "ARTIST - TITLE" along the bottom edge after the fly-by
 * starts; RUNNING false under the pause menu. */
void ship_game_race_music_banner(const ShipGame *, bool running);
/* PAL 2X-8X: R's effects at substep `phase`, drawn again from copies through
 * each view's PAL pass into the recorder's substep block. Writes no game
 * state. */
void ship_game_race_step_effects(ShipGame *, const SceneRaceMotion *);
/* PAL 2X-8X: each ship's world trail point at substep `phase`. */
void ship_game_race_step_trails(const ShipGame *, unsigned phase);
/* The detached replay's rate for the coming update, including its autopilot coast. */
unsigned ship_game_race_replay_steps(const ShipGame *);
/* PAL 2X-8X: historical exhaust ribbons through the ships' substep points. */
void ship_game_race_step_view_trails(const ShipGame *, const ViewCamera *, unsigned viewed, unsigned phase);
/* Wet-track lights at the substep's ship and camera poses. */
void ship_game_race_scene_reflections(const ShipGame *, ShipEffects *, const ShipRaceStepView *,
                                      const int32_t eye[3], const Section *eye_section, unsigned phase);
void ship_game_race_view_trails_draw(const ShipGame *, const ShipTrailFrame *);
void ship_game_race_view_submit(ShipGame *, int32_t index);
void ship_game_race_listeners(ShipGame *);
bool ship_game_race_frame_end(ShipGame *);
#endif
