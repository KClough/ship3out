/* Game event lifecycle; game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_EVENT_SCENE_H
#define SHIP_GAME_EVENT_SCENE_H
#include "event_lifecycle.h"
#include "circuit_resources.h"
#include "backdrop.h"
#include "events.h"
#include "game_renderer.h"
#include "effects.h"

typedef struct {
    int16_t index, slot;
    union { Section *section; TrackObject *object; } target;
    uint32_t flags;
} ShipEventRenderState;
typedef struct {
    ShipEventRenderState *states;
    ScriptValue sources[20];
    int16_t source_count;
    ShipEventEmitters emitters;
} ShipEventScene;

typedef struct {
    const ShipEventContext *dispatch;
    ShipSoundGeometry *sound_geometry;
    uint32_t frame; /* Visibility epoch, independent of model submission. */
    ShipGameRenderer *game; /* Model consumer only. */
    ShipModelQueue *models; /* NULL skips submission in ship_event_scene_step. */
    ShipParticleStorage *particles;
    ShipEventStorage *events;
    uint32_t *random_state;
    int32_t mode, walk_mode;
    int32_t timer_step; /* event_script_timer advance per PAL update; PAL 2X-8X fades */
    struct ShipFullEffects *full; /* Shared across advancing Full views only. */
    bool last_view;
} ShipEventFrame;

/* The pose is live until the next script. Visibility comes from the PAL
 * stamps, never from whether a consumer actually submits a model. */
typedef void (*ShipEventModelVisitor)(const ShipEventFrame *, const EventScript *,
                                      unsigned index, bool visible);

/* 800ef038. One real caller visit, not a PAL scheduler. Dispatch precedes
 * position/source writes and section walking; an optional visitor sees the
 * pose before emitters run in registered order. A NULL visitor needs no
 * model queue, renderer or interpolation state. Moving sound slots are -1
 * or 0..19. Positive counts own matching script/state arrays; emitters
 * name those scripts and count <=16. Only reached paths
 * require the corresponding frame owners. Null states/nonpositive count
 * return OK before reading frame dependencies.
 * DIVISOR_ZERO returns at the original dispatcher fault: preceding objects
 * and channels survive, but the failing object's later work is not run.
 * Only the two unwritten colour-code bytes intentionally differ from retail:
 * by explicit approval, G emits code zero. RGB/RNG order and retained record
 * fields are otherwise unchanged. */
ShipEventResult ship_event_scene_advance(ShipEventScene *, const ShipAnimationAssets *,
                                         const ShipEventFrame *, ShipEventModelVisitor);
/* Track interpolation and push visible objects through the mode-2 queue
 * at their original point in the visit, including any 64-model flush. */
ShipEventResult ship_event_scene_step(ShipEventScene *, const ShipAnimationAssets *,
                                      const ShipEventFrame *);

/* 800e596c. count is nonnegative, with <=20 eligible sound sources. Emitter
 * storage saturates at 16 rows. Stationary events require a nearest section
 * with live object indices. The heap must fit a fresh rear-allocated table,
 * including for count==0; the caller owns releasing the previous allocation.
 * Clears source pointer/value fields and resets the counts and real spatial
 * owners. Existing emitter rows remain otherwise untouched.
 * Flags bit 2 selects a Section target; otherwise the target is a TrackObject.
 * The original heterogeneous pointer is not type-punned in native C. */
void ship_event_scene_build(ShipEventScene *, const ShipAnimationAssets *,
                             const ShipCircuitResources *, ShipSoundSpatial *,
                             Gte *, heap_blk *);
/* 80140878. Native model links, not the retail Node's fixed next offset.
 * Names are readable for strlen(query); NULL head does not read query. */
ObjectHeader *ship_object_prefix_find(ObjectHeader *, const char *query);
/* 8013ea54. A free group (count 0..3) and the first flag-2 primitive must be
 * a quad of kind 3/4/7/8, with live native packed-vertex table entries.
 * The original triangle/missing-match paths consume unwritten stack vertices;
 * those do not define a portable input contract. All vector pads survive. */
void ship_effect_fountain_register(BackdropState *, const ObjectHeader *);
/* 801407f0. Original head operand is unused. Look up FOUNTAIN_4..7 in order
 * through the event scripts and append actual geometry for each first match.
 * Existing group count plus matches must fit the four-group owner. */
void ship_effect_fountains_register(BackdropState *, const EventScript *, int16_t count);
#endif
