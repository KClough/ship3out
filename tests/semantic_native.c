/* Native pointers must retain identity without truncation, stale pool rows
 * stay observable, and invalid owners/callbacks fail closed without mutation. */
#include "semantic_native.h"
#include "game_state.h"
#include "ai_control.h"
#include "camera_simulation.h"
#include "random_records.h"
#include "pal.h"
#include "ship_physics.h"
#include "weapon_dispatch.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

typedef struct { SemStatus status; unsigned arity; const uint8_t *values; } Value;
static ShipGameHeaps heaps;
static ShipGame game = {.heaps = &heaps};
static const uint8_t *sample;
static size_t sample_size;

static Value value(SemObs obs, unsigned entity)
{
    assert(sample_size >= SEM_HEADER_WORDS * 4 && sem_get32(sample) == SEM_MAGIC);
    size_t at = SEM_HEADER_WORDS * 4;
    unsigned items = sem_get32(sample + 20);
    for (unsigned i = 0; i < items; ++i) {
        assert(at + 8 <= sample_size);
        uint32_t id = sem_get32(sample + at), kind = sem_get32(sample + at + 4);
        unsigned arity = kind >> 8;
        at += 8;
        assert(at + arity * 4 <= sample_size);
        if (id == ((uint32_t)obs | entity << 16))
            return (Value){kind & 0xff, arity, sample + at};
        at += arity * 4;
    }
    assert(!"required item missing from native sample");
    abort();
}

static void equals(SemObs obs, unsigned entity, uint32_t expected)
{
    Value v = value(obs, entity);
    assert(v.status == SEM_OK && v.arity == 1 && sem_get32(v.values) == expected);
}

static void capture(SemBoundary boundary)
{
    ShipGame *before = malloc(sizeof game);
    assert(before);
    memcpy(before, &game, sizeof game);
    ShipPsyzClock clock = *ship_psyz_clock();
    semantic_native_sample(&game, boundary);
    sample_size = semantic_native_take(&sample);
    assert(!memcmp(before, &game, sizeof game));
    assert(!memcmp(&clock, ship_psyz_clock(), sizeof clock));
    free(before);
}

static void unknown_callback(void) {}

int main(void)
{
    game.racers.ships = (Ship *)heaps.main_heap;
    for (unsigned k = 0; k < 15; ++k) game.racers.ships[k].ship_index = k;
    Circuit *c = &game.race.circuit.circuit;
    c->sections = (Section *)(heaps.main_heap + 0x10000);
    c->section_count = 4;
    game.race.circuit.route_count = 4;
    game.race.laps = (LapSlot *)(heaps.main_heap + 0x60000);
    game.race.laps[3].pos = -7;
    game.race.laps[639].pos = 12345;
    Ship *ship = &game.racers.ships[0];
    ship->section = &c->sections[3];
    ship->handler = ship_ai_control;
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)ship->section > UINT32_MAX); /* Exercise the native-width path. */
#endif
    race_racer_count = 1;
    race_racers[0].recording = (Recording){.clock = 1234, .extra = 1, .stream_ptr_pad = {0xab, 0xcd, 0xef}};
    race_racers[0].remote = (Recording){.clock = -5678, .classes = {[14] = 5}, .ships = {7},
                                      .extra = 0, .stream_ptr_pad = {0xfe, 0xdc, 0xba}};
    ShipDroid *droid = &race_racers[0].droid;
    *droid = (ShipDroid){.section = &c->sections[2], .pos = {-3, 4, 5, 0x12345678},
                        .yaw = -5, .turn = 67, .timer = 0x1234,
                        .handler = unknown_callback, .state = 3, .height = -1234};
    droid->push_pad[3] = 0x81;
    game.assets.weapons = (CallbackRecord *)(heaps.main_heap + 0x20000);
    game.assets.weapons[29].active = -7; /* Spent records retain meaningful state. */
    game.assets.weapons[29].launch_heading[2] = -177;
    game.assets.weapons[29].angle_x = 1234;
    game.assets.weapons[29].callback = ship_weapon_idle;
    game.race.particles.records = (ParticlePoolRecord *)(heaps.main_heap + 0x80000);
    game.race.particles.records[28].body.id = 4;
    game.race.particles.records[28].body.active = 0;
    game.race.particles.records[29].body.id = 0;
    game.race.particles.records[29].body.active = 1;
    game.race.particles.records[29].body.data0 = 0x12345678;
    game.race.particles.records[29].body.section = &c->sections[3];
    game.race.debris.trails_enabled = true;
    game.race.debris.trails.records = (DebrisRecord *)(heaps.main_heap + 0x70000);
    DebrisRecord *trails = game.race.debris.trails.records;
    trails[2].lifecycle[0] = 1; /* The even record admits both pair members. */
    trails[3].position[0] = 0x12345678;
    trails[62].lifecycle[0] = 1; /* No consumer reaches the final pair. */
    ShipBirds *birds = &game.race.birds;
    birds->entries = (BirdEntry *)(heaps.main_heap + 0x30000);
    birds->count = 1;
    birds->gull_count = 7;
    birds->bbird_count = 9;
    ShipBirdRecord *record = (ShipBirdRecord *)(heaps.main_heap + 0x40000);
    birds->entries[0].state = (uint8_t *)record;
    birds->entries[0].wing_frames = &birds->gull_frames;
    record->model = (ObjectHeader *)(heaps.main_heap + 0x50000);
    birds->gull_models[2] = birds->gull_models[5] = record->model;
    game.bios_random.state = 0x87654321u;
    game.bios_random.draws = 4;
    game.sound.reverb.enabled = 0xa1;
    game.sound.reverb.reserved = 0xb2;
    game.sound.reverb.active = 0xc3;
    game.sound.voice_callbacks_enabled = 0xd4;
    game.sound.ready = 0xe5;
    game.sound.cd_volume = 0xf6;
    game.sound.master_volume[0] = 0x17;
    game.sound.master_volume[1] = 0x28;
    game.sound.voice_cursor = 0x13;
    game.entry = (RosterEntry){
        .startup_tag = 0x25345327, .track_id = 6, .boot_random_roll = 12, .speed_class = 3,
        .music_volume = -1234, .sfx_volume = 77, .card_word_0c = -13, .card_word_0e = 91,
        .card_entry_04 = 42, .weapons_enabled = 1, .card_entry_06 = 15, .camera_preset = 2,
        .display_offset_x = -16, .display_offset_y = 18,
        .local_p1_name = "FIRST", .local_p2_name = "SECOND",
        .remote_p1_name = "THIRD", .remote_p2_name = "FOURTH",
        .split_vertical = 1, .widescreen = 0, .ship_class_pool = {2, 4, 6, 1}, .entrant_count = 7,
    };
    race_roster_entry = &game.entry;
    capture(SEM_AT_SESSION_ENTER);
    capture(SEM_AT_START);
    equals(SEM_RACE_SETUP_STARTUP_TAG, 0, 0x25345327);
    equals(SEM_RACE_SETUP_TRACK, 0, 6);
    equals(SEM_RACE_SETUP_BOOT_ROLL, 0, 12);
    equals(SEM_RACE_SETUP_SPEED, 0, 3);
    equals(SEM_RACE_SETUP_MUSIC_VOLUME, 0, (uint32_t)-1234);
    equals(SEM_RACE_SETUP_SFX_VOLUME, 0, 77);
    Value card_words = value(SEM_RACE_SETUP_CARD_WORDS, 0);
    assert(card_words.status == SEM_OK && card_words.arity == 2 &&
           sem_get32(card_words.values) == (uint32_t)-13 && sem_get32(card_words.values + 4) == 91);
    Value card_options = value(SEM_RACE_SETUP_CARD_OPTIONS, 0);
    assert(card_options.status == SEM_OK && card_options.arity == 4 &&
           sem_get32(card_options.values) == 42 && sem_get32(card_options.values + 4) == 1 &&
           sem_get32(card_options.values + 8) == 15 && sem_get32(card_options.values + 12) == 2);
    Value local_names = value(SEM_RACE_SETUP_LOCAL_NAMES, 0), remote_names = value(SEM_RACE_SETUP_REMOTE_NAMES, 0);
    assert(local_names.status == SEM_OK && local_names.arity == 18 &&
           sem_get32(local_names.values) == 'F' && sem_get32(local_names.values + 9 * 4) == 'S');
    assert(remote_names.status == SEM_OK && remote_names.arity == 18 &&
           sem_get32(remote_names.values) == 'T' && sem_get32(remote_names.values + 9 * 4) == 'F');
    equals(SEM_RACE_SETUP_RACER_COUNT, 0, 7);
    equals(SEM_RACER_RECORDING_CLOCK, 0, 1234);
    equals(SEM_RACER_REMOTE_CLOCK, 0, (uint32_t)-5678);
    Value remote_roster = value(SEM_RACER_REMOTE_ROSTER, 0);
    assert(remote_roster.status == SEM_OK && remote_roster.arity == 30 &&
           sem_get32(remote_roster.values + 14 * 4) == 5 && sem_get32(remote_roster.values + 15 * 4) == 7);
    Value local_tail = value(SEM_RACER_RECORDING_EXTRA, 0), remote_tail = value(SEM_RACER_REMOTE_EXTRA, 0);
    assert(local_tail.status == SEM_OK && local_tail.arity == 4 && sem_get32(local_tail.values) == 1 &&
           sem_get32(local_tail.values + 4) == 0xab && sem_get32(local_tail.values + 12) == 0xef);
    assert(remote_tail.status == SEM_OK && remote_tail.arity == 4 && sem_get32(remote_tail.values) == 0 &&
           sem_get32(remote_tail.values + 4) == 0xfe && sem_get32(remote_tail.values + 12) == 0xba);
    equals(SEM_SHIP_RACE_SECTION, 0, 3);
    equals(SEM_SHIP_CONTROL_HANDLER, 0, 0x800e2d00u);
    equals(SEM_RACER_UNKNOWN_2F0, 0, 2);
    Value droid_vectors = value(SEM_RACER_UNKNOWN_2F8, 0);
    assert(droid_vectors.status == SEM_OK && droid_vectors.arity == 12 &&
           sem_get32(droid_vectors.values) == (uint32_t)-3 &&
           sem_get32(droid_vectors.values + 12) == 0x12345678 &&
           sem_get32(droid_vectors.values + 44) == 0x81000000);
    Value droid_turn = value(SEM_RACER_UNKNOWN_328, 0);
    assert(droid_turn.status == SEM_OK && droid_turn.arity == 4 &&
           sem_get32(droid_turn.values) == (uint16_t)-5 && sem_get32(droid_turn.values + 12) == 67);
    equals(SEM_RACER_DROID_TIMER, 0, 0x1234);
    equals(SEM_RACER_RACE_STATE, 0, 3);
    equals(SEM_RACER_RACE_RESCUE, 0, (uint32_t)-1234);
    equals(SEM_WEAPON_LIFE, 29, (uint32_t)-7);
    Value heading = value(SEM_WEAPON_LAUNCH_HEADING, 29);
    assert(heading.status == SEM_OK && heading.arity == 3 && sem_get32(heading.values + 8) == (uint32_t)-177);
    Value angles = value(SEM_WEAPON_ANGLES, 29);
    assert(angles.status == SEM_OK && angles.arity == 2 && sem_get32(angles.values) == 1234);
    Value fourth = value(SEM_WEAPON_UNKNOWN_48, 29);
    assert(fourth.status == SEM_UNAVAILABLE && fourth.arity == 0);
    equals(SEM_WEAPON_CALLBACK, 29, 0x8015bc90u);
    Value tail = value(SEM_WEAPON_UNKNOWN_55, 29);
    assert(tail.status == SEM_UNAVAILABLE && tail.arity == 0);
    equals(SEM_BIRD_STATE_VALUE, 0, 3); /* First matching alias wins. */
    equals(SEM_BIRD_CALLBACK0, 0, 0x800fc7b0u);
    equals(SEM_BIRD_CALLBACK1, 0, 0x800fa9f4u);
    equals(SEM_BIRD_CALLBACK2, 0, 0x800fa864u);
    equals(SEM_SOUND_ENABLED, 0, 0xa1);
    equals(SEM_SOUND_REVERB_RESERVED, 0, 0xb2);
    equals(SEM_SOUND_REVERB_ACTIVE, 0, 0xc3);
    equals(SEM_SOUND_VOICE_CALLBACKS, 0, 0xd4);
    equals(SEM_SOUND_READY, 0, 0xe5);
    equals(SEM_SOUND_CD_VOLUME, 0, 0xf6);
    equals(SEM_SOUND_VOICE_CURSOR, 0, 0x13);
    Value volumes = value(SEM_SOUND_MASTER_VOLUME, 0);
    assert(volumes.status == SEM_OK && volumes.arity == 2);
    assert(sem_get32(volumes.values) == 0x17 && sem_get32(volumes.values + 4) == 0x28);
    assert(value(SEM_SOUND_RETAINED_6C, 0).status == SEM_UNAVAILABLE);
    assert(value(SEM_SOUND_RETAINED_6E, 0).status == SEM_UNAVAILABLE);
    assert(value(SEM_SOUND_RETAINED_73, 0).status == SEM_UNAVAILABLE);
    assert(value(SEM_SOUND_CURSOR_RETAINED, 0).status == SEM_UNAVAILABLE);
    equals(SEM_BIRD_COUNT, 0, 1);
    equals(SEM_BIRD_GULL_COUNT, 0, 7);
    equals(SEM_BIRD_BBIRD_COUNT, 0, 9);
    assert(value(SEM_BIRD_UNUSED_COUNT, 0).status == SEM_UNAVAILABLE);
    equals(SEM_RACE_ROUTE_COUNT, 0, 4);
    equals(SEM_LAP_SLOT_POSITION, 3, (uint32_t)-7);
    assert(value(SEM_LAP_SLOT_POSITION, 4).status == SEM_ABSENT);
    assert(value(SEM_LAP_SLOT_POSITION, 639).status == SEM_ABSENT);
    assert(value(SEM_PARTICLE_POSITION, 28).status == SEM_ABSENT);
    Value particle_position = value(SEM_PARTICLE_POSITION, 29);
    assert(particle_position.status == SEM_OK && particle_position.arity == 3 &&
           sem_get32(particle_position.values) == 0x12345678);
    assert(value(SEM_TRAIL_POSITION, 0).status == SEM_ABSENT);
    assert(value(SEM_TRAIL_POSITION, 1).status == SEM_ABSENT);
    Value trail_position = value(SEM_TRAIL_POSITION, 3);
    assert(trail_position.status == SEM_OK && trail_position.arity == 3 &&
           sem_get32(trail_position.values) == 0x12345678);
    assert(value(SEM_TRAIL_POSITION, 62).status == SEM_ABSENT);
    assert(value(SEM_TRAIL_POSITION, 63).status == SEM_ABSENT);

    /* A winning racer can change shots while a temporary view retains the old one. */
    race_racers[0].f39c = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_replay_select;
    race_racers[0].saved_f39c = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_replay_orbit;
    capture(SEM_AT_UPDATE);
    equals(SEM_RACER_CAMERA_HANDLER, 0, 0x800ea56cu);
    equals(SEM_RACER_CAMERA_SAVED_HANDLER, 0, 0x800e9cb4u);
    race_racers[0].f39c = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_orbit;
    race_racers[0].saved_f39c = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_replay_fixed;
    capture(SEM_AT_UPDATE);
    equals(SEM_RACER_CAMERA_HANDLER, 0, 0x800e9f14u);
    equals(SEM_RACER_CAMERA_SAVED_HANDLER, 0, 0x800ea3b4u);

    ship->flags = 0x40;
    ship->thrust_scalar = -255;
    ship_physics_install_rescue(ship, &race_racers[0], unknown_callback);
    assert(ship->handler == unknown_callback && ship->flags == 0x41 &&
           ship->thrust_scalar == 0 && ship->timer == 500);
    capture(SEM_AT_UPDATE);
    equals(SEM_RACER_RACE_STATE, 0, 2);
    equals(SEM_RACER_RACE_RESCUE, 0, 0x400);

    ship->section = (Section *)((uintptr_t)&c->sections[3] + 1);
    ship->handler = unknown_callback;
    race_racers[0].camera = (ViewCamera *)(uintptr_t)1;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_SHIP_RACE_SECTION, 0).status == SEM_INVALID);
    assert(value(SEM_SHIP_CONTROL_HANDLER, 0).status == SEM_INVALID);
    assert(value(SEM_CAMERA_SECTION, 0).status == SEM_INVALID);
    assert(value(SEM_CAMERA_OBJECT_REF, 0).status == SEM_INVALID);

    race_roster_entry = NULL;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_RACE_SETUP_RACER_COUNT, 0).status == SEM_ABSENT);
    race_roster_entry = (RosterEntry *)((uint8_t *)&game + sizeof game - sizeof(uint32_t));
    capture(SEM_AT_UPDATE);
    assert(value(SEM_RACE_SETUP_RACER_COUNT, 0).status == SEM_INVALID);
    race_roster_entry = &game.entry;

    c->section_count = game.race.circuit.route_count = 640;
    capture(SEM_AT_UPDATE);
    equals(SEM_LAP_SLOT_POSITION, 639, 12345);
    game.race.circuit.route_count = 641;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    assert(value(SEM_LAP_SLOT_POSITION, 639).status == SEM_INVALID);
    game.race.circuit.route_count = -1;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    c->section_count = 3;
    game.race.circuit.route_count = 4;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    c->section_count = -1;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    c->section_count = 4;
    game.race.laps = NULL;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_INVALID);
    game.race.circuit.route_count = 0;
    capture(SEM_AT_UPDATE);
    assert(value(SEM_LAP_SLOT_POSITION, 0).status == SEM_ABSENT);
    game.race.circuit.route_count = 4;
    game.race.laps = (LapSlot *)(heaps.main_heap + 0x60000);
    capture(SEM_AT_UPDATE);
    equals(SEM_LAP_SLOT_POSITION, 3, (uint32_t)-7);
    assert(value(SEM_LAP_SLOT_POSITION, 639).status == SEM_ABSENT);
    birds->count = 18;
    race_racer_count = 17; /* Beyond the 16 rows retail and native reserve. */
    capture(SEM_AT_UPDATE);
    assert(value(SEM_BIRD_STATE_VALUE, 0).status == SEM_INVALID);
    assert(value(SEM_RACER_UNKNOWN_2F0, 15).status == SEM_INVALID);
    capture(SEM_AT_START);
    assert(sem_get32(sample + 12) == 1 && sem_get32(sample + 16) == 0);
    capture(SEM_AT_UPDATE);
    assert(sem_get32(sample + 12) == 1 && sem_get32(sample + 16) == 0);

    for (unsigned k = 0; k < 256; ++k) semantic_native_sample(&game, SEM_AT_UPDATE);
    sample_size = semantic_native_take(&sample);
    assert(sample_size == 4 && sem_get32(sample) == SEM_OVERFLOW);
    capture(SEM_AT_UPDATE);
    assert(sample_size > SEM_HEADER_WORDS * 4 && sem_get32(sample) == SEM_MAGIC);

    /* The sim-invariance hash: one keyed line per sample, its FNV-1a over the
     * sample's encoding, a different hash for different state, and in detail
     * one keyed line per observation. */
    FILE *hashes = tmpfile();
    assert(hashes);
    semantic_native_hash_to(hashes, false);
    capture(SEM_AT_UPDATE);
    uint64_t want = 14695981039346656037u;
    for (size_t i = 0; i < sample_size; ++i) want = (want ^ sample[i]) * 1099511628211u;
    game.race.laps[3].pos = -8;
    capture(SEM_AT_UPDATE);
    game.race.laps[3].pos = -7;
    semantic_native_hash_to(hashes, true);
    capture(SEM_AT_UPDATE);
    semantic_native_hash_to(NULL, false);
    capture(SEM_AT_UPDATE);
    rewind(hashes);
    static char line[1 << 16]; /* an observation can carry hundreds of words */
    unsigned boundary, session, start, update[2];
    unsigned long long hash[2];
    for (unsigned k = 0; k < 2; ++k) {
        assert(fgets(line, sizeof line, hashes));
        assert(sscanf(line, "%u %u %u %u %llx", &boundary, &session, &start, &update[k], &hash[k]) == 5);
        assert(boundary == SEM_AT_UPDATE && session == 0 && start == 1 && !strstr(line, "overflow"));
    }
    assert(hash[0] == want && hash[1] != hash[0] && update[1] == update[0] + 1);
    unsigned details = 0;
    bool lap = false;
    while (fgets(line, sizeof line, hashes)) {
        char name[128];
        unsigned entity, status;
        if (sscanf(line, "%u %u %u %u %127s %u %u", &boundary, &session, &start, &update[0], name, &entity,
                   &status) == 7) {
            ++details;
            lap |= strstr(line, " fffffff9") && entity == 3;
            continue;
        }
        assert(sscanf(line, "%u %u %u %u %llx", &boundary, &session, &start, &update[0], &hash[0]) == 5);
        assert(update[0] == update[1] + 1 && !fgets(line, sizeof line, hashes));
    }
    assert(details > 1 && lap);
    fclose(hashes);
    puts("native semantic identities, invalid owners, restart, overflow and sim hashes: ok");
    return 0;
}
