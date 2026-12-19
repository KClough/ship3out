/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RESCUE_DROID_H
#define SHIP_GAME_RESCUE_DROID_H
#include "droid_state.h"
#include "racer.h"
#include "ship.h"
#include "event_script.h"
#include "events.h"
#include "game_renderer.h"
#include "animation_assets.h"
#include "texture_store.h"
#include "sound_spatial.h"
#include <stdint.h>

/* 800efee4: every racer's droid handler and state are cleared. Racers passing
 * ship_racer_type_zero, or the selected racer in phase 1, also get a zeroed
 * droid (section, pos/vel/push, angles, timer, height), `handler` and a clone
 * of script->obj in droid_model. Ends with
 * ship_droid_animation_reset(script). */
void ship_droid_reset(Racer racers[15], EventScript *script, int32_t phase, int32_t selected,
                      void (*handler)());
/* 800f03c8: each channel with nonzero active restarts (pos, last, counter 0). */
void ship_droid_animation_reset(EventScript *script);
/* 800efce8: steers toward 3000 above the midpoint of the section and its next
 * (wrapping arithmetic), damps velocity by 1/8 and folds the yaw. */
void ship_droid_steer(ShipDroid *droid);

typedef struct {
    ShipSoundState *sound;
    ShipSoundSpatial *spatial;
    int16_t *clock;          /* retail 80173338, advanced once per call */
    int32_t speed_scale;
    int32_t viewed;          /* retail 8019be44 */
    ShipCountdown countdown;
} ShipDroidFrame;
/* 800f0014: state 2 rides above `ship` (height decays by speed_scale<<5) and
 * becomes 3 with the ship's section once ship flag 1 clears; state 3 steers,
 * rises 16 and returns to 0 when the timer runs out. Both play row 7 (level
 * 254 riding, stop returning). Every state advances the clock and sways roll
 * and pitch. */
void ship_droid_update(ShipDroid *droid, const Ship *ship, const ShipDroidFrame *frame);

/* 800f0264: dispatch `script` with the caller's droid texture base, then
 * pose each riding/returning racer's model in slot order. A dispatch error
 * precedes all poses. The optional visitor sees each pose immediately. */
typedef void (*ShipDroidModelVisitor)(void *user, const Racer *, unsigned index);
ShipEventResult ship_droid_advance(const ShipEventContext *context, EventScript *script,
                                   Racer racers[15], ShipDroidModelVisitor visit, void *user);
/* Queue unknown_340 (mode 0) as each pose is produced. */
ShipEventResult ship_droid_draw(const ShipEventContext *context, EventScript *script,
                                Racer racers[15], ShipGameRenderer *game, ShipModelQueue *queue);

/* 800f0428: texture_base receives the store count, then `bank` (retail
 * 8003804c) is unpacked and published. The size-prefixed `model` (retail
 * 80053010) is copied into DAT_8018f098, which outlives the per-race temp heap
 * reset, and decoded from `model` into `script`: streams borrow the copy and
 * the objects reuse its object bytes where they fit. Decoding uses the
 * shared `assets` (count, texture base, timers and objects change; its
 * scripts/capacity are restored). Allocation failure aborts. Returns the
 * released unpack storage, which retail leaves in its batch table. */
uint8_t *ship_droid_load(ShipTextureStore *textures, ShipTextureBatch *batch, ShipAnimationAssets *assets,
                         EventScript *script, const void *bank, const uint8_t *model,
                         TransformObject *parent, uint16_t *texture_base);
#endif
