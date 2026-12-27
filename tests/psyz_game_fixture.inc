/* Shared SPU, geometry and game state for the ordered retail capture and
 * the independently seeded collision checks. A NULL path checks invariants
 * without writing the capture stream. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wipe/spu.h"
#include "sound_state.h"
#include "sound_spatial.h"
#include "sound_geometry.h"
#include "sound_engine.h"
#include "sound_effects.h"
#include "sound_game.h"
#include "gate_hazard.h"
#include "pickup_install.h"
#include "ship_control.h"
#include "output_list.h"
#include "racer_damage.h"
#include "race_rules.h"
#include "rescue_droid.h"
#include "weapon_projectile.h"
#include "weapon_mine.h"
#include "track_wave.h"
#include "weapon_missile.h"
#include "weapon_dispatch.h"

#include "record_models.h"
#include <stddef.h>
#include "events.h"
#include "event_data.h"
#include "asset.h"
#include "object_header.h"
#include "wipe/gte.h"
#include <libspu.h>
#include "libspu_private.h"
#include "pal.h"
#include "gte_state.h"
#define BASE 0x1f801c00u
#define RETURN_PC 0x80001000u
#define CALLBACK_PC 0x80001004u
#define STACK 0x801ff000u
#define RAM_SIZE 0x80000u
static FILE *output;
static ShipSoundState *sound;
static ShipSoundSpatial *spatial;
static uint8_t *ram_before, *ram_after;
static unsigned cases, captures;
typedef struct { ShipSoundState *sound; unsigned action, calls; uint32_t order; } Completion;
static Completion *completion;
static void completed(void *context, int32_t slot)
{
    Completion *c = context;
    assert(c == completion && c->sound == sound && slot >= 0 && slot < 24);
    ++c->calls; c->order = (c->order << 5) | (uint32_t)(slot + 1);
    if (c->action == 1) sound->slots[slot].flags = 0;
    if (c->action == 2) {
        sound->slots[slot].flags = 6;
        sound->channels[3].owner = 6;
    }
}
static void emit(uint32_t value)
{
    if (!output) return;
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((value >> (i * 8)) & 255u, output) != EOF);
}
static void sample_words(unsigned i, uint32_t words[5])
{
    ShipSoundSample *s = &sound->samples[i];
    words[0] = s->spu_addr; words[1] = s->size; words[2] = s->spu_addr2;
    words[3] = s->size2; words[4] = (uint32_t)s->base_pitch;
}
/* The reference fixture seeds retail channel +0x20 with 0x76543210+i and slot
 * +0x1d..+0x1f with 91 a2 b3. G stores neither and retail never writes them,
 * so the captures carry the seeds. */
static void channel_words(unsigned i, uint32_t words[9])
{
    ShipSoundChannel *c = &sound->channels[i];
    uint32_t values[] = {c->dirty,c->spu_addr,c->voice_flags,c->key_on_delay,
        (uint32_t)c->vol_left,(uint32_t)c->vol_right,(uint32_t)c->pitch,
        (uint32_t)c->owner,0x76543210u+i};
    memcpy(words, values, sizeof values);
}
static void slot_words(unsigned i, uint32_t words[8])
{
    ShipSoundSlot *s = &sound->slots[i];
    uint32_t values[] = {s->lifetime,s->base_pitch,s->flags,s->mode,
        s->pitch_scale,s->linked_slot,
        (uint8_t)s->channel0 | ((uint32_t)(uint8_t)s->channel1 << 8) |
        ((uint32_t)s->volume << 16) | ((uint32_t)s->pan << 24),
        s->pan_second | 0xb3a29100u};
    memcpy(words, values, sizeof values);
}
static void prepare(void)
{
    memset(sound, 0, sizeof *sound);
    sound->driver = &ship_sound_spu;
    sound->reverb = (ShipSoundReverb){1,1,1,77};
    sound->ready = 1; sound->output_mode = 2;
    sound->master_volume[0] = 101; sound->master_volume[1] = 97;
    sound->uploaded_bytes = 0x12345678;
    sound->voice_complete = completed; sound->voice_complete_context = completion;
    completion->action = completion->calls = completion->order = 0;
    for (unsigned i = 0; i < 128; ++i)
        sound->samples[i] = (ShipSoundSample){0x2000+i*64,64,0x8000+i*64,64,4096+(int32_t)i*13};
    for (unsigned i = 0; i < 24; ++i) {
        sound->channels[i] = (ShipSoundChannel){0,0x2000+i*64,0,0,
            0x1234+(int32_t)i,-0x2345-(int32_t)i,4096,(int32_t)i};
        sound->slots[i] = (ShipSoundSlot){100,0xabcdef00u+i,0,0,0x13572468,4,
            (int8_t)i,-1,77,(uint8_t)(i%31),15};
    }
    for (unsigned row = 0; row < 32; ++row) {
        spatial->source[row] = (ShipSoundSource){(int32_t)(row*3%64), 8192+(int32_t)row*113};
        for (unsigned col = 0; col < 2; ++col) {
            spatial->target[row][col] = (int16_t)(0x1234+row*7+col);
            spatial->current[row][col] = (int16_t)(0x2345+row*11+col);
            spatial->slot[row][col] = -1;
        }
    }
    for (unsigned i = 0; i < 64; ++i) spatial->samples[i] = (int32_t)(i*7%128);
    spu_reset();
    SpuInit();
    spu_read_ram(0, ram_before, RAM_SIZE);
}
static void begin(void)
{
    ++cases; emit(cases);
}
static void snapshot(void)
{
    ++captures;
    emit(completion->calls); emit(completion->order);
    emit(sound->reverb.enabled); emit(sound->reverb.reserved); emit(sound->reverb.active);
    emit(sound->reverb.depth); emit(sound->voice_cursor); emit(sound->ready);
    emit(sound->output_mode); emit(sound->master_volume[0]); emit(sound->master_volume[1]);
    emit(sound->voice_callbacks_enabled); emit(sound->uploaded_bytes);
    emit(sound->release_mask); emit((uint32_t)sound->mute_ticks);
    assert(sound->voice_complete == completed && sound->voice_complete_context == completion);
    for (unsigned i = 0; i < 128; ++i) {
        uint32_t words[5]; sample_words(i, words);
        for (unsigned j = 0; j < 5; ++j) emit(words[j]);
    }
    for (unsigned i = 0; i < 24; ++i) {
        uint32_t words[9]; channel_words(i, words);
        for (unsigned j = 0; j < 9; ++j) emit(words[j]);
    }
    for (unsigned i = 0; i < 24; ++i) {
        uint32_t words[8]; slot_words(i, words);
        for (unsigned j = 0; j < 8; ++j) emit(words[j]);
    }
    emit((uint32_t)_spu_keystat); emit((uint32_t)_spu_RQmask);
    emit((uint32_t)_spu_RQvoice); emit((uint32_t)_spu_env);
    for (unsigned i = 0; i < 24; ++i) emit(_spu_voice_centerNote[i]);
    for (unsigned row = 0; row < 32; ++row) {
        for (unsigned col = 0; col < 2; ++col) emit((uint16_t)spatial->target[row][col]);
        for (unsigned col = 0; col < 2; ++col) emit((uint16_t)spatial->current[row][col]);
        for (unsigned col = 0; col < 2; ++col) emit((uint32_t)spatial->slot[row][col]);
        emit((uint32_t)spatial->source[row].sample); emit((uint32_t)spatial->source[row].gain);
    }
    for (unsigned i = 0; i < 64; ++i) {
        emit((uint32_t)spatial->samples[i]);
    }
    for (unsigned i = 0; i < 256; ++i) emit(spu_read_reg(BASE+i*2));
    spu_read_ram(0, ram_after, RAM_SIZE);
    assert(memcmp(ram_before, ram_after, RAM_SIZE) == 0);
}

typedef struct {
    ShipSoundGeometry geometry;
    Racer racers[2];
    Ship ships[2];
    ViewCamera cameras[2];
    ViewObject objects[2];
    ShipSoundEngine engine;
    Section sections[2];
    ScriptValue records[20];
    EventScript scripts[20];
    ObjectHeader source_objects[20];
    TransformObject transforms[20];
} GeometryInput;
static GeometryInput *input, *input_before;
static Gte *geometry_gte;
static void handler0(ViewCamera *camera, Racer *racer) { (void)camera; (void)racer; abort(); }
static void handler1(ViewCamera *camera, Racer *racer) { (void)camera; (void)racer; abort(); }
static void geometry_prepare(void)
{
    prepare(); memset(input, 0, sizeof *input);
    input->geometry.racers = input->racers; input->geometry.ships = input->ships;
    input->geometry.selected[0] = 1; input->geometry.selected[1] = 0;
    for (unsigned i = 0; i < 2; ++i) {
        input->racers[i].camera = &input->cameras[i];
        input->racers[i].f39c = handler0;
        input->cameras[i].object = &input->objects[i];
        input->cameras[i].rot[0] = (int16_t)(i*1024);
        input->geometry.tracking[i].previous_handler = handler0;
        input->geometry.tracking[i].camera_mode = (int16_t)(0x4321+i);
        input->geometry.tracking[i].previous_position_tail = 0x98765432u+i;
    }
    for (unsigned row = 0; row < 32; ++row) {
        spatial->source[row].sample = -1;
        spatial->current[row][0] = spatial->current[row][1] = 0;
        input->geometry.positions[row].pad = (int32_t)(0xdead0000u+row);
    }
}
static void geometry_begin(void)
{
    begin(); memcpy(input_before, input, sizeof *input);
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t value = 0x9e3779b9u*(i+1);
        if (i < 32) gte_write_data(geometry_gte, i, value);
        else gte_write_ctrl(geometry_gte, i-32, value);
    }
}
static void geometry_snapshot(void)
{
    assert(memcmp(input->racers,input_before->racers,sizeof input->racers) == 0);
    assert(memcmp(input->ships,input_before->ships,sizeof input->ships) == 0);
    assert(memcmp(input->cameras,input_before->cameras,sizeof input->cameras) == 0);
    assert(memcmp(input->objects,input_before->objects,sizeof input->objects) == 0);
    for (unsigned i = 0; i < 64; ++i)
        emit(i < 32 ? gte_read_data(geometry_gte,i) : gte_read_ctrl(geometry_gte,i-32));
    for (unsigned i = 0; i < 2; ++i) {
        ShipSoundTracking *t = &input->geometry.tracking[i];
        emit((uint16_t)t->changed | ((uint32_t)(uint16_t)t->camera_mode << 16));
        /* Serialize semantic handler identity, never a truncated host pointer. */
        assert(t->previous_handler == handler0 || t->previous_handler == handler1 || t->previous_handler == NULL);
        emit(t->previous_handler == NULL ? 0 : t->previous_handler == handler0 ? 0x80001010 : 0x80001014);
        for (unsigned k = 0; k < 3; ++k) emit((uint32_t)t->previous_position[k]);
        emit(t->previous_position_tail);
    }
    for (unsigned row = 0; row < 32; ++row) {
        const VECTOR *p = &input->geometry.positions[row];
        emit((uint32_t)p->vx); emit((uint32_t)p->vy); emit((uint32_t)p->vz); emit((uint32_t)p->pad);
    }
    snapshot();
}

typedef struct {
    CallbackRecord weapons[31];
    SceneNodeEntry entries[92];
    ObjectHeader nodes[92];
    Ship ships[15];
    Section sections[2];
    ShipListEntry order[15];
    LapSlot laps[15];
    Racer racers[15];
    uint8_t targeted[15];
    ShipLockOn locks[15];
    TrackFace faces[64];
    Section pad_sections[3];
    SectionMarker pads[6];
    int16_t thresholds[2][8];
    uint8_t enabled[2][4][8];
    TrackPoint points[32];
    Section hazard_sections[4];
    Position gate;
    Circuit circuit;
    VariableRecordTableEntry pulse_table[2];
    uint8_t pulse_records[48];
    Section ring[8];
    BirdEntry birds[4];
    ShipBirdRecord bird_records[4];
    CallbackRecord projectile;
    Section wave_ring[200];
    CallbackRecord wave_weapons[30];
    ShipEventStorage wave_events;
    ParticlePoolRecord wave_particles[32];
    DebrisRecord missile_debris[128];
    TransformObject gate_transform;
} GameInput;
static GameInput *game;

static uint32_t game_random(void)
{
    static uint32_t state = 0x2468ace1u;
    state = state * 1103515245u + 12345u;
    return state ^ (state >> 15);
}

static int32_t hazard_coordinate(bool wide, int32_t spread)
{
    return wide ? (int32_t)game_random() : (int32_t)(game_random() % (uint32_t)(2 * spread + 1)) - spread;
}

static void damage_chase(ViewCamera *camera, Racer *racer) { (void)camera; (void)racer; abort(); }
static void damage_other(ViewCamera *camera, Racer *racer) { (void)camera; (void)racer; abort(); }

static int run_capture(const char *path, void (*run)(void))
{
    if (path) assert((output = fopen(path, "wb")));
    sound = calloc(1, sizeof *sound); completion = calloc(1, sizeof *completion);
    spatial = calloc(1, sizeof *spatial);
    input = calloc(1,sizeof *input); input_before = calloc(1,sizeof *input_before);
    assert(input && input_before);
    ram_before = malloc(RAM_SIZE); ram_after = malloc(RAM_SIZE);
    assert(sound && spatial && completion && ram_before && ram_after); completion->sound = sound;
    Gte geometry_owner = {0}; geometry_gte = &geometry_owner;
    Gte *previous_gte = ship_psyz_gte_bind(geometry_gte);
    if (sizeof(void *) > 4)
        assert((uintptr_t)sound > UINT32_MAX && (uintptr_t)completion > UINT32_MAX &&
               (uintptr_t)spatial > UINT32_MAX && (uintptr_t)input > UINT32_MAX);
    ship_psyz_clock_reset();
    run();
    if (output) assert(fclose(output) == 0);
    ship_psyz_gte_bind(previous_gte);
    free(input); free(input_before);
    free(sound); free(spatial); free(completion); free(ram_before); free(ram_after);
    return 0;
}
