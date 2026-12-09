/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACE_FINISH_H
#define SHIP_MODERN_RACE_FINISH_H
#include "ship.h"
#include "racer.h"
#include "wipe/gte.h"
#include <stddef.h>
#include <stdint.h>
#include "game/player_profile.h"
#include "code_state.h"
#include "countdown_state.h"
#include "progression_awards.h"
#include "racer_runtime.h"
#include "recording_save.h"
#include "ship_construction.h"
#include "weapon_dispatch.h"

typedef struct {
    Ship *ships;
    Racer *racers;
    const int16_t *order;
    uint8_t count;          /* setup +0x85 */
    uint8_t *league;        /* actual shared 8018ad88 byte owner */
    size_t league_bytes;
    uint8_t round;          /* resource_flags */
    int32_t mode;           /* 80194b90 */
} ShipRacePoints;
/* 8010e078: two ordered passes; live-racer placement first, then per-entry
 * flag clearing and original points awards. Duplicate order entries remain
 * ordered and observable. The reached racer/ship indices must be 0..14 and
 * every reached league byte must be backed. Reached section/order/GTE owners
 * obey ship_race_place's backing contract. Actual native placement/GTE and
 * racer classification execute, not caller-supplied rank/predicate mocks. */
void ship_race_points(const ShipRacePoints *, Gte *);

typedef struct {
    const Ship *ships;
    PlayerProfile *profile;
    CodeState *entry;
    const uint8_t *setup;   /* actual names at +0x30/+0x39/+0x42/+0x4b */
    int32_t mode, primary, secondary, third;
    uint8_t challenge_kind;
    uint8_t laps;           /* decoded DAT_801ce98c[(s8)setup[8]] */
} ShipRaceRecords;
/* 800ff4d8: strictly-better total and minimum-lap record writes, retained
 * pending bits, exact entry reset/name precedence and untouched profile data.
 * Reached index 0..14, track 0..21 and signed speed 0..3 must be backed.
 * Lap slots 0..4 are lap_times, 5..8 completed_lap_time/timer/race_time/phase0;
 * a reached slot above 8 aborts, as in race_timing (counts 0..9 supported).
 * The original signed minimum-lap and unsigned stored-time comparisons differ. */
void ship_race_records(const ShipRaceRecords *, int32_t index);

typedef struct {
    ShipRaceConstruction *field;
    ShipRacerRuntime *runtime;
    const uint8_t *setup;
    int32_t playback_mode;  /* 801973cc; independent of runtime viewport layout */
    CountdownState *countdown;
    ChallengeResult *challenge;
    uint8_t *tallies;       /* thirty-one shared bytes; target at index 30 */
    int32_t *wrecks, *energy, *energy_fraction, *previous_energy, *energy_display;
    int16_t *controls;
    int32_t *shade;
    uint8_t *elimination_active;
    const ShipWeapons *weapons;
    const ShipRaceRecords *records;
    const ShipRaceAwards *awards;
    const ShipRecordingSave *recording;
    const ShipRacePoints *points;
    ShipRacerCallbacks restart;
    void (*autopilot)();
    void (*camera)(ViewCamera *, Racer *);
    void (*chase)(ViewCamera *, Racer *);
    void (*replay)(ViewCamera *, Racer *);
} ShipRaceFinish;
/* 801274c4: complete finish/elimination and wreck re-entry. Borrowed contexts
 * describe the same live ships/racers/setup and mode; runtime count is <=15.
 * Reached signed order entries are 0..14. Child backing contracts apply.
 * Callback identities are installed, never executed here. Unused mode/arg3
 * inputs are omitted; this does not advance the race session or PAL. */
void ship_race_finish(const ShipRaceFinish *, Gte *);
#endif
