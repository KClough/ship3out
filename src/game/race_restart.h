/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_RESTART_H
#define SHIP_GAME_RACE_RESTART_H
#include "birds.h"
#include "effects.h"
#include "race_reset.h"
#include "race_timing.h"
#include "racer_runtime.h"
#include "ship_construction.h"
#include "ship_control.h"
#include "sound_engine.h"
#include "sound_init.h"

/* Borrowed live owners. The field/runtime share the same fifteen ships and
 * racers; every reset block reached below has its original full backing.
 * setting is the global setup halfword, not necessarily the field's setup.
 * stop_mask is the incoming mask of the existing engine-stop contract. */
typedef struct {
    ShipRaceConstruction *field;
    ShipRacerRuntime *runtime;
    ShipRaceTiming *timing;
    CountdownState *countdown;
    int16_t *setting;
    ChallengeResult *challenge;
    uint32_t *scores;
    uint8_t *tallies;
    ShipSoundState *sound;
    ShipSoundSpatial *spatial;
    ShipSoundGeometry *geometry;
    ShipSoundEngine *engine;
    uint32_t stop_mask;
    uint8_t output_mode;
    ShipSoundExternal external;
    Circuit *circuit;
    CallbackRecord *weapons;
    SceneNodeEntry *entries;
    uint8_t *four_reserved, *targeted, *type8;
    ViewCamera *main_camera, **active_camera;
    int32_t *random_b, *unknown_d75c0;
    int32_t *ready, *energy_fraction, *previous_energy, *energy;
    int32_t *unknown_8f0ac, *menu_page, *dim_value;
    int32_t *fade_step, *fade_value, *menu_state;
    int8_t *replay_override, *exit_pending;
    int16_t *attract_idle_ticks;
    ShipBirds *birds;
    int32_t link_mode;
    ShipParticleStorage *particles;
} ShipRaceRestart;

/* 8012bb58: complete restart, using the actual native constructors, sound
 * controls and effect resets. Does not run the race session or advance PAL. */
void ship_race_restart(ShipRaceRestart *restart, int32_t time);
#endif
