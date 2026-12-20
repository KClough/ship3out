/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_WEAPON_DISPATCH_H
#define SHIP_GAME_WEAPON_DISPATCH_H
#include <libgte.h>
#include "billboards.h"
#include "callback.h"
#include "effects.h"
#include "game_renderer.h"
#include "quad_texture.h"
#include "rand_record.h"
#include "racer.h"
#include "scene.h"
#include "ship.h"
#include "ship_geometry.h"
#include "sound_spatial.h"
#include "sound_state.h"
#include "expanding_burst.h"
#include "gate_hazard.h"
#include "track_wave.h"
#include "weapon_projectile.h"
#include "weapon_mine.h"
#include "weapon_drain.h"
#include "weapon_missile.h"
#include "motion_step.h"
#include <stddef.h>
#include <stdint.h>

/* One notify's result. A node and its material remain live only until the
 * next notify, which can place or recolour the same scene entry. */
typedef struct {
    enum {
        SHIP_WEAPON_NONE,
        SHIP_WEAPON_MISSILE,
        SHIP_WEAPON_TARGETED_MISSILE,
        SHIP_WEAPON_PULSE,
        SHIP_WEAPON_GATE,
        SHIP_WEAPON_REFLECTOR,
        SHIP_WEAPON_SHIELD,
        SHIP_WEAPON_DRAIN,
        SHIP_WEAPON_BURST
    } kind;
    union {
        ObjectHeader *node;
        unsigned target;
        ShipBurstSample burst;
    };
} ShipWeaponOutput;

/* Consume before the next notify: the circuit assets and interpolation
 * scratch are expanded into Scene records or native packets in this visit. */
typedef struct {
    ShipModelPose pose;
    uint32_t owner;
    union {
        struct {
            SceneInstance instance;
            ShipModelLater later;
            const Circuit *circuit;
            const Section *section;
        } detail;
        int32_t life;
        bool pulse;
    };
} ShipWeaponModel;

typedef struct {
    unsigned kind;
    union {
        ShipWeaponModel model;
        ShipMarkerSample marker;
        ShipBurstSample burst;
    };
} ShipWeaponSample;

typedef struct {
    ShipGameRenderer *game;
    ShipModelQueue *queue;
    ShipEffects *effects;
    ShipBillboards *billboards;
    const RandomEntry *entries;     /* DAT_801ea880, 32 particle offsets */
} ShipWeaponView;

/* The context every weapon record hook receives. Retail's dispatchers
 * (8015b2b8 for callbacks, 8015b338 for notifies) pass the ships, the scene
 * entries, the record and the 30 records; the hooks read the rest from
 * globals, named here. A record's callback and notify are typed native
 * hooks (`callback.h`) taking the record and this context. */
struct ShipWeapons {
    CallbackRecord *records;        /* DAT_801d4b08, 30 */
    uint16_t *scene_lifetimes;      /* one incarnation per callback slot */
    SceneWallPlane *scene_impacts;  /* visual-only contact per bursting record (0..14) */
    Ship *ships;                    /* DAT_801d7038, 15 rows */
    const Racer *racers;            /* DAT_801910e0, 15 */
    SceneNodeEntry *entries;        /* DAT_801d7344, 92 */
    int32_t *timers5, *timers11;    /* 801e9d68 / 801e9e04, one per ship */
    int32_t speed_scale;            /* 80173af8 */
    int32_t viewed;                 /* 8019be44 */
    ShipCountdown countdown;
    ShipSoundState *sound;
    ShipSoundSpatial *spatial;
    ShipWeaponOutput *output;       /* bound for the notify pass only */
    uint32_t control;               /* DAT_80173ae8 */
    uint16_t stamp_base;            /* 801eaa04 */
    uint16_t animate_base;          /* 801e9e40 */
    const QuadTextureResource *const *textures; /* 801a4b90 */
    size_t texture_count;
    uint8_t viewed_ship;            /* the viewed racer's ship_index (DAT_801a5840) */
    const ShipMine *mine;           /* the laid mine's inputs (80151c64) */
    const ShipTrackWave *wave;      /* the track wave's inputs (801508cc) */
    const int32_t *durations;       /* DAT_8017839c, the 13 pickup durations */
    const ShipProjectile *projectile; /* the type-8 projectile's inputs (80154e34) */
    const ShipExpandingBurst *burst;  /* its notify's inputs (80155e40) */
    uint8_t speed_flag;             /* 801973a4 */
    const ShipHomingUpdate *homing;  /* the homing record's inputs (8014cb54) */
    const ShipDrain *drain;         /* the drain's inputs (80151f90, 8015228c, 8015ba80) */
    const ShipMissile *missile;     /* both missiles' inputs (80158388, 80158fa4, 8015a45c) */
    const ShipGateHazard *gate_hazard; /* the gate hazard's inputs (8014d964, 8014df60, 8015b9d0) */
    /* Detached PAL 2X-8X (count > 1): a flying record's PAL update is its
     * phase 0, `ship_weapon_substep` its later phases; `flies` names the
     * hooks that split (the caller's, so game code need not link them) and
     * `flying` receives the records whose update flew. Count 0/1 is retail. */
    ShipMotionStep step;
    bool (*flies)(void (*hook)(CallbackRecord *, const ShipWeapons *));
    uint32_t *flying;
    uint32_t *installed;           /* records born after the PAL callback pass */
};

static inline uint32_t ship_weapon_slot_owner(uint16_t scene_lifetime, unsigned slot)
{
    return SCENE_OWNER_WEAPON | 0x8000u | (scene_lifetime & 1023u) << 5 | slot;
}

static inline uint32_t ship_weapon_scene_owner(const ShipWeapons *weapons, const CallbackRecord *record)
{
    if (!weapons->scene_lifetimes) return 0;
    const unsigned slot = (unsigned)(record - weapons->records);
    return ship_weapon_slot_owner(weapons->scene_lifetimes[slot], slot);
}

/* Collision callbacks know which wall was actually hit; a mine hit can
 * have the same active sentinel but must not be projected onto a wall. */
static inline void ship_weapon_scene_impact(const ShipWeapons *weapons, const CallbackRecord *record,
                                            VECTOR origin, Normal inward)
{
    if (!weapons->scene_impacts) return;
    const unsigned slot = (unsigned)(record - weapons->records);
    if (slot >= 15) return; /* only these records emit a burst */
    weapons->scene_impacts[slot] = (SceneWallPlane){
        {origin.vx, origin.vy, origin.vz}, {inward.vx, inward.vy, inward.vz}
    };
}

/* 8015b2b8: in index order, each of the 30 records whose active halfword is
 * positive runs its callback. A hook may change any record before the loop
 * reaches it. A positive record without a callback aborts: retail jumps to
 * address 0. */
void ship_weapon_callbacks(const ShipWeapons *weapons);
/* First callback for records installed in a later phase. Replace any old
 * flight ownership for those slots without advancing unrelated records. */
void ship_weapon_births(const ShipWeapons *weapons, uint32_t installed);
/* A later phase (weapons->step) of the records in FLYING still positive:
 * their flight, ship, wall and mine hits; countdowns, trails and the rest
 * stay once per PAL update. */
void ship_weapon_substep(const ShipWeapons *weapons, uint32_t flying);
/* A weapon velocity's PAL step v' = (v + accel) - ((v + accel) >> drag),
 * returning the displacement it moves the record. Phased (count > 1), the
 * relaxation keeps PAL's curve: substep retention (1 - 2^-drag)^(1/N) and
 * the semi-implicit drift, so N phases fly one PAL update's path. */
static inline int32_t ship_weapon_flight(ShipMotionStep step, int32_t *velocity, int32_t accel, unsigned drag)
{
    const int32_t before = *velocity, pushed = (int32_t)((uint32_t)before + (uint32_t)accel);
    const int32_t pal = (int32_t)((uint32_t)pushed - (uint32_t)(pushed >> drag));
    if (step.count <= 1) return *velocity = pal;
    const int32_t change = (int32_t)((uint32_t)pal - (uint32_t)before);
    *velocity = (int32_t)((uint32_t)before + (uint32_t)ship_motion_damping(step, change, 1.0 / (1u << drag)));
    return ship_motion_delta(step, ship_motion_drift(step, before, *velocity));
}
/* 8015b338: start next at zero. Run the next positive record's notify,
 * leaving its result in weapons->output. Consume it before advancing.
 * NULL ends the pass; the caller then advances HUD flash 80156d54. */
const CallbackRecord *ship_weapon_notify_next(const ShipWeapons *weapons, unsigned *next);
void ship_weapon_sample(ShipWeaponSample *, const ShipWeapons *, const CallbackRecord *,
                        const ShipMarkerEffects *);
void ship_weapon_emit(const ShipWeaponView *, const ShipWeaponSample *);
void ship_effect_burst_billboards(const ShipWeaponView *, const ShipBurstSample *);
/* 8015bc90 (installed by 8015bc7c for pickup 12) and its identical twins
 * 8015bc98 (installed by 8014ea88 for pickup 9 with life 600) and 8015b444
 * (the track wave's notify, installed by 80150578): a hook that does
 * nothing. */
void ship_weapon_idle(CallbackRecord *record, const ShipWeapons *weapons);
/* 8015bc7c: installs 8015bc90 (ship_weapon_idle) as the callback and no
 * notify. */
void ship_weapon_idle_launch(CallbackRecord *record, const ShipWeapons *weapons);
#endif
