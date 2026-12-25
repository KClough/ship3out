/* R's recorder (docs/r-design.md).  It reads what the game's draw calls are
 * given into scene records (wipe/scene.h) and writes no game, GTE, SDK, SPU
 * or GPU state.  Off, which is the default, every hook is one test of
 * ship_scene_on.
 *
 * Records go into the open scene.  The frame queue closes it when it queues
 * the display command that will show it (ship_frame_barrier), and the link
 * sends a closed scene once the display shows it. */
#ifndef SHIP_GAME_SCENE_RECORD_H
#define SHIP_GAME_SCENE_RECORD_H

#include <libgpu.h>
#include "renderer.h"
#include "types/grid_primitive_set.h"
#include "track.h"
#include "wipe/gte.h"
#include "wipe/scene.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The console GPUs consume the ordering table directly. Only the explicit
 * DS recorder benchmark needs the desktop scene publication path. */
#if defined(SHIP_PSX) || (defined(SHIP_DS) && !defined(DRV_SCENE_RECORD))
#define SHIP_SCENE_RECORDER 0
#else
#define SHIP_SCENE_RECORDER 1
#endif

#if !SHIP_SCENE_RECORDER && !defined(SHIP_SCENE_IMPLEMENTATION)
enum { SHIP_SCENE_AVAILABLE = 0, ship_scene_on = 0, ship_scene_classic = 0,
       ship_scene_classic_full = 0, ship_scene_classic_live = 0 };
#else
#ifdef SHIP_NO_DISPLAY
enum { SHIP_SCENE_AVAILABLE = 0 };
#else
enum { SHIP_SCENE_AVAILABLE = 1 };
#endif
extern bool ship_scene_on;
extern bool ship_scene_classic; /* capture the geometry Classic actually submits */
extern bool ship_scene_classic_full; /* extend presentation only, never retail stamps */
extern bool ship_scene_classic_live; /* a race view with substep presentation */
#endif
/* Annotate only the presentation copy. Packet addresses never cross the link. */
void ship_scene_classic_replace(const void *first, const void *end);
void ship_scene_classic_patch(const void *packet, unsigned kind, unsigned index);
void ship_scene_classic_digits(const void *packet, unsigned index, unsigned extra);
unsigned ship_scene_overlay_count(void);
void ship_scene_classic_frustum(const ShipRenderer *renderer);
void ship_scene_classic_runs(const ShipOrderingTag *ot, unsigned stage);
void ship_scene_classic_extra(const ShipOrderingTag *ot);
void ship_scene_classic_mark(const ShipOrderingTag *ot);
void ship_scene_classic_mark_sky(const ShipOrderingTag *bucket);
void ship_scene_classic_flare(unsigned ship, const uint8_t *first, const uint8_t *end);
void ship_scene_classic_glow(const SceneClassicGlow *glow);
void ship_scene_classic_shadow(const SceneClassicShadow *grid);

/* What ship_game_render_world draws a view's world with. */
typedef struct {
    int16_t geometry[2];
    int16_t rotation[9];
    int32_t position[3];
    int32_t aspect, screen, distance;
} ShipSceneCamera;

/* The link side, between fields.  Turning the recorder on starts with a
 * reset; the scene open at that moment is incomplete and never sent. */
void ship_scene_enable(uint32_t draw_distance);
/* The window drops what it holds; every scene is new to it again. */
void ship_scene_reset(void);
bool ship_scene_memory(bool (*visit)(void *, void *, size_t), void *ctx);
void ship_scene_rewind(void);
/* Retire past scenes without publishing; return the recorder error, if any. */
const char *ship_scene_defer(uint32_t shown);
/* The classic draws of waiting scene `serial` were made after all. */
void ship_scene_drawn(uint32_t serial);
/* This field's section for the scene `shown` by the classic display (0: none)
 * or the closed scene `ready` for the next flip, if nonzero and newer.
 * `*records` gets texture updates and any new scene. `*skipped_draw` describes
 * the classic picture on display, never the scene queued ahead of it.
 * False when recording failed; `detail` says why. */
bool ship_scene_take(uint32_t shown, uint32_t ready, SceneField *field, const uint8_t **records,
                     size_t *bytes, bool *skipped_draw, char *detail, size_t detail_size);

/* Hooks. */
void ship_scene_texture(const uint16_t *vram, int x, int y, int w, int h);
void ship_scene_circuit(void); /* a new race mesh owner, after loading */
bool ship_scene_full_world(void);
bool ship_scene_eager_world(void);
uint32_t ship_scene_geometry_revision(void);
void ship_scene_prepare_scenery(void (*record)(const void *), const void *context);
SceneEffect *ship_scene_billboard_cache(size_t count, bool *initialize);
/* Cached DS geometry still needs invalidation with no scene consumer. */
#ifdef SHIP_DS3D
enum { SHIP_TRACK_REVISIONS = 1 };
#else
enum { SHIP_TRACK_REVISIONS = SHIP_SCENE_AVAILABLE };
#endif
void ship_scene_geometry_changed(const TrackFace *floor);
#ifdef SHIP_DS3D
/* F and G form a contiguous 32 KiB LCDC window. Sharing a revision
 * between points can force an extra rebuild, never hide a newer edit. */
#define SHIP_SCENE_POINT_REVISIONS 8192u
extern uint32_t *const ship_scene_point_revision;
#else
#ifdef SHIP_DS
#define SHIP_SCENE_POINT_REVISIONS 16384u
#else
#define SHIP_SCENE_POINT_REVISIONS (UINT16_MAX + 1u)
#endif
extern uint32_t ship_scene_point_revision[SHIP_SCENE_POINT_REVISIONS];
#endif
#define SHIP_SCENE_POINT_REVISION(i) ship_scene_point_revision[(uint16_t)(i) % SHIP_SCENE_POINT_REVISIONS]
/* The slot is stable within one circuit. Only strips have a live face;
 * triangles supply a fixed material including native subdivision flags. */
void ship_scene_track(size_t count, size_t slot, uint32_t id, uint32_t revision,
                      const int32_t xyz[4][3], unsigned selector, const TrackFace *face,
                      const SceneDraw *triangle);
void ship_scene_track_pulse(unsigned face, uint16_t pulse);
/* With profiling on, charge the time since `start` to scene recording;
 * otherwise ship_scene_time returns 0 and ship_scene_timed does nothing.  A
 * face takes about as long to record as a clock read, so callers time whole
 * loops, not single faces: ship_scene_draw is timed by its callers, and model
 * faces go to the drawing that observes them. */
uint64_t ship_scene_time(void);
void ship_scene_timed(uint64_t start);
/* Mesh updates are sent on change; per-use attributes stay with the scene. */
void ship_scene_draw(uint32_t id, const int32_t xyz[4][3], SceneDraw draw);
void ship_scene_track_bank(uint32_t id, const uint8_t *tiles);
bool ship_scene_original_distance(void);
/* The track and trackside records form a replaceable span within each view. */
typedef struct {
    const Section *section;
    unsigned direction;
    int32_t eye[3];
} ShipWorldSample;

/* A paused redraw visits only closed records. The world span is replaced
 * using its original visibility sample; the live recorder stays open. */
typedef struct {
    const uint8_t *records;
    size_t bytes, world_first, world_end;
    const ShipWorldSample *sample;
    const SceneView *view;
} ShipFrozenView;
void ship_scene_frozen_emit(const void *record, size_t bytes);
bool ship_scene_frozen(uint32_t serial, uint32_t distance, void (*draw)(const ShipFrozenView *),
                       SceneField *field, const uint8_t **records, size_t *bytes);
void ship_scene_world_begin(const Section *section, unsigned direction);
void ship_scene_world_end(void);
const ShipWorldSample *ship_scene_world_sample(uint32_t serial, unsigned view);
void ship_scene_world_replace(unsigned view, const ShipWorldSample *sample,
                              void (*record)(const void *, const ShipWorldSample *), const void *context);
bool ship_scene_in_range_at(const int32_t eye[3], int32_t x, int32_t y, int32_t z);
/* World-space radius about the current view. No classic visibility state. */
bool ship_scene_in_range(int32_t x, int32_t y, int32_t z);
/* Record every authored face. A non-null classic witness checks the face's
 * projection only; it does not control whether that face is submitted. */
bool ship_scene_model_begin(const SceneInstance *instance, const int16_t *packed, unsigned vertices);
void ship_scene_model_face(const SceneModelFace *face, const uint32_t *classic_xy);
void ship_scene_model_end(void);
void ship_scene_classic_model(const SceneInstance *pose, const ShipModel *model, const ShipModelSettings *settings,
                             const MATRIX *world);
void ship_scene_ship_contact(uint16_t type, unsigned ship, const TrackFace *face, const TrackPoint *points);
void ship_scene_director_road(unsigned ship, const TrackFace *const faces[], unsigned count, const TrackPoint *points);
/* SCENE_CONTACT for an instance owner or effect motion key: one plane, or
 * every floor face (flags & 1) of its section and the neighbouring ones. */
void ship_scene_contact(uint32_t key, const SceneWallPlane *plane);
void ship_scene_floor_contacts(uint32_t key, const Section *section, const Circuit *circuit);
void ship_scene_shadow(const SceneShadow *shadow);
SceneEffectCamera ship_scene_effect_camera(const Gte *gte);
/* Scope stable keys to one exhaust layer; its native call emits faces in order. */
void ship_scene_exhaust_begin(unsigned ship, unsigned layer);
/* Move the scene-only exhaust geometry from the classic probe to the hull socket. */
void ship_scene_exhaust_begin_at(unsigned ship, unsigned layer, const int32_t offset[3]);
void ship_scene_exhaust_end(void);
void ship_scene_effect(const SceneEffectCamera *view, const SceneEffect *effect,
                       const uint32_t *classic_xy, const char *site);
void ship_scene_effect_verify(const SceneEffectCamera *view, const SceneEffect *effect,
                              const uint32_t *classic_xy, const char *site);
void ship_scene_sky(const SceneSky *sky);
void ship_scene_classic_sky(const GridPrimitiveSet *grid, const SVECTOR vertices[26][10], const uint32_t colors[64][8]);
/* The menu runs before the world and has its own whole-field draw region. */
void ship_scene_overlay_field(bool whole_field);
void ship_scene_overlay_layout(uint8_t layout);
void ship_scene_overlay(const SceneOverlay *draw, const SceneEffectCamera *anchor_view);
void ship_scene_hud_timing(uint8_t flags);
void ship_scene_hud_digits(const SceneHudDigits *digits);
void ship_scene_overlay_check(const SceneEffectCamera *view, const int16_t anchor[3],
                             uint32_t classic_xy, const char *site);
bool ship_scene_check_projection(void);
/* The camera and scene must remain bound through submission. */
bool ship_scene_replaces_world(void);
void ship_scene_projection(uint32_t expected, uint32_t actual, const char *site);
void ship_scene_world_projection(const int32_t xyz[3], uint32_t actual, const char *site);
void ship_scene_camera(const ShipSceneCamera *camera);              /* ship_game_render_world */
/* Begin a camera-free frontend or loading picture. */
void ship_scene_ui(void);
/* True only if a complete scene will replace this view's classic drawing. */
bool ship_scene_view(const DRAWENV *environment, const uint8_t color[3], bool skip_world, bool skip_ui);
/* The switcher and verifier may need a picture after the game reclaimed its OT.
 * Keep commands, not pixels. A sky keeps its projection and insertion point. */
typedef struct {
    size_t at;
    ShipSkyProjection sky;
    const GridPrimitiveSet *grid;
} ShipClassicSky;
typedef struct {
    uint32_t *words;
    size_t count, capacity;
    unsigned skies;
    ShipClassicSky sky[2];
} ShipClassicPicture;
/* Returns a TV source that must be drawn now for exact checkpoints. */
uint32_t ship_scene_retain_view(const OT_TYPE *head, const ShipSkyProjection *sky, const GridPrimitiveSet *grid);
const ShipClassicPicture *ship_scene_picture(uint32_t serial, int origin[2], bool *skipped);
uint32_t ship_scene_feedback_source(void);
/* ship_frame_barrier: `display` queued, so the open scene closes; returns
 * its serial, or 0 for a scene not recorded whole. */
uint32_t ship_scene_close(const DISPENV *display);
/* ship_frame_barrier: the queue was full and nothing will show the open
 * scene. */
void ship_scene_discard(void);

/* PAL 2X-8X: effects that step with the ships. While on, the open scene's
 * effects carry SCENE_EFFECT_STEPPED; R draws them unblended and a substep's
 * block replaces them at its phase. */
void ship_scene_effects_stepped(bool on);
/* The open view's camera and the index it closes as. */
ShipSceneCamera ship_scene_open_camera(void);
uint32_t ship_scene_open_view(void);
/* Effects recorded between begin and end go to the substep block, after a
 * SCENE_STEP_VIEW per view, not to the open scene. Closing a scene clears
 * the block. */
void ship_scene_step_begin(uint32_t phase);
void ship_scene_step_view(uint32_t view, const ShipSceneCamera *camera);
void ship_scene_step_end(void);
/* The block recorded at this phase of the shown scene's update, or NULL. */
const uint8_t *ship_scene_step_block(uint32_t phase, size_t *bytes);

#endif
