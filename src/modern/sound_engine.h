#ifndef SHIP_MODERN_SOUND_ENGINE_H
#define SHIP_MODERN_SOUND_ENGINE_H
#include "sound_geometry.h"
#include "event_script.h"

typedef struct {
    int16_t pulse[2];
    uint8_t active, reverb_gate;
    int32_t reverb_level, reverb_blocked;
} ShipSoundEngine;

/* 800e54dc: count <=20; nonpositive count accesses no records/configuration.
 * Positive count requires native script/object/transform links and six readable
 * configuration bytes. The event byte selects sample+47, not a pointer/asset
 * word. Updates position xyz only (pad survives); mode 8 preserves all gains. */
void ship_sound_sources_register(ShipSoundSpatial *spatial, ShipSoundGeometry *geometry,
                                 const ScriptValue *records, int16_t count,
                                 const uint8_t *configuration);
/* 801364ac: single active guard, real reset/protected playback and spatial reset.
 * Resident samples 3/15 must map to existing samples; other levels/mappings and
 * the listener position tail survive. This is engine ownership, not SDK/game init. */
void ship_sound_engine_start(ShipSoundState *sound, ShipSoundSpatial *spatial,
                             ShipSoundGeometry *geometry, ShipSoundEngine *engine);
/* 801373f4: the real camera section (retail's nominal Section * operand is
 * actually ViewCamera *, whose +4 section it reads). Engine slots follow the
 * 0/8 modes produced by start; steering pans must stay in 0..30.
 * Countdown is the existing two-byte condition, not a substituted clock. */
void ship_sound_engine_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                              ShipSoundGeometry *geometry, ShipSoundEngine *engine,
                              const Ship *ship, const Section *camera_section,
                              ShipCountdown countdown, ShipSoundPhase phase);
/* 80137f84: column <2, nonnegative ship indices exist in geometry->ships;
 * negative selectors mute that row through its signed-low-halfword slot.
 * Byte value 1 skips before accessing sound/geometry. Rows 2/3 have the mode-0
 * ownership produced by engine_start; ship geometry uses their full slot words.
 * Original fourth/fifth operands are forwarded but unused by ship geometry. */
void ship_sound_engine_auxiliary(ShipSoundState *sound, ShipSoundSpatial *spatial,
                                 ShipSoundGeometry *geometry, unsigned column,
                                 int32_t first_ship, int32_t second_ship,
                                 uint8_t countdown_second, ShipSoundPhase phase);
/* 8013782c/8013791c: identical original LE low-halfword engine slot reads,
 * then real -1 spatial
 * stops for every other row/column. active and engine slot links survive. */
void ship_sound_scene_mute(ShipSoundState *sound, ShipSoundSpatial *spatial,
                           ShipSoundPhase phase);
/* 80137a0c: nonzero active guard; full-width engine slots, then spatial stops.
 * Actual stop results carry the inherited mask between the eight calls. */
void ship_sound_engine_stop(ShipSoundState *sound, ShipSoundSpatial *spatial,
                            ShipSoundEngine *engine, uint32_t incoming_mask);
#endif
