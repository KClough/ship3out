/* Native counterparts of 800e55c4/800e56dc/800e57d8/800e70c4/80140900.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_EVENT_LIFECYCLE_H
#define SHIP_MODERN_EVENT_LIFECYCLE_H
#include "animation_assets.h"
#include "sound_engine.h"

typedef struct {
    uint32_t kind;
    EventScript *script;
    uint32_t offset[3], unknown_14;
} ShipEventEmitter;

typedef struct {
    int16_t count;
    ShipEventEmitter entries[16];
} ShipEventEmitters;

/* Six channels in order. Nonpositive active lengths do not read their stream.
 * Reachable opcodes are 1..13; streams back the decoder's signed16 cursor and
 * sixteen payload bytes, including any wrapped cursor. No asset pointer casts.
 * Slot decoding returns the first signed payload >=21 minus 21, or -1.
 * Classification returns bits 2/4/8 for opcodes 8/12/13 and bit 1 if no 8. */
int32_t ship_event_sound_slot(const EventScript *script);
uint32_t ship_event_classify(const EventScript *script);
/* count is nonnegative; rows 0..15 are owned storage. A full table emits the
 * retail diagnostic without appending. Terminators advance AFTER selecting the
 * channel bound here, unlike the other two scans; signed16 wrap is preserved.
 * Existing entries and each selected row's unknown_14 remain untouched. */
void ship_event_emitters_register(ShipEventEmitters *emitters, EventScript *script);
/* Uses the actual native event updating flag DAT_801732b1. When set, copies
 * restore native_bytes (never wire_bytes), selective matrices and active-channel
 * cursors/counters, then clear assets->pending. Copies are shallow, as loaded;
 * their interior native pointers and source buffers must still be live.
 * Sound registration always runs, even when restoration is skipped. */
void ship_animations_restore(ShipAnimationAssets *assets, ShipSoundSpatial *spatial,
                              ShipSoundGeometry *geometry, const ScriptValue *sources,
                              int16_t source_count, const uint8_t *configuration);
/* First prefix match, not exact-name matching. Nonpositive count reads neither
 * scripts nor name; positive count requires live named native object owners. */
ObjectHeader *ship_event_object_find(const EventScript *scripts, int16_t count,
                                      const char *name);
#endif
