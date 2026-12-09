/* Native event dispatcher, retail 800e7428.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_EVENTS_H
#define SHIP_MODERN_EVENTS_H

#include "event_script.h"
#include "texture_store.h"
#include "sound_effects.h"
#include "wipe/gte.h"

typedef struct {
    Gte *gte;
    const ShipTextureStore *textures;
    ShipSoundState *sound;
    const ShipSoundSpatial *spatial;
    ShipSoundPhase sound_phase;
    uint16_t texture_base;
    int16_t phase_id, display_page;
    uint8_t mirrored;
    uint8_t track_index, track_kind; /* setup[2], setup[5] */
} ShipEventContext;

typedef enum {
    SHIP_EVENT_OK = 0,
    SHIP_EVENT_DIVISOR_ZERO
} ShipEventResult;

/* Execute one retail visit of all six channels, in order, using the native
 * event_data owner for the timer, updating flag, strides and palettes. Object,
 * transform, streams and material links are real pointers. Streams must back
 * the decoder's signed16 offsets and sixteen-byte payload read, including for
 * short opcodes; material records/table indices obey the action contracts.
 * Context dependencies are accessed only by the corresponding action.
 *
 * A zero-span orientation/translation returns DIVISOR_ZERO at retail's BREAK 7
 * point: earlier channels' effects and the updating flag remain, the failing
 * channel's completion and all later channels are not executed. No recovery,
 * retry or fallback is performed. The caller must surface this error. This is
 * script execution, not per-frame object/emitter lifecycle or PAL scheduling. */
ShipEventResult ship_event_dispatch(const ShipEventContext *context, EventScript *script);

#endif
