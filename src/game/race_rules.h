/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_RULES_H
#define SHIP_GAME_RACE_RULES_H
#include <stdbool.h>
#include <stdint.h>
#include "callback.h"
#include "countdown_state.h"
#include "effect_simulation.h"
#include "face_slot.h"
#include "racer_damage.h"
#include "sound_spatial.h"
#include "ship.h"
#include "wipe/gte.h"
#include "track.h"

/* 800e735c state: DAT_801732ec/e8/e4/f0. */
typedef struct {
    int32_t elapsed, previous, sample, step;
} ShipEventClock;
/* 800e735c. started is DAT_801732b2 (ShipAnimationAssets.pending); hold is
 * countdown byte 801d1b3e == 1. Returns the new event_script_timer. */
int32_t ship_event_clock(ShipEventClock *, uint8_t *started, int32_t poll_clock,
                         bool hold, int32_t speed_scale);

/* 80124a58: sets both colour triplets (TrackFace.unknown_10[0..2], [4..6]) of
 * faces[0..count) to level * (16, 96, 192) >> 8, then advances level by step,
 * reflecting at 0xff and 0x60. Retail: 801d713c (128 slots), 801d7340,
 * 80175ec0, 80175ec4. count above 128 aborts. */
void ship_face_glow_pulse(TrackFace *const faces[128], int32_t count,
                          int32_t *level, int32_t *step);

/* 80119a50 inputs. bonuses are 801d74b8: six slots per class 0..3, of which
 * slots 0..2 are route bonuses (face = route, count = hundreds). */
typedef struct {
    Racer *racers;                     /* 801910e0 */
    Circuit *circuit;                  /* 801985d4 */
    const Section *start;              /* 801d75c8 */
    const FaceSlot (*bonuses)[6];      /* 801d74b8 */
    int32_t origin_route;              /* 801cf81c */
    int32_t phase;                     /* 80194b90 */
    uint8_t challenge_class;           /* challenge setup byte 8 (801d733c) */
    uint8_t entrants;                  /* challenge setup byte 0x85 */
    uint8_t track;                     /* race setup byte 5 (801d1b7c) */
} ShipChallengeStart;
/* 80119a50: every racer's time limit (challenge_time_limits by signed class,
 * which must be 0..3) plus origin-route bonuses, and start-grid face marks
 * (unknown_0e = 2) walking back from start->prev. */
void ship_challenge_start(const ShipChallengeStart *);

/* 8010e71c inputs; all arrays cover 15 racers. */
typedef struct {
    Racer *racers;                     /* 801910e0 */
    Ship *ships;                       /* 801d7038 */
    const CountdownState *countdown;   /* 801d1b3c */
    const int32_t *wrecks;             /* 801e9da4 */
    int32_t *flashes;                  /* 801ce908 */
    void (*player)();                  /* 80119d50, installed on expiry */
    ShipSoundState *sound;
    const ShipSoundSpatial *spatial;
    int32_t phase;                     /* 80194b90 */
    uint8_t laps;                      /* 801ce98c[(int8_t)race setup byte 8] */
    uint8_t route_option;              /* race setup byte 0x87 */
    bool bonus_only;                   /* intermediate route entry, not a timer tick */
} ShipChallengeCheckpoint;
/* 8010e71c: time warning beeps (ID 19) and expiry while racing, then the
 * first bonus (of 3) on the ship's section route is collected once per lap:
 * ID 41, hundreds added to the time limit, flash 50. index is 0..14. */
void ship_challenge_checkpoint(const ShipChallengeCheckpoint *, const FaceSlot bonuses[3],
                               int32_t index);

/* 8013488c: false in replay mode 2; otherwise true while countdown byte
 * 801d1b3e is set, or for a destroyed racer whose wreck counter is below 5. */
bool ship_pause_blocked(const Racer *racers, const int32_t wrecks[15],
                        const CountdownState *, int32_t mode, int32_t index);
/* 8012b590 inputs. */
typedef struct {
    Racer *racers;                     /* 801910e0 */
    const int32_t *wrecks;             /* 801e9da4 */
    CountdownState *countdown;         /* 801d1b3c */
    ShipSoundState *sound;
    const ShipSoundSpatial *spatial;
    int32_t mode;                      /* 801973cc: 2 replays */
    int32_t clock;                     /* 80173aec */
} ShipPauseRequest;
/* 8012b590: the racer's unknown_2e bit 8 (from clock 5), or in replay mode
 * its bit 0x4000 while not destroyed, opens the pause countdown: ID 7,
 * unknown_2e cleared, countdown halt/run_on/halt_changed = 1 and pause_owner = index. */
void ship_pause_request(const ShipPauseRequest *, int32_t index);

/* 80156b8c inputs. */
typedef struct {
    Ship *ships;                       /* 801d7038 */
    const Racer *racers;               /* 801910e0 */
    const Circuit *circuit;            /* 801985d4 */
    const ShipDamage *damage;
    ShipSoundState *sound;
    ShipSoundSpatial *spatial;
    DebrisRing *debris;                /* 801e1b10 */
    uint32_t *random_state;            /* 80173a94 */
    const ShipDebrisBurst *burst;
    int32_t viewed;                    /* 8019be44 */
    ShipCountdown countdown;
} ShipKillZones;
/* 80156b8c: a ship without flags_ec 0x8000 on a pit face (flag 0x40)
 * recharges via damage 0x80 and emits a debris burst; spatial row 6 plays
 * at level 254 there and -1 otherwise for type-zero mode-one racers.
 * Only the visual burst is sampled between PAL updates. */
void ship_kill_zones(const ShipKillZones *);

/* 801306e8 inputs. order is DAT_801deea0 (count = setup[0x85] ship ids,
 * each 0..14); viewers is DAT_80198628 (at most 15), frame DAT_801762cc,
 * mode DAT_801973cc. */
typedef struct {
    Ship *ships;
    const Racer *racers;
    const int16_t *order;
    uint32_t count, viewers, frame;
    int32_t mode;
} ShipViewProximity;
/* 801306e8: per viewing racer (unknown_02 1: bit shift 0, else 4) and
 * entrant, clears flags 0x8200 / flags_ec 0x80 and stores the GTE squared
 * camera distance of the offsets >> 3 in unknown_f4 (0x895440 when |x| or |y|
 * >= 3001). A ship in the frame's section within 0x80538f becomes visible
 * (0x200, 0x80, view_mask bit 1 << shift), within 0x15f8ff also near
 * (0x8000, bit 2 << shift); outside replay mode 2 a viewer's own ship with
 * flags 0x10004 == 4 is skipped, as is a non-type-zero ship with flags_ec
 * 0x8000. */
void ship_view_proximity(const ShipViewProximity *, Gte *);
int32_t ship_view_distance(const Ship *ship, const ViewObject *eye, Gte *gte);

/* 800f8278: weapon records 0..14 whose active is -1 or -2 emit a particle
 * burst at their position and section, then become inactive. */
void ship_weapon_record_bursts(CallbackRecord records[15], ShipParticleStorage *,
                               uint32_t *random_state, SceneWallPlane *scene_impacts);
#endif
