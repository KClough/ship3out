/* Native semantic extraction. Registry offsets describe I, never G. Native
 * offsets below come from its actual typed owners; references stay full width
 * until resolved to a stable owner/row, section index or callback identity. */
#include "semantic_native.h"
#include "game_state.h"
#include "ship_control.h"
#include "start_control.h"
#include "ai_control.h"
#include "camera_simulation.h"
#include "camera_player.h"
#include "player_control.h"
#include "weapon_dispatch.h"
#include "record_models.h"
#include "sound_game.h"
#include "transform_object.h"
#include "scene.h"
#include "pal.h"
#include <string.h>

/* These captures retain two adjacent bytes for compatibility. */
_Static_assert(offsetof(Ship, unknown_15c) == offsetof(Ship, view_mask) + 1, "contiguous ship view-mask capture");
_Static_assert(offsetof(Ship, pickup_trigger_down_held) == offsetof(Ship, last_rolled_pickup) + 1,
               "contiguous ship pickup capture");

/* The droid rows retain packed scalar runs but skip its native pointers. */
_Static_assert(offsetof(ShipDroid, yaw) == offsetof(ShipDroid, pos) + 48,
               "contiguous droid position, velocity and push");
_Static_assert(offsetof(Racer, droid_model) == offsetof(Racer, droid) + sizeof(ShipDroid),
               "droid storage ends at the model pointer");

typedef struct { size_t offset; } NativeField;
#define MEMBER(T, id, nm, member, ...) [SEM_##id] = {offsetof(T, member)},
#define SHIP_MEMBER(...) MEMBER(Ship, __VA_ARGS__)
#define RACER_MEMBER(...) MEMBER(Racer, __VA_ARGS__)
#define CAMERA_MEMBER(...) MEMBER(ViewCamera, __VA_ARGS__)
#define OBJECT_MEMBER(...) MEMBER(TransformObject, __VA_ARGS__)
#define WEAPON_MEMBER(id, member) [SEM_WEAPON_##id] = {offsetof(CallbackRecord, member)},
#define VOICE_MEMBER(...) MEMBER(ShipSoundChannel, __VA_ARGS__)
#define SLOT_MEMBER(...) MEMBER(ShipSoundSlot, __VA_ARGS__)

/* The two representations deliberately have different member names. Keep
 * those aliases local to the corresponding schema expansion. */
static const NativeField native_fields[SEM_OBS_COUNT] = {
    SEM_SHIP_FIELDS(SHIP_MEMBER)
#define unknown_34 feedback
#define unknown_3a0 saved_f39c
#define droid_section droid.section
#define droid_pos_x droid.pos
#define droid_yaw droid.yaw
#define unknown_334 droid.timer
#define state droid.state
#define droid_height droid.height
#define NATIVE_RECORDING_MEMBER(F, id, name, guest, native, ...) F(id, name, native, __VA_ARGS__)
    SEM_RACER_FIELDS_WITH_RECORDING(RACER_MEMBER, NATIVE_RECORDING_MEMBER)
#undef NATIVE_RECORDING_MEMBER
#undef droid_height
#undef state
#undef unknown_334
#undef droid_yaw
#undef droid_pos_x
#undef droid_section
#undef unknown_3a0
#undef unknown_34
    SEM_CAMERA_FIELDS(CAMERA_MEMBER)
    SEM_CAMERA_OBJECT_FIELDS(OBJECT_MEMBER)
    SEM_CAMERA_MATRIX_FIELDS(OBJECT_MEMBER)
    WEAPON_MEMBER(LIFE, active)
    WEAPON_MEMBER(HEIGHT, floor_distance_or_wave_steps)
    WEAPON_MEMBER(FLAGS, kind_data)
    WEAPON_MEMBER(SLOT, scene_slot)
    WEAPON_MEMBER(SECTION, section)
    WEAPON_MEMBER(DIRECTION, dir)
    WEAPON_MEMBER(UNKNOWN_18, dir[3])
    WEAPON_MEMBER(VELOCITY, vel_x)
    WEAPON_MEMBER(UNKNOWN_28, velocity_pad)
    WEAPON_MEMBER(POSITION, x)
    WEAPON_MEMBER(LAUNCH_HEADING, launch_heading)
    WEAPON_MEMBER(ANGLES, angle_x)
    WEAPON_MEMBER(UNKNOWN_50, angle_z)
    WEAPON_MEMBER(TARGET, target_ship)
    WEAPON_MEMBER(OWNER, ship_index)
    WEAPON_MEMBER(TYPE, kind)
    WEAPON_MEMBER(CALLBACK, callback)
    WEAPON_MEMBER(NOTIFY, notify)
#define unknown_04 spu_addr
    SEM_SOUND_VOICE_FIELDS(VOICE_MEMBER)
#undef unknown_04
    SEM_SOUND_SLOT_FIELDS(SLOT_MEMBER)
};

/* Pool members whose scalar layout is unchanged still use native offsetof.
 * Reset entries are the exception: G names the four vectors separately where
 * the guest header names one byte array. Assert every shared boundary. */
_Static_assert(sizeof(RacerResetEntry) == 72 && offsetof(RacerResetEntry, axis_b) == 16 &&
               offsetof(RacerResetEntry, axis_a) == 32 && offsetof(RacerResetEntry, center) == 48 &&
               offsetof(RacerResetEntry, color) == 64 && offsetof(RacerResetEntry, flag) == 68,
               "reset entry scalar ranges");
#define POOL_MEMBER_SCENE_SLOT(member, off) offsetof(SceneNodeEntry, member)
#define POOL_MEMBER_PARTICLE(member, off) offsetof(ParticlePoolRecord, member)
#define POOL_MEMBER_DEBRIS(member, off) offsetof(DebrisRecord, member)
#define POOL_MEMBER_TRAIL(member, off) offsetof(DebrisRecord, member)
#define POOL_MEMBER_LAP_SLOT(member, off) offsetof(LapSlot, member)
#define POOL_MEMBER_SOUND_SAMPLE(member, off) offsetof(ShipSoundSample, member)
#define POOL_MEMBER_BACKDROP_GROUP(member, off) offsetof(BackdropGroup, member)
#define POOL_MEMBER_BACKDROP_SPRITE(member, off) offsetof(BackdropSprite, member)
#define POOL_MEMBER_BACKDROP_OBJECT(member, off) offsetof(BackdropObject, member)
#define POOL_MEMBER_RACER_TRAIL(member, off) offsetof(RacerTrailState, member)
#define POOL_MEMBER_RACER_TRAIL_PAIR(member, off) offsetof(RacerTrailPair, member)
#define POOL_MEMBER_SOUND_TARGET(member, off) 0
#define POOL_MEMBER_SOUND_CURRENT(member, off) 0
#define POOL_MEMBER_SOUND_SPATIAL_SLOT(member, off) 0
#define POOL_MEMBER_SOUND_SOURCE(member, off) offsetof(ShipSoundSource, member)
#define POOL_MEMBER_SOUND_MAPPING(member, off) 0
#define POOL_MEMBER_SOUND_POSITION(member, off) offsetof(VECTOR, member)
#define POOL_MEMBER_SOUND_TRACKING(member, off) \
    ((off) == 0 ? offsetof(ShipSoundTracking, changed) : \
     (off) == 4 ? offsetof(ShipSoundTracking, previous_handler) : \
     (off) == 8 ? offsetof(ShipSoundTracking, previous_position) : offsetof(ShipSoundTracking, previous_position_tail))
#define POOL_MEMBER_BIRD(member, off) offsetof(BirdEntry, member)
#define POOL_MEMBER_BIRD_STATE(member, off) \
    ((off) == 0 ? offsetof(ShipBirdRecord, model) : (off) == 4 ? offsetof(ShipBirdRecord, mode) : \
     (off) == 5 ? offsetof(ShipBirdRecord, untouched) : (off) == 6 ? offsetof(ShipBirdRecord, seed) : \
     offsetof(ShipBirdRecord, tail))
#define POOL_MEMBER_PROFILE_RECORD(member, off) offsetof(RecordEntry, member)
#define POOL_MEMBER_PROFILE_AWARD(member, off) 0
#define POOL_MEMBER_PROFILE_UNLOCK(member, off) offsetof(UnlockRow, member)
#define POOL_MEMBER_PROFILE_BEST(member, off) offsetof(BestRound, member)
#define POOL_MEMBER_RECORD_ENTRY(member, off) offsetof(CodeState, member)
#define POOL_MEMBER_HUD_ENERGY_BLINK(member, off) offsetof(HudBlink, member)
#define POOL_MEMBER_HUD_ROUTE_BLINK(member, off) offsetof(HudBlink, member)
#define POOL_MEMBER_RESET_A_HEADER(member, off) offsetof(RacerResetBlock, member)
#define POOL_MEMBER_RESET_B_HEADER(member, off) offsetof(RacerResetBlock, member)
#define POOL_MEMBER_RESET_C_HEADER(member, off) offsetof(RacerResetBlock, member)
#define POOL_MEMBER_RESET_A(member, off) (off)
#define POOL_MEMBER_RESET_B(member, off) (off)
#define POOL_MEMBER_RESET_C(member, off) (off)
#define POOL_MEMBER_DRAWENV_A(member, off) offsetof(DRAWENV, member)
#define POOL_MEMBER_DRAWENV_B(member, off) offsetof(DRAWENV, member)
#define POOL_ROSTER(F, owner, id, name, guest, native, ...) F(owner, id, name, native, __VA_ARGS__)
#define POOL_MEMBER_RACE_SETUP(member, off) offsetof(RosterEntry, member)
#define POOL_FIELD(owner, id, nm, member, off, ...) \
    [SEM_##id] = {POOL_MEMBER_##owner(member, off) + \
        (SEM_##id == SEM_PARTICLE_PAD_1E ? 2 : SEM_##id == SEM_PARTICLE_CODE ? 3 : 0)},
static const NativeField pool_fields[SEM_OBS_COUNT] = {
    SEM_POOL_FIELDS_WITH_ROSTER(POOL_FIELD, POOL_ROSTER)
};
#undef POOL_ROSTER

static struct {
    uint8_t bytes[LINK_MAX_SEMANTIC];
    size_t used, sample_at;
    uint32_t items, sessions, session, start, update, session_field, start_field, session_draws;
    bool overflow, started;
} sn;
typedef struct { const void *row[SEM_ENTITY_MAX]; SemStatus status[SEM_ENTITY_MAX]; } Rows;
static Rows owners[SEM_OWNER_GLOBAL];
static const unsigned entity_count[SEM_OWNER_GLOBAL] = {
    [SEM_OWNER_SHIP] = 15, [SEM_OWNER_RACER] = 16, [SEM_OWNER_CAMERA] = 16,
    [SEM_OWNER_CAMERA_OBJECT] = 16, [SEM_OWNER_CAMERA_MATRIX] = 16,
    [SEM_OWNER_WEAPON] = 30, [SEM_OWNER_SOUND_VOICE] = 24, [SEM_OWNER_SOUND_SLOT] = 24,
#define COUNT(id, access, root, offset, stride, count, ...) [SEM_OWNER_##id] = count,
    SEM_POOL_OWNERS(COUNT)
#undef COUNT
};

static FILE *hash_out;
static bool hash_detail;
static SemBoundary hash_boundary; /* the sample being written */

void semantic_native_hash_to(FILE *out, bool detail)
{
    hash_out = out;
    hash_detail = out && detail;
}

static void word(uint32_t value)
{
    if (sn.overflow) return;
    if (sizeof sn.bytes - sn.used < 4) { sn.overflow = true; return; }
    sem_put32(sn.bytes + sn.used, value);
    sn.used += 4;
}

static void item(SemObs obs, unsigned entity, SemStatus status, const int32_t *values)
{
    unsigned n = status == SEM_OK ? SEM_REGISTRY[obs].arity : 0;
    word((uint32_t)obs | entity << 16);
    word((uint32_t)status | n << 8);
    for (unsigned i = 0; i < n; ++i) word((uint32_t)values[i]);
    ++sn.items;
    if (hash_detail) {
        fprintf(hash_out, "%u %u %u %u %s %u %u", (unsigned)hash_boundary, sn.session, sn.start,
                sn.update, SEM_REGISTRY[obs].name, entity, (unsigned)status);
        for (unsigned i = 0; i < n; ++i) fprintf(hash_out, " %08x", (uint32_t)values[i]);
        fputc('\n', hash_out);
    }
}

static bool in_range(const void *pointer, size_t bytes, const void *base, size_t size)
{
    uintptr_t p = (uintptr_t)pointer, b = (uintptr_t)base;
    return p >= b && p - b <= size && bytes <= size - (p - b);
}

/* Only native game-owned backing is followed. A corrupt pointer produces an
 * invalid observation, not an observer crash or a masked/32-bit address. */
static bool readable(const ShipGame *game, const void *pointer, size_t bytes)
{
    return pointer && (in_range(pointer, bytes, game, sizeof *game) ||
        (game->heaps && in_range(pointer, bytes, game->heaps, sizeof *game->heaps)) ||
        (game->host && in_range(pointer, bytes, game->host, sizeof *game->host)) ||
        in_range(pointer, bytes, race_racers, sizeof race_racers) ||
        in_range(pointer, bytes, &player_profile, sizeof player_profile) ||
        in_range(pointer, bytes, &frontend_code_state, sizeof frontend_code_state));
}

static void rows(const ShipGame *game, SemOwner owner, const void *base, size_t stride,
                 unsigned live, SemStatus missing)
{
    const unsigned capacity = entity_count[owner];
    bool valid = live <= capacity && readable(game, base, (size_t)live * stride);
    for (unsigned k = 0; k < capacity; ++k) {
        Rows *r = &owners[owner];
        r->row[k] = NULL;
        r->status[k] = live > capacity ? SEM_INVALID : k >= live ? SEM_ABSENT : missing;
        if (k < live && valid)
            r->row[k] = (const uint8_t *)base + k * stride;
        else if (k < live && base) r->status[k] = SEM_INVALID;
    }
}
#define ROWS(owner, base, count) rows(game, SEM_OWNER_##owner, base, sizeof *(base), count, SEM_ABSENT)

/* A record whose gate byte is clear is not an object: native consumers skip it
 * before reading any other field, so the slot is absent rather than compared. */
static void retire(SemOwner owner, unsigned n, uint32_t live)
{
    Rows *r = &owners[owner];
    for (unsigned k = 0; k < n; ++k) {
        if (!r->row[k] || ((const uint8_t *)r->row[k])[live]) continue;
        r->row[k] = NULL;
        r->status[k] = SEM_ABSENT;
    }
}

/* Match retail's even-record gate for each aligned trail pair. Slots 62/63
 * are allocated capacity, but no original reader or ring spawn reaches them. */
static void retire_trail_pairs(SemOwner owner)
{
    Rows *r = &owners[owner];
    for (unsigned k = 0; k < SEM_POOL_TRAIL_COUNT; k += 2) {
        const uint8_t *gate = k < 62 ? r->row[k] : NULL;
        for (unsigned j = 0; j < 2; ++j) {
            if ((k < 62 && !gate) || (gate && gate[0x2c]) || !r->row[k + j]) continue;
            r->row[k + j] = NULL;
            r->status[k + j] = SEM_ABSENT;
        }
    }
}

static void collect(const ShipGame *game)
{
    const ShipGameRace *r = &game->race;
    ROWS(SHIP, game->racers.ships, 15);
    ROWS(RACER, race_racers, race_racer_count);
    for (unsigned k = 0; k < 16; ++k) {
        if (k < 15 && owners[SEM_OWNER_SHIP].row[k] &&
            ((const Ship *)owners[SEM_OWNER_SHIP].row[k])->ship_index != k) {
            owners[SEM_OWNER_SHIP].row[k] = NULL;
            owners[SEM_OWNER_SHIP].status[k] = SEM_INVALID;
        }
        const Racer *racer = owners[SEM_OWNER_RACER].row[k];
        const ViewCamera *camera = racer ? racer->camera : NULL;
        const TransformObject *object = camera && readable(game, camera, sizeof *camera)
            ? (const TransformObject *)camera->object : NULL;
        const TransformObject *matrix = object && readable(game, object, sizeof *object)
            ? object->parent : NULL;
        const void *linked[] = {camera, object, matrix};
        const size_t sizes[] = {sizeof *camera, sizeof *object, sizeof *matrix};
        for (unsigned j = 0; j < 3; ++j) {
            Rows *to = &owners[SEM_OWNER_CAMERA + j];
            to->row[k] = readable(game, linked[j], sizes[j]) ? linked[j] : NULL;
            to->status[k] = linked[j] ? SEM_INVALID : SEM_ABSENT;
            if (!racer) to->status[k] = owners[SEM_OWNER_RACER].status[k];
            else if (j && !owners[SEM_OWNER_CAMERA + j - 1].row[k])
                to->status[k] = owners[SEM_OWNER_CAMERA + j - 1].status[k];
        }
        const RacerResetBlock *blocks[] = {racer ? racer->engine_trail_bank : NULL,
            racer ? racer->wingtip_trail_0 : NULL, racer ? racer->wingtip_trail_1 : NULL};
        static const SemOwner headers[] = {SEM_OWNER_RESET_A_HEADER, SEM_OWNER_RESET_B_HEADER, SEM_OWNER_RESET_C_HEADER};
        static const SemOwner entries[] = {SEM_OWNER_RESET_A, SEM_OWNER_RESET_B, SEM_OWNER_RESET_C};
        for (unsigned j = 0; j < 3; ++j) {
            const RacerResetBlock *block = blocks[j];
            bool valid = readable(game, block, sizeof *block);
            SemStatus missing = !racer ? owners[SEM_OWNER_RACER].status[k] : block ? SEM_INVALID : SEM_ABSENT;
            owners[headers[j]].row[k] = valid ? block : NULL;
            owners[headers[j]].status[k] = missing;
            for (unsigned n = 0; n < 7; ++n) {
                owners[entries[j]].row[k * 7 + n] = valid ? &block->entries[n] : NULL;
                owners[entries[j]].status[k * 7 + n] = missing;
            }
        }
        const ShipViewport *env[] = {racer ? racer->drawenv_page_0 : NULL, racer ? racer->drawenv_page_1 : NULL};
        for (unsigned j = 0; j < 2; ++j) {
            Rows *to = &owners[j ? SEM_OWNER_DRAWENV_B : SEM_OWNER_DRAWENV_A];
            to->row[k] = readable(game, env[j], sizeof *env[j]) ? env[j] : NULL;
            to->status[k] = !racer ? owners[SEM_OWNER_RACER].status[k] : env[j] ? SEM_INVALID : SEM_ABSENT;
        }
    }
    ROWS(WEAPON, game->assets.weapons, 30);
    ROWS(SOUND_VOICE, game->sound.channels, 24);
    ROWS(SOUND_SLOT, game->sound.slots, 24);
    ROWS(SCENE_SLOT, game->assets.entries, 92);
    ROWS(PARTICLE, r->particles.records, 31);
    retire(SEM_OWNER_PARTICLE, 31, offsetof(ParticlePoolRecord, body.active));
    ROWS(DEBRIS, r->debris.debris.records, 128);
    retire(SEM_OWNER_DEBRIS, 128, sem_pool_live_offset(SEM_OWNER_DEBRIS));
    ROWS(TRAIL, r->debris.trails.records, r->debris.trails_enabled ? 64 : 0);
    retire_trail_pairs(SEM_OWNER_TRAIL);
    /* Only numbered routes belong to the current lap table. The original
     * fixed bank's remaining capacity is not read before track reconstruction. */
    unsigned laps = (unsigned)r->circuit.route_count;
    if (laps > SEM_POOL_LAP_SLOT_COUNT ||
        (laps && (r->circuit.circuit.section_count < 0 ||
                  laps > (unsigned)r->circuit.circuit.section_count)))
        laps = SEM_POOL_LAP_SLOT_COUNT + 1; /* Reject malformed extents, never clamp. */
    rows(game, SEM_OWNER_LAP_SLOT, r->laps, sizeof *r->laps, laps, SEM_INVALID);
    ROWS(SOUND_SAMPLE, game->sound.samples, 128);
    ROWS(RACER_TRAIL, r->visual ? r->visual->glow.history : NULL, r->visual ? 15 : 0);
    ROWS(RACER_TRAIL_PAIR, r->trail_pairs, 15);
    ROWS(SOUND_TARGET, game->spatial.target, 32);
    ROWS(SOUND_CURRENT, game->spatial.current, 32);
    ROWS(SOUND_SPATIAL_SLOT, game->spatial.slot, 32);
    ROWS(SOUND_SOURCE, game->spatial.source, 32);
    ROWS(SOUND_MAPPING, game->spatial.samples, 64);
    ROWS(SOUND_POSITION, game->sound_geometry.positions, 32);
    ROWS(SOUND_TRACKING, game->sound_geometry.tracking, 2);
    rows(game, SEM_OWNER_PROFILE_RECORD, &player_profile.records, sizeof(RecordEntry), 352, SEM_INVALID);
    rows(game, SEM_OWNER_PROFILE_AWARD, &player_profile.race_awards, 8, 88, SEM_INVALID);
    ROWS(PROFILE_UNLOCK, player_profile.unlocks.rows, 4);
    rows(game, SEM_OWNER_PROFILE_BEST, &player_profile.best, sizeof(BestRound), 16, SEM_INVALID);
    ROWS(RECORD_ENTRY, &frontend_code_state, 1);
    ROWS(HUD_ENERGY_BLINK, game->hud.energy_icon_blinks, 15);
    ROWS(HUD_ROUTE_BLINK, game->hud.route_icon_blinks, 15);
    ROWS(RACE_SETUP, race_roster_entry, 1);
    const ShipBirds *birds = &r->birds;
    ROWS(BIRD, birds->entries, (unsigned)birds->count);
    for (unsigned k = 0; k < 17; ++k) {
        const BirdEntry *bird = owners[SEM_OWNER_BIRD].row[k];
        const ShipBirdRecord *state = bird ? (const ShipBirdRecord *)bird->state : NULL;
        owners[SEM_OWNER_BIRD_STATE].row[k] = readable(game, state, sizeof *state) ? state : NULL;
        owners[SEM_OWNER_BIRD_STATE].status[k] = !bird ? owners[SEM_OWNER_BIRD].status[k] : state ? SEM_INVALID : SEM_ABSENT;
    }
    const BackdropState *b = &r->backdrop.state;
    ROWS(BACKDROP_GROUP, b->groups, (unsigned)b->group_count);
    for (unsigned g = 0; g < 4; ++g) {
        bool group = owners[SEM_OWNER_BACKDROP_GROUP].row[g] != NULL;
        for (unsigned k = 0; k < 64; ++k) {
            bool live = group && b->sprite_count >= 0 && b->sprite_count <= 64 && k < (unsigned)b->sprite_count;
            bool valid = live && readable(game, b->sprites[g], (size_t)b->sprite_count * sizeof(BackdropSprite));
            owners[SEM_OWNER_BACKDROP_SPRITE].row[g * 64 + k] = valid ? &b->sprites[g][k] : NULL;
            owners[SEM_OWNER_BACKDROP_SPRITE].status[g * 64 + k] = live && b->sprites[g] ? SEM_INVALID : SEM_ABSENT;
            if (!group) owners[SEM_OWNER_BACKDROP_SPRITE].status[g * 64 + k] = owners[SEM_OWNER_BACKDROP_GROUP].status[g];
            else if (b->sprite_count < 0 || b->sprite_count > 64)
                owners[SEM_OWNER_BACKDROP_SPRITE].status[g * 64 + k] = SEM_INVALID;
        }
        for (unsigned k = 0; k < 9; ++k) {
            bool live = group && b->object_count >= 0 && b->object_count <= 9 && k < (unsigned)b->object_count;
            bool valid = live && readable(game, b->objects[g], (size_t)b->object_count * sizeof(BackdropObject));
            owners[SEM_OWNER_BACKDROP_OBJECT].row[g * 9 + k] = valid ? &b->objects[g][k] : NULL;
            owners[SEM_OWNER_BACKDROP_OBJECT].status[g * 9 + k] = live && b->objects[g] ? SEM_INVALID : SEM_ABSENT;
            if (!group) owners[SEM_OWNER_BACKDROP_OBJECT].status[g * 9 + k] = owners[SEM_OWNER_BACKDROP_GROUP].status[g];
            else if (b->object_count < 0 || b->object_count > 9)
                owners[SEM_OWNER_BACKDROP_OBJECT].status[g * 9 + k] = SEM_INVALID;
        }
    }
}

static SemStatus callback(const uint8_t *at, int32_t *value)
{
    void (*function)(void);
    memcpy(&function, at, sizeof function);
    if (!function) return SEM_ABSENT;
    static const struct { void (*function)(void); uint32_t pc; } functions[] = {
#define FUNCTION(fn, pc) {(void (*)(void))fn, pc}
        FUNCTION(ship_start_control, 0x801196cc), FUNCTION(ship_player_control, 0x80119d50),
        FUNCTION(ship_ai_control, 0x800e2d00), FUNCTION(ship_ai_hover, 0x800e5088),
        FUNCTION(ship_track_return, 0x800ef810), FUNCTION(ship_camera_countdown, 0x800e98cc),
        FUNCTION(ship_camera_update, 0x800f2ff4), FUNCTION(ship_camera_reverse, 0x800e9510),
        FUNCTION(ship_camera_player, 0x800e8e14), FUNCTION(ship_camera_attached, 0x800ea760),
        FUNCTION(ship_camera_alternate, 0x800e913c), FUNCTION(ship_camera_chase, 0x800ea0c8),
        FUNCTION(ship_camera_replay_orbit, 0x800e9cb4), FUNCTION(ship_camera_orbit, 0x800e9f14),
        FUNCTION(ship_camera_replay_fixed, 0x800ea3b4), FUNCTION(ship_camera_replay_select, 0x800ea56c),
        FUNCTION(ship_weapon_idle, 0x8015bc90), FUNCTION(ship_weapon_idle_launch, 0x8015bc7c),
        FUNCTION(ship_shield_launch, 0x8015baa4), FUNCTION(ship_shield_update, 0x8015bb58),
        FUNCTION(ship_pickup5_launch, 0x801535e4), FUNCTION(ship_pickup5_status_update, 0x80153780),
        FUNCTION(ship_pickup11_launch, 0x8015300c), FUNCTION(ship_pickup11_status_update, 0x801531b4),
        FUNCTION(ship_racer_clone_stamp_draw, 0x80153400), FUNCTION(ship_racer_clone_animate_draw, 0x80153a68),
        FUNCTION(ship_drain_launch, 0x80151f90), FUNCTION(ship_drain_update, 0x8015228c),
        FUNCTION(ship_drain_draw, 0x8015ba80), FUNCTION(ship_homing_launch, 0x8014c214),
        FUNCTION(ship_homing_update, 0x8014cb54), FUNCTION(ship_gate_hazard_launch, 0x8014d964),
        FUNCTION(ship_gate_hazard_update, 0x8014df60), FUNCTION(ship_gate_hazard_draw, 0x8015b9d0),
        FUNCTION(ship_mine_launch, 0x80151a84), FUNCTION(ship_mine_update, 0x80151c64),
        FUNCTION(ship_weapon_projectile_launch, 0x801549f8), FUNCTION(ship_weapon_projectile_update, 0x80154e34),
        FUNCTION(ship_effect_expanding_burst, 0x80155e40), FUNCTION(ship_track_wave_launch, 0x80150578),
        FUNCTION(ship_track_wave_update, 0x801508cc), FUNCTION(ship_missile_launch, 0x801587a8),
        FUNCTION(ship_missile_launch_minus, 0x801589c0), FUNCTION(ship_missile_launch_plus, 0x80158cbc),
        FUNCTION(ship_targeted_missile_launch, 0x80159aec), FUNCTION(ship_missile_update, 0x80158fa4),
        FUNCTION(ship_targeted_missile_update, 0x8015a45c), FUNCTION(ship_record_model_draw, 0x8015b188),
        FUNCTION(ship_record_model_pitch_draw, 0x8015b44c), FUNCTION(ship_record_model_first_draw, 0x8015b904),
#undef FUNCTION
    };
    for (unsigned i = 0; i < sizeof functions / sizeof *functions; ++i)
        if (function == functions[i].function) { *value = (int32_t)functions[i].pc; return SEM_OK; }
    return SEM_INVALID;
}

static SemStatus reference(const ShipGame *game, SemTransform transform, const uint8_t *at, int32_t *value)
{
    const void *pointer;
    memcpy(&pointer, at, sizeof pointer);
    if (!pointer) return SEM_ABSENT;
    if (transform == SEM_XFORM_REFERENCE) {
        for (unsigned owner = 1; owner < SEM_OWNER_GLOBAL; ++owner)
            for (unsigned k = 0; k < entity_count[owner]; ++k)
                if (owners[owner].row[k] == pointer) {
                    *value = (int32_t)(owner * SEM_ENTITY_MAX + k);
                    return SEM_OK;
                }
        return SEM_INVALID;
    }
    if (transform == SEM_XFORM_BIRD_MODEL) {
        if (!readable(game, pointer, 1)) return SEM_INVALID;
        const ShipBirds *birds = &game->race.birds;
        for (unsigned k = 0; k < SHIP_BIRD_GULLS; ++k)
            if (birds->gull_models[k] == pointer) { *value = (int32_t)(k + 1); return SEM_OK; }
        for (unsigned k = 0; k < SHIP_BIRD_BBIRDS; ++k)
            if (birds->bbird_models[k] == pointer) { *value = (int32_t)(k + 18); return SEM_OK; }
        return SEM_INVALID;
    }
    const Circuit *c = &game->race.circuit.circuit;
    const void *base = transform == SEM_XFORM_FACE ? (const void *)c->faces : (const void *)c->sections;
    int32_t count = transform == SEM_XFORM_FACE ? c->face_count : c->section_count;
    size_t stride = transform == SEM_XFORM_FACE ? sizeof *c->faces : sizeof *c->sections;
    if (count < 0 || !readable(game, base, (size_t)count * stride) ||
        !in_range(pointer, stride, base, (size_t)count * stride)) return SEM_INVALID;
    uintptr_t offset = (uintptr_t)pointer - (uintptr_t)base;
    if (offset % stride) return SEM_INVALID;
    *value = (int32_t)(offset / stride);
    return SEM_OK;
}

static void values(const ShipGame *game, SemObs obs, unsigned entity, const void *source)
{
    const SemDef *d = &SEM_REGISTRY[obs];
    int32_t out[SEM_ARITY_MAX];
    SemStatus status = SEM_OK;
    const uint8_t *at = source;
    for (unsigned i = 0; i < d->arity; ++i) {
        if (d->guest.transform == SEM_XFORM_CODE) status = callback(at, &out[i]);
        else if (d->guest.transform != SEM_XFORM_NONE) status = reference(game, d->guest.transform, at, &out[i]);
        else switch (d->type) {
        case SEM_S8: { int8_t v; memcpy(&v, at + i, 1); out[i] = v; break; }
        case SEM_U8: { uint8_t v; memcpy(&v, at + i, 1); out[i] = v; break; }
        case SEM_S16: { int16_t v; memcpy(&v, at + 2 * i, 2); out[i] = v; break; }
        case SEM_U16: { uint16_t v; memcpy(&v, at + 2 * i, 2); out[i] = v; break; }
        default: memcpy(&out[i], at + 4 * i, 4); break;
        }
        if (status != SEM_OK) break;
    }
    item(obs, entity, status, out);
}

static void global(const ShipGame *game, SemObs obs)
{
    const ShipGameRace *r = &game->race;
    int32_t v[SEM_ARITY_MAX];
#define SCALAR(id, expression) case SEM_##id: v[0] = (int32_t)(expression); break
#define ARRAY(id, expression) case SEM_##id: values(game, obs, 0, expression); return
    switch (obs) {
    SCALAR(RACE_CLOCK, r->timing.ticks); SCALAR(RACE_TICK, r->frame_clock);
    SCALAR(RACE_SPEED_SCALE, r->speed_scale); SCALAR(RACE_PHYSICS_SHIFT, r->physics_shift);
    ARRAY(RACE_COUNTDOWN_FLAGS, &race_countdown_state); SCALAR(RACE_COUNTDOWN, race_countdown_state.countdown);
    ARRAY(RACE_COUNTDOWN_TAIL, &race_countdown_state.exit_timer); SCALAR(RACE_START_COUNTDOWN, r->start_timer);
    SCALAR(RACE_MODE, r->playback_mode); SCALAR(RACE_PHASE, race_phase);
    SCALAR(RACE_VIEWED, race_primary_racer_index); SCALAR(RACE_RESTART, r->exit_pending);
    SCALAR(RACE_RACERS, race_racer_count); SCALAR(RACE_STRONG_PADS, r->grid.boosted_handling);
    SCALAR(RACE_RANDOM_A, game->random_query); SCALAR(CONTROL_EDGE_PENDING, game->session.input_pending);
    SCALAR(CONTROL_EDGE_LATCHED, game->session.input_latched); SCALAR(EFFECT_RANDOM, cosmetic_random);
    ARRAY(WRECK_COUNTERS, r->wrecks); SCALAR(PICKUP_RESERVATION, r->four_reserved);
    ARRAY(PICKUP_TARGETS, r->targeted); ARRAY(PICKUP_FIVE_TIMERS, r->timers5); ARRAY(PICKUP_ELEVEN_TIMERS, r->timers11);
    SCALAR(PARTICLE_FREE_COUNT, r->particles.free_count); ARRAY(PARTICLE_FREE_STACK, r->particles.free_indices);
    ARRAY(DEBRIS_RING, &r->debris.debris.mask); ARRAY(TRAIL_RING, &r->debris.trails.mask);
    SCALAR(TRAIL_ENABLED, r->debris.trails_enabled); ARRAY(BACKDROP_COUNTS, &r->backdrop.state);
    ARRAY(BACKDROP_FLAGS, r->backdrop.state.flags); SCALAR(SOUND_UPLOADED_BYTES, game->sound.uploaded_bytes);
    SCALAR(SOUND_ENABLED, game->sound.reverb.enabled);
    SCALAR(SOUND_REVERB_RESERVED, game->sound.reverb.reserved);
    SCALAR(SOUND_REVERB_ACTIVE, game->sound.reverb.active);
    SCALAR(SOUND_VOICE_CALLBACKS, game->sound.voice_callbacks_enabled);
    SCALAR(SOUND_READY, game->sound.ready); SCALAR(SOUND_CD_VOLUME, game->sound.cd_volume);
    ARRAY(SOUND_MASTER_VOLUME, game->sound.master_volume);
    SCALAR(SOUND_VOICE_CURSOR, game->sound.voice_cursor);
    SCALAR(SOUND_RELEASE_MASK, game->sound.release_mask); SCALAR(SOUND_MUTE_TICKS, game->sound.mute_ticks);
    SCALAR(BIRD_COUNT, r->birds.count); SCALAR(BIRD_GULL_COUNT, r->birds.gull_count);
    SCALAR(BIRD_BBIRD_COUNT, r->birds.bbird_count);
    ARRAY(ENGINE_PULSE, game->sound_engine.pulse); SCALAR(ENGINE_ACTIVE, game->sound_engine.active);
    SCALAR(ENGINE_REVERB, game->sound_engine.reverb_level); SCALAR(ENGINE_REVERB_GATE, game->sound_engine.reverb_gate);
    case SEM_SOUND_OUTPUT: v[0] = game->sound.reverb.depth; v[1] = game->sound.output_mode; break;
    SCALAR(SOUND_REVERB_BLOCKED, race_split_screen); SCALAR(RACE_SECOND_VIEWED, race_secondary_racer_index);
    SCALAR(RACE_POLL_TIME, r->timing.clock); SCALAR(RACE_PREVIOUS_TIME, r->timing.previous_clock);
    SCALAR(RACE_UPDATE_DELTA, r->timing.delta); SCALAR(RACE_AUX_CLOCK, r->timing.auxiliary_clock);
    SCALAR(RACE_PULSE_CLOCK, r->timing.pulse_clock); ARRAY(HUD_ENERGY_TARGET, r->energy);
    ARRAY(HUD_ENERGY_DISPLAY, r->energy_display); ARRAY(HUD_ENERGY_FRACTION, r->energy_fraction);
    ARRAY(HUD_TIMERS, game->hud.standing_flash_timers); ARRAY(RACE_TALLIES, game->challenge_tallies);
    ARRAY(RACE_SCORES, game->challenge_scores); SCALAR(RACE_TARGET, race_replay_target_index);
    SCALAR(HUD_PAUSE, r->fade_value);
    SCALAR(HUD_SHADE, game->host ? game->host->display.dither_enabled : 0);
    SCALAR(HUD_DISABLED, r->hud_mode); SCALAR(RACE_POSITIONS_PER_LAP, r->circuit.lap_length);
    SCALAR(RACE_ROUTE_COUNT, r->circuit.route_count);
    SCALAR(RACE_ACTIVE_ORDER_COUNT, r->grid.active_count);
    /* Missing original storage stays unavailable; its policy determines
     * whether it is unresolved coverage or an audited native64 exclusion. */
    case SEM_SOUND_RETAINED_6C: case SEM_SOUND_RETAINED_6E: case SEM_SOUND_RETAINED_73:
    case SEM_SOUND_CURSOR_RETAINED: case SEM_BIRD_UNUSED_COUNT:
        item(obs, 0, SEM_UNAVAILABLE, NULL); return;
    default: item(obs, 0, SEM_INVALID, NULL); return;
    }
#undef ARRAY
#undef SCALAR
    item(obs, 0, SEM_OK, v);
}

static void fields(const ShipGame *game, SemBoundary boundary)
{
    collect(game);
    for (unsigned obs = 0; obs < SEM_OBS_COUNT; ++obs) {
        const SemDef *d = &SEM_REGISTRY[obs];
        SemOwner owner = d->guest.owner;
        if (owner == SEM_OWNER_NONE || !(d->boundaries & SEM_AT_BIT(boundary))) continue;
        if (obs == SEM_WEAPON_UNKNOWN_48 || obs == SEM_WEAPON_UNKNOWN_55) {
            for (unsigned k = 0; k < d->entities; ++k) item(obs, k, SEM_UNAVAILABLE, NULL);
            continue;
        }
        if (owner == SEM_OWNER_GLOBAL) { global(game, obs); continue; }
        for (unsigned k = 0; k < d->entities; ++k) {
            const uint8_t *row = owners[owner].row[k];
            if (!row) { item(obs, k, owners[owner].status[k], NULL); continue; }
            if (owner == SEM_OWNER_DRAWENV_A || owner == SEM_OWNER_DRAWENV_B) {
                const ShipViewport *view = (const ShipViewport *)row;
                if (!view->draw) {
                    if (obs == SEM_DRAWENV_A_CLIP || obs == SEM_DRAWENV_B_CLIP)
                        values(game, obs, k, (const uint8_t *)&view->clip);
                    else item(obs, k, SEM_ABSENT, NULL);
                    continue;
                }
                if (!readable(game, view->draw, sizeof *view->draw)) {
                    item(obs, k, SEM_INVALID, NULL);
                    continue;
                }
                row = (const uint8_t *)view->draw;
            }
            if (obs == SEM_PARTICLE_SECTION && !((const ParticlePoolRecord *)row)->body.active) {
                item(obs, k, SEM_ABSENT, NULL); continue;
            }
            /* Free weapon records keep the previous circuit's section (semantic_guest.c). */
            if (obs == SEM_WEAPON_SECTION && !((const CallbackRecord *)row)->active) {
                item(obs, k, SEM_ABSENT, NULL); continue;
            }
            if (obs == SEM_BIRD_CALLBACK0 || obs == SEM_BIRD_CALLBACK1 || obs == SEM_BIRD_CALLBACK2) {
                const BirdEntry *bird = (const BirdEntry *)row;
                const ShipBirds *birds = &game->race.birds;
                int32_t identity;
                /* Native dispatch uses these real frame-bank owners instead
                 * of three redundant per-entry function pointers. */
                if (bird->wing_frames == &birds->gull_frames)
                    identity = obs == SEM_BIRD_CALLBACK0 ? (int32_t)0x800fc7b0 :
                               obs == SEM_BIRD_CALLBACK1 ? (int32_t)0x800fa9f4 : (int32_t)0x800fa864;
                else if (bird->wing_frames == &birds->bbird_frames)
                    identity = obs == SEM_BIRD_CALLBACK0 ? (int32_t)0x800fc688 :
                               obs == SEM_BIRD_CALLBACK1 ? (int32_t)0x800fbd78 : (int32_t)0x800fbeb8;
                else { item(obs, k, bird->wing_frames ? SEM_INVALID : SEM_ABSENT, NULL); continue; }
                item(obs, k, SEM_OK, &identity);
                continue;
            }
            size_t offset = owner >= SEM_OWNER_SCENE_SLOT ? pool_fields[obs].offset : native_fields[obs].offset;
            values(game, obs, k, row + offset);
        }
    }
}

void semantic_native_sample(const ShipGame *game, SemBoundary boundary)
{
    semantic_native_sample_at(game, boundary, (uint32_t)ship_psyz_clock()->fields);
}

void semantic_native_sample_at(const ShipGame *game, SemBoundary boundary, uint32_t field)
{
    if (boundary == SEM_AT_SESSION_ENTER) {
        sn.session = sn.sessions++;
        sn.start = sn.update = 0;
        sn.started = false;
        sn.session_field = field;
        sn.session_draws = game->bios_random.draws;
    } else if (boundary == SEM_AT_START) {
        sn.start = sn.started ? sn.start + 1 : 0;
        sn.started = true;
        sn.update = 0;
        sn.start_field = field;
    }
    sn.sample_at = sn.used;
    sn.items = 0;
    hash_boundary = boundary;
    word(SEM_MAGIC); word(boundary); word(sn.session); word(sn.start); word(sn.update); word(0); word(0);
    int32_t v[2] = {(int32_t)(field - sn.session_field), 0};
    if (SEM_REGISTRY[SEM_LIFECYCLE_FIELD_SESSION].boundaries & SEM_AT_BIT(boundary))
        item(SEM_LIFECYCLE_FIELD_SESSION, 0, SEM_OK, v);
    if (SEM_REGISTRY[SEM_LIFECYCLE_FIELD_START].boundaries & SEM_AT_BIT(boundary)) {
        v[0] = (int32_t)(field - sn.start_field);
        item(SEM_LIFECYCLE_FIELD_START, 0, SEM_OK, v);
    }
    if (SEM_REGISTRY[SEM_RNG_BIOS_STATE].boundaries & SEM_AT_BIT(boundary)) {
        v[0] = (int32_t)game->bios_random.state;
        item(SEM_RNG_BIOS_STATE, 0, SEM_OK, v);
    }
    if (SEM_REGISTRY[SEM_RNG_SESSION_DRAWS].boundaries & SEM_AT_BIT(boundary)) {
        uint32_t draws = game->bios_random.draws - sn.session_draws;
        v[0] = (int32_t)draws; v[1] = draws ? (int32_t)game->bios_random.state : 0;
        item(SEM_RNG_SESSION_DRAWS, 0, SEM_OK, v);
    }
    fields(game, boundary);
    if (!sn.overflow) {
        sem_put32(sn.bytes + sn.sample_at + 20, sn.items);
        sem_put32(sn.bytes + sn.sample_at + 24, (uint32_t)((sn.used - sn.sample_at) / 4 - SEM_HEADER_WORDS));
    }
    if (hash_out) {
        uint64_t hash = 14695981039346656037u;
        for (size_t i = sn.sample_at; i < sn.used; ++i) hash = (hash ^ sn.bytes[i]) * 1099511628211u;
        fprintf(hash_out, "%u %u %u %u %016llx%s\n", (unsigned)boundary, sn.session, sn.start, sn.update,
                (unsigned long long)hash, sn.overflow ? " overflow" : "");
    }
    if (boundary == SEM_AT_UPDATE) ++sn.update;
}

size_t semantic_native_take(const uint8_t **bytes)
{
    size_t n = sn.used;
    if (sn.overflow) { sem_put32(sn.bytes, SEM_OVERFLOW); n = 4; }
    *bytes = sn.bytes;
    sn.used = 0;
    sn.overflow = false;
    return n;
}
