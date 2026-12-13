/* Game voice entry points executed as retail instructions versus native C.
 * The reference installs no HAL overrides. Inputs are installed
 * only at case start; subsequent operations retain each implementation's own
 * state. The shared DSP is a register/RAM device here, not hardware evidence.
 * No mixer advancement or whole-call/PAL timing equivalence is claimed. */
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
#include "surface_contact.h"
#include "wall_response.h"
#include "ship_physics.h"
#include "ship_control.h"
#include "player_control.h"
#include "ai_control.h"
#include "ship_collision.h"
#include "start_control.h"
#include "ship_update.h"
#include "output_list.h"
#include "racer_damage.h"
#include "race_rules.h"
#include "rescue_droid.h"
#include "weapon_projectile.h"
#include "weapon_mine.h"
#include "track_wave.h"
#include "weapon_missile.h"
#include "weapon_dispatch.h"
#include "weapon_records.h"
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
 * +0x1d..+0x1f with 91 a2 b3. M stores neither and retail never writes them,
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
static void allocate(void)
{
    emit(0);
    emit((uint32_t)ship_sound_channel_allocate(sound));
    snapshot();
}
static void mix(unsigned slot, unsigned operation, ShipSoundPhase phase)
{
    emit(1); emit(operation); emit(slot);
    if (operation == 0) ship_sound_mix_flat(sound, slot);
    else if (operation == 1) ship_sound_mix_panned(sound, slot, phase);
    else ship_sound_commit(sound, slot, phase);
    snapshot();
}
static void play(unsigned sample, int32_t volume, int32_t pan, int32_t second,
                 int32_t scale, uint32_t mode, int16_t requested, ShipSoundPhase phase)
{
    emit(2); emit(sample); emit((uint32_t)scale); emit(mode); emit((uint16_t)requested);
    ship_sound_play(sound, sample, volume, pan, second, scale, mode, requested, phase);
    snapshot();
}
static int32_t protected_play(unsigned sample, int32_t volume, int32_t pan,
                              int32_t second, int32_t scale, uint32_t mode,
                              ShipSoundPhase phase)
{
    emit(4); emit(sample); emit((uint32_t)scale); emit(mode);
    int32_t result = ship_sound_play_protected(sound, sample, volume, pan, second, scale, mode, phase);
    emit((uint32_t)result); snapshot(); return result;
}
static void control(unsigned operation, uint32_t slot, int32_t value, ShipSoundPhase phase,
                    uint32_t incoming_mask)
{
    emit(5); emit(operation); emit(slot); emit((uint32_t)value); emit(incoming_mask);
    if (operation == 0) ship_sound_stop(sound, slot, incoming_mask);
    else if (operation == 1) ship_sound_pitch(sound, slot, value);
    else if (operation == 2) ship_sound_pan(sound, slot, value, phase);
    else if (operation == 3) ship_sound_volume(sound, slot, value, phase);
    else ship_sound_pan_second(sound, slot, value, phase);
    snapshot();
}
static void update(bool muted)
{
    emit(3); emit(muted);
    ship_sound_update(sound, muted ? SHIP_COUNTDOWN_MUTED : SHIP_COUNTDOWN_COUNTING);
    snapshot();
}
static void ready(void)
{
    emit(6);
    ship_sound_ready(sound);
    snapshot();
}
static void spatial_reset(void)
{
    emit(7);
    ship_sound_spatial_reset(spatial);
    snapshot();
}
static void spatial_volume(int16_t slot, int16_t level, unsigned row,
                           unsigned col, ShipSoundPhase phase)
{
    emit(8); emit((uint16_t)slot); emit((uint16_t)level); emit(row); emit(col);
    ship_sound_spatial_volume(sound, spatial, slot, level, row, col, phase);
    snapshot();
}
static void spatial_update(unsigned row, unsigned col, int32_t pitch,
                           uint8_t second, uint8_t pan, int16_t level,
                           bool muted, int32_t phase_right)
{
    emit(9); emit(row); emit(col); emit((uint32_t)pitch); emit(second); emit(pan);
    emit((uint16_t)level); emit(muted);
    ship_sound_spatial_update(sound, spatial, row, col, pitch, second, pan,
                              level, muted ? SHIP_COUNTDOWN_MUTED : SHIP_COUNTDOWN_COUNTING, phase_right);
    snapshot();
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
static void position_play(int16_t sample, int16_t pitch, VECTOR position, unsigned camera, int16_t gain)
{
    emit(10);
    ship_sound_position_play(sound,spatial,sample,pitch,position,&input->cameras[camera],gain);
    geometry_snapshot();
}
static void listener_update(unsigned col, bool muted, int32_t balance, int32_t phase_right)
{
    emit(11);
    ship_sound_listener_update(sound,spatial,&input->geometry,col,
        muted ? SHIP_COUNTDOWN_MUTED : SHIP_COUNTDOWN_COUNTING,balance,phase_right);
    geometry_snapshot();
}
static void ship_voice_update(unsigned col, unsigned ship, int32_t voice, unsigned row, int16_t scale, int32_t phase_right)
{
    emit(12);
    ship_sound_ship_update(sound,spatial,&input->geometry,col,ship,voice,row,scale,phase_right);
    geometry_snapshot();
}
static void geometry_cases(ShipSoundPhase phase)
{
    geometry_prepare(); geometry_begin();
    for (int32_t angle = -8192; angle <= 8192; ++angle) {
        emit((uint32_t)ship_sound_angle(angle));
    }
    const int32_t coords[] = {0,1,-1,127,255,32767,-32768,46340,46341,INT32_MAX,INT32_MIN};
    for (unsigned x = 0; x < 11; ++x) for (unsigned y = 0; y < 11; ++y) for (unsigned z = 0; z < 11; ++z) {
        VECTOR v = {coords[x],coords[y],coords[z],(int32_t)0xdeadbeef};
        emit((uint32_t)ship_sound_distance(v));
        for (unsigned i = 0; i < 64; ++i)
            emit(i < 32 ? gte_read_data(geometry_gte,i) : gte_read_ctrl(geometry_gte,i-32));
    }
    geometry_snapshot();
    const VECTOR positions[] = {{0,0,0,77},{1,-1,1,88},{-1000,512,1000,99},
        {0,0,24572,0},{0,0,24574,0},{0,0,32768,0},{65534,0,0,0},
        {65536,0,0,0},{-65536,0,0,0},{32767,32767,32767,0},
        {INT32_MAX,INT32_MIN,INT32_MAX,0},{INT32_MIN,INT32_MIN,INT32_MIN,0}};
    const int16_t gains[] = {INT16_MIN,-8192,-1,0,1,8192,24000,INT16_MAX};
    for (unsigned p = 0; p < 12; ++p) for (unsigned g = 0; g < 8; ++g) for (unsigned rot = 0; rot < 4; ++rot) {
        geometry_prepare(); unsigned camera = (p+g)&1u;
        input->cameras[camera].rot[0] = (int16_t)(rot*1024);
        input->objects[camera].x = p&1u ? 1 : 0;
        input->objects[camera].z = p&2u ? -1 : 0;
        sound->ready = g != 2; sound->reverb.enabled = g != 3;
        geometry_begin(); position_play((int16_t)(p*5%64),gains[(g+1)%8],positions[p],camera,gains[g]);
        update(false); position_play(63,INT16_MIN,positions[p],camera,gains[g]); update(false);
    }
    /* Sequential rows cover initial/inherited balance, skip versus out-of-range,
     * both listeners, immediate/smoothed level, allocations, lost ownership,
     * and normal-dual followed by fixed-dual live-secondary composition. */
    for (unsigned p = 0; p < 12; ++p) for (unsigned scenario = 0; scenario < 10; ++scenario) {
        geometry_prepare(); unsigned col = scenario&1u;
        for (unsigned row = 12; row < 32; ++row) {
            spatial->source[row] = (ShipSoundSource){row == 14 ? -1 : 63,8192};
            input->geometry.positions[row] = positions[(p+row-12)%12];
            spatial->current[row][col] = row == 12 ? 32 : 0;
        }
        input->cameras[input->geometry.selected[col]].rot[0] = (int16_t)(scenario*1024-4097);
        if (scenario >= 4) {
            for (unsigned i = 0; i < 3; ++i) {
                spatial->slot[12+i][col] = (int32_t)i;
                spatial->current[12+i][col] = 64;
                sound->slots[i].flags = 3; sound->slots[i].mode = i == 0 ? 8 : 10;
                sound->slots[i].channel1 = (int8_t)(i+3); sound->channels[i+3].owner = (int32_t)i;
            }
        }
        sound->reverb.enabled = scenario != 1; sound->ready = scenario != 2;
        if (scenario == 6) sound->output_mode = 1;
        if (scenario == 7) sound->channels[3].owner = 7;
        if (scenario == 8) for (unsigned i = 0; i < 24; ++i) sound->slots[i].flags = 3;
        geometry_begin(); listener_update(col,scenario == 3,17,phase.right);
        update(false); listener_update(col,false,29,phase.right); update(false);
    }
    const int32_t voices[] = {-1,0,3,23,24,65536,65539,INT32_MIN,INT32_MAX};
    for (unsigned v = 0; v < 9; ++v) for (unsigned g = 0; g < 8; ++g) for (unsigned scenario = 0; scenario < 6; ++scenario) {
        geometry_prepare(); unsigned col = (v+g)&1u, ship = (scenario+1)&1u;
        input->ships[ship].pos = positions[(v+g)%12];
        input->ships[ship].vel = positions[(v+g+3)%12];
        input->ships[ship].speed = (uint16_t)(0xffffu-g*8192);
        input->ships[ship].thrust_scalar = gains[g];
        ShipSoundTracking *t = &input->geometry.tracking[col];
        for (unsigned k = 0; k < 3; ++k) t->previous_position[k] = coords[(v+k)%11];
        if (scenario == 1) t->previous_handler = handler1;
        t->changed = scenario == 2 ? 1 : scenario == 3 ? 2 : scenario == 4 ? -1 : 0;
        sound->slots[0].flags = sound->slots[3].flags = sound->slots[23].flags = 3;
        sound->slots[3].mode = scenario == 5 ? 10 : 8;
        sound->slots[3].channel1 = 4; sound->channels[4].owner = 3;
        spatial->current[31][col] = (int16_t)(g&1u ? 200 : -20);
        geometry_begin(); ship_voice_update(col,ship,voices[v],31,gains[g],phase.right);
        update(false); ship_voice_update(col,ship,voices[v],31,gains[g],phase.right); update(false);
    }
}
static void engine_prepare(void)
{
    geometry_prepare();
    input->engine = (ShipSoundEngine){.pulse={85,15},.active=1,.reverb_gate=1,.reverb_level=77};
    input->sections[0].branch = &input->sections[1]; input->sections[1].flags = 1;
    for (unsigned col = 0; col < 2; ++col) {
        input->racers[col].ship_index = (uint8_t)col;
        input->ships[col].ship_index = (uint8_t)col;
        input->ships[col].flags = 4; input->ships[col].speed = 30000;
        input->ships[col].thrust_scalar = 256;
        input->ships[col].left_airbrake = 100; input->ships[col].right_airbrake = 200;
        for (unsigned row = 0; row < 4; ++row) {
            unsigned slot = col*4+row;
            spatial->slot[row][col] = (int32_t)slot;
            spatial->current[row][col] = (int16_t)(100+row+col);
            sound->slots[slot].flags = 3; sound->slots[slot].base_pitch = 4096;
            sound->slots[slot].mode = row == 0 ? 8 : 0;
            sound->slots[slot].pan = sound->slots[slot].pan_second = 15;
            sound->channels[slot].voice_flags = 1;
            if (row == 0) {
                sound->slots[slot].channel1 = (int8_t)(8+col);
                sound->channels[8+col].voice_flags = 1;
                sound->channels[8+col].owner = (int32_t)slot;
            }
        }
    }
    spatial->source[4] = (ShipSoundSource){23,8000};
    for (unsigned i = 0; i < 20; ++i) {
        input->records[i].script = &input->scripts[i];
        input->records[i].value = (uint8_t)(i*13);
        input->scripts[i].obj = &input->source_objects[i];
        input->source_objects[i].transform = &input->transforms[i];
        input->transforms[i].local_tx = (int32_t)(0x87654321u+i*999);
        input->transforms[i].local_ty = (int32_t)(i*1234);
        input->transforms[i].local_tz = -(int32_t)i*2345;
    }
}
static void engine_begin(int16_t count)
{
    geometry_begin();
    (void)count;
}
static void engine_snapshot(void)
{
    const ShipSoundEngine *e = &input->engine;
    emit((uint16_t)e->pulse[0] | ((uint32_t)(uint16_t)e->pulse[1] << 16));
    emit(e->active); emit((uint32_t)e->reverb_level); emit(e->reverb_gate); emit((uint32_t)e->reverb_blocked);
    assert(memcmp(input->sections,input_before->sections,sizeof input->sections) == 0);
    assert(memcmp(input->records,input_before->records,sizeof input->records) == 0);
    assert(memcmp(input->scripts,input_before->scripts,sizeof input->scripts) == 0);
    assert(memcmp(input->source_objects,input_before->source_objects,sizeof input->source_objects) == 0);
    assert(memcmp(input->transforms,input_before->transforms,sizeof input->transforms) == 0);
    geometry_snapshot();
}
static void engine_action(unsigned action, unsigned ship, bool muted, ShipSoundPhase phase)
{
    emit(action == 4 ? 23 : 13+action);
    if (action == 0) ship_sound_engine_start(sound,spatial,&input->geometry,&input->engine);
    else if (action == 1) ship_sound_engine_update(sound,spatial,&input->geometry,&input->engine,
                                                 &input->ships[ship],input->sections[0].branch,
                                                 muted ? SHIP_COUNTDOWN_MUTED : SHIP_COUNTDOWN_COUNTING,phase);
    else if (action == 2 || action == 4) ship_sound_scene_mute(sound,spatial,phase);
    else ship_sound_engine_stop(sound,spatial,&input->engine,(uint32_t)phase.left);
    engine_snapshot();
}
static void engine_cases(ShipSoundPhase phase)
{
    const int16_t counts[] = {INT16_MIN,-1,0,1,6,7,8,9,10,20};
    for (unsigned c = 0; c < sizeof counts/sizeof *counts; ++c) {
        for (unsigned mode = 0; mode < 3; ++mode) {
            engine_prepare();
            const uint8_t track_id = mode == 1 ? 8 : mode == 2 ? 255 : 0;
            engine_begin(counts[c]); emit(17);
            ship_sound_sources_register(spatial,&input->geometry,counts[c] > 0 ? input->records : NULL,
                                         counts[c],track_id);
            engine_snapshot();
        }
    }
    for (unsigned guard = 0; guard < 6; ++guard) {
        engine_prepare(); input->engine.active = guard < 4 ? 0 : guard == 4 ? 1 : 255;
        if (guard == 1) sound->reverb.enabled = 0;
        if (guard == 2) sound->ready = 0;
        if (guard == 3) sound->output_mode = 1;
        engine_begin(0); engine_action(0,0,false,phase); engine_action(0,0,false,phase);
        engine_action(1,0,false,phase); engine_action(2,0,false,phase);
        engine_action(3,0,false,phase); engine_action(3,0,false,phase);
    }
    const int16_t pulses[] = {INT16_MIN,-1,0,1,9,10,11,32767};
    const int32_t depths[] = {INT32_MIN,-1,0,9,10,91,100,101,INT32_MAX};
    for (unsigned col = 0; col < 2; ++col) {
        for (unsigned state = 0; state < 18; ++state) {
            for (unsigned route = 0; route < 4; ++route) {
                engine_prepare();
                unsigned ship = 1-col;
                input->ships[ship].flags = route & 1 ? 4 : 0;
                input->ships[ship].flags_ec = route == 3 ? 0x8000 : 0;
                input->ships[ship].speed = (uint16_t)(state*3855);
                input->ships[ship].thrust_scalar = (int16_t)(state*3000);
                input->ships[ship].left_airbrake = (int16_t)(state*1751);
                input->ships[ship].right_airbrake = (int16_t)(state*1873);
                input->geometry.tracking[col].changed = route == 2 ? 1 : 0;
                input->ships[ship].pos.vx = 24000; input->ships[ship].vel.vx = 8192;
                input->engine.pulse[col] = pulses[state%8];
                input->engine.reverb_level = depths[state%9];
                input->engine.reverb_gate = (uint8_t)(state%3);
                input->engine.reverb_blocked = state%3 == 2 ? -1 : 0;
                input->sections[1].flags = state & 1;
                if (state%5 == 1) sound->reverb.enabled = 0;
                if (state%5 == 2) sound->reverb.reserved = 0;
                if (state%5 == 3) sound->reverb.active = 0;
                if (state%5 == 4) sound->output_mode = 1;
                spatial->source[12] = (ShipSoundSource){47,8192};
                engine_begin(0); engine_action(1,ship,state%3 == 0,phase);
                engine_action(1,ship,false,phase);
                engine_action(2,ship,false,phase); engine_action(3,ship,false,phase);
            }
        }
    }
    for (unsigned variant = 0; variant < 8; ++variant) {
        engine_prepare();
        spatial->slot[12][0] = 11; spatial->slot[13][1] = 11;
        sound->slots[11].flags = 3;
        if (variant == 0) input->engine.active = 0;
        if (variant == 1) sound->reverb.enabled = 0;
        if (variant == 2) spatial->slot[0][0] = 0x10003;
        if (variant == 3) spatial->slot[1][0] = spatial->slot[0][0] = -1;
        if (variant == 4) sound->channels[0].owner = 23;
        if (variant == 5) sound->slots[0].channel0 = -1;
        if (variant == 6) sound->slots[0].channel1 = -1;
        if (variant == 7) for (unsigned i = 0; i < 8; ++i) sound->slots[i].mode = 10;
        engine_begin(0); engine_action(2,0,false,phase); engine_action(2,0,false,phase);
        engine_action(3,0,false,phase); engine_action(3,0,false,phase); update(false);
    }
}

static void effect_play(int32_t id, int16_t volume, int16_t pan, int16_t second,
                         int32_t pitch, ShipSoundPhase phase)
{
    emit(18);
    ship_sound_effect_play(id == -1 ? NULL : sound,id == -1 ? NULL : spatial,
                            id,volume,pan,second,pitch,phase);
    snapshot();
}
static void event_play(uint32_t kind, ShipSoundPhase phase)
{
    emit(19);
    uint8_t bytes[6]={0xa5,0,0,0,0,0x5a}; ship_asset_put32(bytes+1,kind);
    ship_sound_event_play(kind >= 4 ? NULL : sound,kind >= 4 ? NULL : spatial,bytes+1,phase);
    assert(bytes[0]==0xa5 && bytes[5]==0x5a && ship_asset_u32(bytes+1)==kind);
    snapshot();
}
static void auxiliary(unsigned column, int32_t first, int32_t second, uint8_t countdown, ShipSoundPhase phase)
{
    emit(20);
    ship_sound_engine_auxiliary(countdown == 1 ? NULL : sound,countdown == 1 ? NULL : spatial,
        countdown == 1 ? NULL : &input->geometry,column,first,second,countdown,phase);
    engine_snapshot();
}
static void dispatch_cases(ShipSoundPhase phase)
{
    const int32_t ids[]={-1,0,7,28,29,37,43,46,63};
    const int16_t volumes[]={INT16_MIN,-257,-256,-1,0,1,229,230,231,255,256,INT16_MAX};
    const int16_t pans[]={INT16_MIN,-1,0,15,30,255,256,INT16_MAX};
    const int32_t pitches[]={INT32_MIN,-257,-1,0,255,256,INT32_MAX};
    for (unsigned guard=0;guard<5;++guard) for (unsigned i=0;i<9;++i) for (unsigned v=0;v<12;++v) {
        prepare();
        if (guard == 1) sound->reverb.enabled=0;
        if (guard == 2) sound->ready=0;
        if (guard == 3) sound->output_mode=1;
        if (guard == 4) for (unsigned slot=0;slot<24;++slot) sound->slots[slot].flags=3;
        begin(); effect_play(ids[i],volumes[v],pans[v%8],pans[(v+3)%8],pitches[(i+v)%7],phase);
        update(false);
    }
    const uint32_t kinds[]={0,1,2,3,4,5,0x01000000,UINT32_MAX};
    for (unsigned guard=0;guard<5;++guard) for (unsigned k=0;k<8;++k) {
        prepare();
        if (guard == 1) sound->reverb.enabled=0;
        if (guard == 2) sound->ready=0;
        if (guard == 3) sound->output_mode=1;
        if (guard == 4) for (unsigned slot=0;slot<24;++slot) sound->slots[slot].flags=3;
        begin(); event_play(kinds[k],phase); update(false);
    }
    const int32_t selectors[][2]={{0,1},{1,0},{-1,-1},{-1,0},{1,-1},{INT32_MIN,1}};
    const uint8_t countdowns[]={0,1,2,255};
    for (unsigned col=0;col<2;++col) for (unsigned state=0;state<9;++state)
        for (unsigned pair=0;pair<6;++pair) for (unsigned c=0;c<4;++c) {
            engine_prepare();
            input->ships[0].pos.vx=state & 1 ? INT32_MAX : 8000;
            input->ships[1].pos.vz=state & 1 ? INT32_MIN : 12000;
            input->ships[0].vel.vx=-12345; input->ships[1].vel.vz=23456;
            input->ships[0].speed=(uint16_t)(state*8191);
            input->ships[1].thrust_scalar=(int16_t)(state*8191);
            if (state == 1) input->geometry.tracking[col].changed=1;
            if (state == 2) input->geometry.tracking[col].changed=2;
            if (state == 3) input->geometry.tracking[col].previous_handler=handler1;
            if (state == 4) sound->reverb.enabled=0;
            if (state == 5) spatial->slot[2][col]=0x10002;
            if (state == 6) spatial->slot[3][col]=-1;
            if (state == 7) sound->channels[2+col*4].owner=23;
            if (state == 8) sound->output_mode=1;
            engine_begin(0); auxiliary(col,selectors[pair][0],selectors[pair][1],countdowns[c],phase);
            auxiliary(col,selectors[pair][1],selectors[pair][0],countdowns[c],phase);
            update(false);
        }
    engine_prepare(); engine_begin(0);
    auxiliary(UINT32_MAX,INT32_MAX,INT32_MAX,1,phase);
    for (unsigned variant=0;variant<8;++variant) {
        engine_prepare(); spatial->slot[12][0]=11; spatial->slot[13][1]=11;
        sound->slots[11].flags=3;
        if (variant == 1) sound->reverb.enabled=0;
        if (variant == 2) spatial->slot[0][0]=0x10003;
        if (variant == 3) spatial->slot[1][1]=-1;
        if (variant == 4) sound->channels[0].owner=23;
        if (variant == 5) sound->slots[0].channel0=-1;
        if (variant == 6) for (unsigned i=0;i<8;++i) sound->slots[i].mode=10;
        if (variant == 7) sound->slots[0].channel1=-1;
        engine_begin(0); engine_action(4,0,false,phase); update(false);
        engine_action(3,0,false,phase);
    }
}

/* Script actions execute the real material, geometry and sound implementations.
 * Guest pointers exist only in the independently executed reference fixture. */
typedef struct {
    EventScript script;
    ObjectHeader object;
    TransformObject transform;
    QuadTextureResource texture[3];
    QuadTextureResource *table[3];
    ShipTextureStore store;
    ShipEventContext context;
    uint8_t records[180], streams[6][128];
} EventInput;
static EventInput *event;
static uint8_t event_streams_before[6][128];
enum { EVENT_SCRIPT = 0x80050000, EVENT_OBJECT = 0x80050400,
       EVENT_TRANSFORM = 0x80050600, EVENT_RECORDS = 0x80050800,
       EVENT_TEXTURES = 0x80050a00, EVENT_STREAMS = 0x80051000 };

static void event_prepare(void)
{
    prepare(); memset(event, 0, sizeof *event);
    event->script.obj = &event->object;
    event->object.list.records = (VariableRecord *)event->records;
    event->object.list.count = 8;
    event->object.transform = &event->transform;
    event->transform.local_tx = 1111;
    event->transform.local_ty = -2222;
    event->transform.local_tz = 3333;
    for (unsigned i = 0; i < 3; ++i) {
        event->script.base.m[i][i] = 4096;
        event->script.base.t[i] = (int32_t)(i * 1000) - 1111;
        event->table[i] = &event->texture[i];
        event->texture[i].header.component_1_or_tpage = (int16_t)(0x100 + i);
        event->texture[i].header.component_2_or_clut = (int16_t)(0x210 + i);
        event->texture[i].u_top_left[0] = (uint8_t)(23 + i * 17);
        event->texture[i].v_top_left[0] = (uint8_t)(45 + i * 19);
    }
    event->store.textures = event->table; event->store.capacity = 3;
    event->store.current_a = event->store.current_b = -1;
    event->context = (ShipEventContext){.gte=geometry_gte,.textures=&event->store,
        .sound=sound,.spatial=spatial,.sound_phase={123,-456},.phase_id=2,
        .display_page=1,.track_index=3,.track_kind=6};
    const unsigned sizes[] = {12,24,12,24,20,28,24,36};
    unsigned offset = 0;
    for (unsigned type = 1; type <= 8; ++type) {
        memset(event->records + offset, 0x3f + (int)type, sizes[type-1]);
        event->records[offset] = (uint8_t)type;
        ship_asset_put16(event->records + offset + 2, (uint16_t)(type & 1 ? 2 : 1));
        offset += sizes[type-1];
    }
    assert(offset == sizeof event->records);
    for (unsigned i = 0; i < 6; ++i) {
        event->script.stream[i] = event->streams[i];
        event->script.pos[i] = 32; event->script.last[i] = 1000;
        event->streams[i][0] = 1;
    }
}
static void event_record(unsigned channel, uint8_t opcode, const uint32_t values[4])
{
    event->script.active[channel] = 1;
    event->streams[channel][32] = opcode;
    for (unsigned k = 0; k < 4; ++k)
        ship_asset_put32(event->streams[channel] + 33 + k * 4, values[k]);
    static const unsigned stride[] = {0,9,9,1,1,1,1,17,17,13,13,9,5,17};
    if (opcode > 0 && opcode < sizeof stride / sizeof *stride)
        event->streams[channel][32 + stride[opcode]] = 3;
}
static void event_timer(int32_t value)
{
    event_script_timer = value;
}
static void event_begin(void)
{
    begin(); memcpy(event_streams_before, event->streams, sizeof event->streams);
    for (unsigned i = 0; i < 32; ++i) {
        gte_write_data(geometry_gte,i,0x13579bdfu ^ (i * 0x01020304u));
        gte_write_ctrl(geometry_gte,i,0x2468ace0u ^ (i * 0x04030201u));
    }
    event_updates_active = 0;
}
static void event_matrix_capture(const MATRIX *matrix)
{
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 3; ++c) emit((uint16_t)matrix->m[r][c]);
    for (unsigned k = 0; k < 3; ++k) emit((uint32_t)matrix->t[k]);
    const uint8_t *bytes = (const uint8_t *)matrix;
    emit(bytes[18]); emit(bytes[19]);
}
static void event_run(int32_t timer, bool error)
{
    event_timer(timer);
    const ShipEventContext before = event->context;
    const ObjectHeader object_before = event->object;
    ShipEventResult result = ship_event_dispatch(&event->context,&event->script);
    assert(result == (error ? SHIP_EVENT_DIVISOR_ZERO : SHIP_EVENT_OK));
    assert(memcmp(&before,&event->context,sizeof before) == 0);
    assert(memcmp(&object_before,&event->object,sizeof object_before) == 0);
    assert(memcmp(event->streams,event_streams_before,sizeof event->streams) == 0);
    const EventScript *script = &event->script;
    const TransformObject *transform = &event->transform;
    assert(script->obj == &event->object);
    emit(event_updates_active); emit((uint32_t)event_script_timer);
    emit(error); emit(script->flags);
    for (unsigned i = 0; i < sizeof script->flags_pad; ++i) emit(script->flags_pad[i]);
    for (unsigned i = 0; i < 2; ++i) event_matrix_capture(&script->matrix[i]);
    event_matrix_capture(&script->base);
    for (unsigned i = 0; i < 8; ++i) emit(0); /* retired retail +0x68..+0x6f: event_prepare's zero fill */
    emit(0); /* Retired retail +0x70: event_prepare's zero fill. */
    for (unsigned i = 0; i < 6; ++i) {
        assert(script->stream[i] == event->streams[i]);
        emit((uint16_t)script->active[i]); emit((uint16_t)script->pos[i]);
        emit(script->counter[i]); emit((uint32_t)script->last[i]); emit(script->pending[i]);
    }
    for (unsigned i = 0; i < 2; ++i) { emit(script->counter_pad[i]); emit(script->pending_pad[i]); }
    event_matrix_capture((const MATRIX *)transform);
    for (unsigned i = 0; i < sizeof transform->cached_transform; ++i) emit(transform->cached_transform[i]);
    emit((uint16_t)transform->transform_dirty);
    for (unsigned i = 0; i < 2; ++i) emit(transform->dirty_pad[i]);
    assert(transform->parent == NULL);
    emit((uint32_t)transform->unknown_48); emit((uint32_t)transform->unknown_4c);
    for (unsigned i = 0; i < sizeof event->records; ++i) {
        emit(event->records[i]);
    }
    for (unsigned i = 0; i < sizeof event->texture / 2; ++i) {
        uint16_t value; memcpy(&value,(const uint8_t *)event->texture+i*2,2); emit(value);
    }
    for (unsigned i = 0; i < 32; ++i) { emit(gte_read_data(geometry_gte,i)); emit(gte_read_ctrl(geometry_gte,i)); }
    snapshot();
}
static void event_cases(void)
{
    event = calloc(1,sizeof *event); assert(event);
    if (sizeof(void *) > 4) assert((uintptr_t)event > UINT32_MAX);
    const int32_t elapsed[] = {-1,0,59,60,99,100,101,200,201,500,501};
    for (unsigned opcode = 0; opcode <= 14; ++opcode) {
        for (unsigned channel = 0; channel < 6; ++channel) {
            for (unsigned time = 0; time < sizeof elapsed / sizeof *elapsed; ++time) {
                /* No-op/reroute/rewind actions do not consume elapsed time
                 * once its sign guard has passed. Keep one such visit. */
                if ((opcode == 0 || opcode == 3 || opcode == 4 || opcode >= 13 || opcode == 11)
                        && (channel != 0 || time != 5)) continue;
                if ((opcode == 5 || opcode == 6) && time != 0 && time != 5) continue;
                if ((opcode == 1 || opcode == 2) && time != 0 && time != 1 && time != 7 && time != 8) continue;
                if (opcode == 9 && time != 0 && time != 4 && time != 5) continue;
                if (opcode == 10 && time != 0 && time != 2 && time != 3) continue;
                if (opcode == 12 && time > 1) continue;
                event_prepare();
                uint32_t values[] = {1,2,100,300};
                if (opcode == 1 || opcode == 2) { values[0] = 0; values[1] = 500; }
                if (opcode == 7 || opcode == 8) { values[0]=100; values[1]=900; values[2]=(uint32_t)-700; }
                if (opcode == 12) values[0] = channel % 4;
                event_record(channel,(uint8_t)opcode,values);
                event->script.flags = 1; event->script.counter[channel] = channel == 1 ? 6 : 7;
                event->context.mirrored = (uint8_t)(channel % 3);
                event_begin(); event_run(1000+elapsed[time],false); update(false);
            }
        }
    }
    /* Wait predicates and flag equality, including pending preservation. */
    for (unsigned condition = 0; condition < 4; ++condition)
        for (unsigned flags = 0; flags < 4; ++flags)
            for (unsigned match = 0; match < (condition == 1 ? 2u : 1u); ++match) {
                if (condition != 0 && flags != 0) continue;
                event_prepare();
                uint32_t values[] = {condition,condition == 1 ? 2u : 500u,0,0};
                event_record(3,1,values); event->script.flags = (uint8_t)flags;
                event->script.pending[3]=2; event->context.phase_id = match ? 2 : 3;
                event_begin(); event_run(1201,false);
                if (condition == 0 && flags != 1) {
                    event_run(1500,false); event_run(1501,false);
                }
            }
    for (unsigned boundary = 0; boundary < 3; ++boundary) {
        event_prepare();
        uint32_t values[]={boundary == 0 ? 0u : 1u,
            boundary == 0 ? UINT32_C(0x80000000) : boundary == 1 ? UINT32_MAX : UINT32_C(0x10002),0,0};
        event_record(4,1,values); event->context.phase_id=boundary == 1 ? -1 : 2;
        event_begin(); event_run(1000,false);
    }
    /* Recolour counter wrap, pending guards, rewind lookahead and first record. */
    const uint8_t counters[] = {0,6,7,8,254,255};
    for (unsigned counter = 0; counter < sizeof counters; ++counter)
        for (unsigned channel = 0; channel < 4; ++channel)
            for (unsigned pending = 0; pending < 3; ++pending)
                for (unsigned rewind = 0; rewind < 3; ++rewind) {
                    event_prepare(); uint32_t values[]={1,2,100,0}; event_record(channel,10,values);
                    event->script.counter[channel]=counters[counter]; event->script.pending[channel]=(uint8_t)pending;
                    event->script.flags = rewind == 2 ? 0 : 3;
                    event->streams[channel][45] = rewind ? 6 : 3;
                    event->streams[channel][0] = rewind == 2 ? 3 : 1;
                    event_begin(); event_run(1060,false); event_run(1101,false);
                }
    /* Pending retargets never retarget again; rewind preserves pending on a
     * non-wait first record, and the flag is bit-tested rather than == 1. */
    for (unsigned pending = 1; pending <= 2; ++pending) {
        event_prepare(); uint32_t values[]={1,2,100,0}; event_record(0,9,values);
        event->script.pending[0]=(uint8_t)pending;
        event_begin(); event_run(1099,false); event_run(1100,false);
    }
    for (unsigned flags = 0; flags < 4; ++flags)
        for (unsigned first_wait = 0; first_wait < 2; ++first_wait) {
            event_prepare(); uint32_t values[]={0,0,0,0}; event_record(2,6,values);
            event->script.pending[2]=2; event->script.counter[2]=255;
            event->script.flags=(uint8_t)flags; event->streams[2][0]=first_wait ? 1 : 3;
            event_begin(); event_run(1000,false);
        }
    for (unsigned page = 0; page < 3; ++page)
        for (unsigned kind = 0; kind < 2; ++kind) {
            event_prepare(); uint32_t values[]={kind ? 0u : 1u,kind ? 1u : 2u,0,0};
            event_record(0,11,values); event->context.texture_base=(uint16_t)kind;
            event->context.display_page=(int16_t)((int)page-1);
            event->context.track_kind=kind ? 6 : 3;
            event->store.current_a=0; event->store.current_b=2;
            ship_asset_put16(event->records+144+2,0);
            event_begin(); event_run(1000,false);
        }
    for (unsigned kind = 0; kind < 2; ++kind) {
        event_prepare(); uint32_t values[]={kind ? UINT32_MAX : 4u,0,0,0}; event_record(1,12,values);
        event_begin(); event_run(1000,false); update(false);
    }
    event_prepare();
    uint32_t timed[]={0,0,0,0}; event_record(0,1,timed);
    event->script.last[0]=INT32_MAX;
    event_begin(); event_run(INT32_MIN,false);
    /* No clamp or invented advance on span faults; earlier effects survive,
     * the later report never executes. Six ordered mixed actions stay live. */
    for (unsigned fault = 0; fault < 3; ++fault) {
        event_prepare();
        for (unsigned channel = 0; channel < 6; ++channel) {
            const uint8_t operations[]={12,10,7,8,11,12};
            uint32_t values[]={100,900,(uint32_t)-700,300};
            if (channel == 0 || channel == 5) values[0]=channel%4;
            if (channel == 1 || channel == 4) { values[0]=1; values[1]=2; values[2]=100; }
            if (fault == 1 && channel == 2) values[0]=0;
            if (fault == 2 && channel == 3) values[0]=0;
            event_record(channel,operations[channel],values);
        }
        event->script.flags=3; event->script.counter[1]=6;
        event_begin(); event_run(1100,fault != 0); update(false);
        if (!fault) { event_run(1101,false); update(false); }
    }
    free(event); event=NULL;
}

/* Game rules ending in sound: pickup sounds 8014c0fc, mine hits 801542a0
 * and target acquisition 80152e10. Native arrays are installed byte for byte
 * in the reference (its layouts are the guest's), with guest pointers
 * patched in; every untouched byte is checked and touched fields captured. */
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
enum { GAME_WEAPONS = 0x80060000, GAME_ENTRIES = 0x80061000, GAME_SHIPS = 0x80062000,
       GAME_SECTIONS = 0x80064000, GAME_NODES = 0x80065000, GAME_FACES = 0x80066000,
       GAME_CIRCUIT = 0x80067000, GAME_PADS = 0x80067800, GAME_SETUP = 0x80068000,
       GAME_POINTS = 0x80069000, GAME_PULSE = 0x8006a000, GAME_RING = 0x8006b000,
       GAME_BIRDS = 0x8006b400, GAME_BIRD_RECORDS = 0x8006b800,
       GAME_CONTROL = 0x80063f00 };
static unsigned pickup_calls, mine_calls, mine_hits, target_calls, target_sets, target_clears,
    lock_calls, lock_sets, lock_clears, lock_forward_calls, lock_fallbacks, lock_double_assigns,
    pad_calls, pad_collections, pad_sounds, hazard_calls, hazard_weapons, hazard_near, hazard_far,
    hazard_both, hazard_feedback;
static uint32_t game_random(void)
{
    static uint32_t state = 0x2468ace1u;
    state = state * 1103515245u + 12345u;
    return state ^ (state >> 15);
}

/* Preserve the retail fixture's PRNG sequence without touching native padding. */
static void skip_retail_callback_draws(void)
{
    for (unsigned k = 0; k < 3; ++k) (void)game_random();
}

/* Return the extra draw for captures with the frozen retail weapon layout. */
static uint32_t seed_heading_words(CallbackRecord *record, bool seed_direction)
{
    for (unsigned k = 0; k < 3; ++k) {
        if (seed_direction) record->dir[k] = (int32_t)game_random();
        record->velocity_pad[k] = (uint8_t)game_random();
        record->launch_heading[k] = (int32_t)game_random();
    }
    if (seed_direction) record->dir[3] = (int32_t)game_random();
    record->velocity_pad[3] = (uint8_t)game_random();
    return game_random();
}
static void pickup_sound_cases(void)
{
    static const uint32_t pickups[] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,255,0x101,0x10d,
                                       0xffffff02u,0x80000009u};
    for (unsigned guard = 0; guard < 3; ++guard)
        for (unsigned k = 0; k < sizeof pickups / sizeof *pickups; ++k) {
            prepare();
            if (guard == 1) sound->reverb.enabled = 0;
            if (guard == 2) sound->voice_cursor = 20;
            begin(); emit(21); emit(pickups[k]);
            ship_pickup_sound(sound, spatial, pickups[k]);
            snapshot(); update(false); ++pickup_calls;
        }
}
static void mine_hit_cases(void)
{
    static const int16_t lives[] = {INT16_MIN,-2,-1,0,1,2,500,INT16_MAX};
    static const uint8_t types[] = {6,6,6,6,5,7,0,255};
    static const int32_t spreads[] = {0,1,3,4,200,476,479,480,481,483,484,1000,100000,INT32_MAX};
    for (unsigned n = 0; n < 4000; ++n) {
        geometry_prepare(); memset(game, 0x5c, sizeof *game);
        const bool two = n & 1;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        const unsigned shooter = n % 5 == 0 ? game_random() % 30 : 30;
        const VECTOR origin = {(int32_t)(game_random() % 2000000) - 1000000,
                               n % 40 == 3 ? INT32_MAX : (int32_t)(game_random() % 20000) - 10000,
                               (int32_t)(game_random() % 2000000) - 1000000, 0};
        for (unsigned i = 0; i < 31; ++i) {
            CallbackRecord *w = &game->weapons[i];
            w->section = NULL;
            w->active = lives[game_random() % 8]; w->kind = types[game_random() % 8];
            w->scene_slot = (int16_t)(game_random() % 92);
            int32_t axis[3];
            for (unsigned k = 0; k < 3; ++k) {
                uint32_t r = game_random();
                axis[k] = spreads[r % (n % 3 ? 11u : 14u)];
                if (r & 0x10000) axis[k] = (int32_t)(0u - (uint32_t)axis[k]);
            }
            w->x = (int32_t)((uint32_t)origin.vx + (uint32_t)axis[0]);
            w->y = (int32_t)((uint32_t)origin.vy + (uint32_t)axis[1]);
            w->z = (int32_t)((uint32_t)origin.vz + (uint32_t)axis[2]);
            w->pos_pad = (int32_t)game_random();
        }
        if (shooter == 30) {
            game->weapons[30].x = origin.vx; game->weapons[30].y = origin.vy;
            game->weapons[30].z = origin.vz; game->weapons[30].pos_pad = origin.pad;
        }
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
            game->entries[i].node = &game->nodes[i];
        }
        geometry_begin(); emit(22); emit(n);
        CallbackRecord before[31]; SceneNodeEntry entries_before[92];
        memcpy(before, game->weapons, sizeof before); memcpy(entries_before, game->entries, sizeof entries_before);
        ship_weapon_mine_hit(sound, spatial, &game->weapons[shooter], game->weapons, game->entries,
                             &input->cameras[input->geometry.selected[0]],
                             two ? &input->cameras[input->geometry.selected[1]] : NULL);
        for (unsigned i = 0; i < 31; ++i) {
            emit((uint16_t)game->weapons[i].active);
            CallbackRecord a = game->weapons[i], b = before[i];
            a.active = b.active = 0;
            assert(callback_records_equal(&a, &b));
        }
        for (unsigned i = 0; i < 92; ++i) {
            assert(game->entries[i].node == entries_before[i].node &&
                   game->entries[i].unknown_06 == entries_before[i].unknown_06);
            emit(game->entries[i].reserved);
        }
        mine_hits += game->weapons[shooter].active == -2 && before[shooter].active != -2;
        geometry_snapshot(); ++mine_calls;
    }
}
static void target_cases(void)
{
    static const uint32_t flags[] = {0,0,0,0,0x8000,0x10000,0x18000,0x8004u,0xfffe7fffu};
    static const int32_t gaps[] = {-60,-4,-3,-1,0,1,20,47,48,100};
    for (unsigned n = 0; n < 3000; ++n) {
        prepare(); memset(game, 0x3c, sizeof *game);
        const int16_t lap_length = (int16_t)(n % 4 == 0 ? 0 : 60 + game_random() % 400);
        const int16_t count = (int16_t)(n % 9 == 0 ? 1 + game_random() % 14 : 15);
        const int32_t index = (int32_t)(n % 15);
        for (unsigned i = 0; i < 15; ++i) {
            game->order[i] = (ShipListEntry){(int16_t)game_random(), (int16_t)i};
        }
        for (unsigned i = 14; i > 0; --i) {
            unsigned j = game_random() % (i + 1);
            int16_t t = game->order[i].ship_index;
            game->order[i].ship_index = game->order[j].ship_index; game->order[j].ship_index = t;
        }
        game->sections[0].flags = (uint8_t)game_random(); game->sections[1].flags = (uint8_t)game_random();
        const int32_t base = (int32_t)(game_random() % 1000) - 500;
        for (unsigned i = 0; i < 15; ++i) {
            Ship *s = &game->ships[i];
            s->lap_slot = (int16_t)(i * 7 % 15);
            s->flags_ec = flags[game_random() % 9];
            s->section = &game->sections[game_random() & 1];
            uint32_t r = game_random();
            s->target[0] = (int8_t)(r % 4 == 0 ? -1 : r % 4 == 1 ? (int32_t)(r >> 8) % 15 : r % 4 == 2 ? 20 : -100);
            int32_t gap = gaps[(r >> 4) % 10];
            if (lap_length && (r >> 12) % 3 == 0) gap -= lap_length;
            game->laps[s->lap_slot].pos = (int16_t)(base + (i == (unsigned)index ? 0 : gap));
            game->targeted[i] = (uint8_t)((r >> 16) % 7 == 0 ? (r >> 20) | 1 : 0);
            game->racers[i].control_type = (uint8_t)((r >> 24) % 3 == 0);
            game->racers[i].participant_enabled = (uint8_t)((r >> 26) % 3 != 0);
        }
        begin(); emit(23); emit((uint32_t)index);
        Ship before[15]; memcpy(before, game->ships, sizeof before);
        ship_target_acquire(sound, spatial, game->ships, game->order, count, game->racers,
                            game->laps, lap_length, game->targeted, index);
        for (unsigned i = 0; i < 15; ++i) {
            emit((uint8_t)game->ships[i].target[0]);
            Ship a = game->ships[i], b = before[i];
            a.target[0] = b.target[0] = 0;
            assert(!memcmp(&a, &b, sizeof a));
        }
        target_sets += game->ships[index].target[0] != before[index].target[0] && game->ships[index].target[0] >= 0;
        target_clears += game->ships[index].target[0] == -1 && before[index].target[0] != -1;
        snapshot(); ++target_calls;
    }
}
static void missile_lock_cases(void)
{
    static const uint32_t flags[] = {0,0,0,0x8000,0x10000,0x18000,0x8004u,0xfffe7fffu};
    static const int32_t gaps[] = {-60,-4,-3,-1,0,1,20,47,48,55,56,100};
    for (unsigned n = 0; n < 3000; ++n) {
        prepare(); memset(game, 0x5e, sizeof *game);
        const int16_t lap_length = (int16_t)(n % 5 == 0 ? 0 : 60 + game_random() % 400);
        const int16_t count = (int16_t)(n % 11 == 0 ? 1 + game_random() % 14 : 15);
        const int32_t index = (int32_t)(n % 15);
        for (unsigned i = 0; i < 15; ++i)
            game->order[i] = (ShipListEntry){(int16_t)game_random(), (int16_t)i};
        for (unsigned i = 14; i > 0; --i) {
            const unsigned j = game_random() % (i + 1);
            const int16_t swap = game->order[i].ship_index;
            game->order[i].ship_index = game->order[j].ship_index;
            game->order[j].ship_index = swap;
        }
        game->sections[0].flags = (uint8_t)game_random();
        game->sections[1].flags = (uint8_t)game_random();
        const int32_t base = (int32_t)(game_random() % 1000) - 500;
        for (unsigned i = 0; i < 15; ++i) {
            Ship *ship = &game->ships[i];
            ship->lap_slot = (int16_t)(i * 7 % 15);
            ship->flags = game_random();
            ship->flags_ec = flags[game_random() % 8];
            ship->section = &game->sections[game_random() & 1];
            for (unsigned slot = 0; slot < 2; ++slot) {
                const uint32_t r = game_random();
                ship->target[slot] = (int8_t)(r % 2 ? (r >> 8) % 15 : -1);
                game->locks[i].weight[slot] = (int32_t)game_random();
            }
            int32_t gap = gaps[game_random() % 12];
            if (lap_length && game_random() % 3 == 0)
                gap -= lap_length;
            game->laps[ship->lap_slot].pos = (int16_t)(base + (i == (unsigned)index ? 0 : gap));
            game->racers[i].control_type = (uint8_t)(game_random() % 3 == 0);
            game->racers[i].participant_enabled = (uint8_t)(game_random() % 3 != 0);
        }
        if (!(n & 1))
            game->ships[index].flags |= 8;
        else
            game->ships[index].flags &= ~8u;
        Ship before_ships[15]; memcpy(before_ships, game->ships, sizeof before_ships);
        ShipLockOn before_locks[15]; memcpy(before_locks, game->locks, sizeof before_locks);
        begin(); emit(75); emit((uint32_t)index);
        ship_missile_lock_on_refresh(sound, spatial, game->ships, game->order, count, game->racers,
                                     game->laps, lap_length, game->locks, index);
        for (unsigned i = 0; i < 15; ++i) {
            for (unsigned slot = 0; slot < 2; ++slot) {
                emit((uint8_t)game->ships[i].target[slot]);
                emit((uint32_t)game->locks[i].weight[slot]);
            }
            Ship a = game->ships[i], b = before_ships[i];
            a.target[0] = b.target[0] = a.target[1] = b.target[1] = 0;
            assert(!memcmp(&a, &b, sizeof a));
            ShipLockOn x = game->locks[i], y = before_locks[i];
            x.weight[0] = y.weight[0] = x.weight[1] = y.weight[1] = 0;
            assert(!memcmp(&x, &y, sizeof x));
        }
        for (unsigned slot = 0; slot < 2; ++slot) {
            const int32_t before = before_ships[index].target[slot];
            const int32_t after = game->ships[index].target[slot];
            lock_sets += before != after && after >= 0;
            lock_clears += before != -1 && after == -1;
        }
        lock_forward_calls += !(before_ships[index].flags & 8);
        lock_fallbacks += before_ships[index].target[1] == -1 && game->ships[index].target[1] != -1 &&
                          game->locks[index].weight[1] == 24;
        lock_double_assigns += before_ships[index].target[0] == -1 && before_ships[index].target[1] == -1 &&
                               game->ships[index].target[0] != -1 && game->ships[index].target[1] != -1;
        snapshot(); ++lock_calls;
    }
}

static void pad_cases(void)
{
    static const int32_t delays[] = {-5,-1,0,1,100,INT32_MIN,INT32_MAX,77};
    static const int32_t scales[] = {1,2,3,4,1,2,-1,0x7fffffff};
    static const uint8_t previous[] = {99,0,1,6,13};
    for (unsigned n = 0; n < 3000; ++n) {
        prepare(); memset(game, 0x6b, sizeof *game);
        const int32_t phase = n % 10 == 0 ? 8 : (int32_t[]){8,7,0}[game_random() % 3];
        const uint8_t challenge_kind = n % 20 == 0 ? 2 : (uint8_t)(game_random() % 3);
        const int32_t speed_scale = scales[game_random() % 8];
        const uint16_t speed_class = (uint16_t)(game_random() % 9);
        const int8_t control = (int8_t)(game_random() % 4);
        const uint8_t type8 = (uint8_t)(game_random() & 1), four_first = (uint8_t)(game_random() & 1);
        uint8_t reserved = (uint8_t)(game_random() & 1);
        int32_t random = (int32_t)(game_random() | 1u);
        const int32_t count = (int32_t)(n % 7);
        for (unsigned row = 0; row < 2; ++row) {
            int16_t sum = 0;
            for (unsigned k = 0; k < 8; ++k) game->thresholds[row][k] = sum = (int16_t)(sum + 1 + game_random() % 30);
        }
        memset(game->enabled, 1, sizeof game->enabled);
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            face->flags = (uint8_t)((face->flags & ~1u) | (f >= 56 || game_random() % 3 == 0));
        }
        for (unsigned k = 0; k < 3; ++k) game->pad_sections[k].face = (int16_t)(game_random() % 51);
        for (unsigned j = 0; j < 12; ++j) {
            Ship *ship = &game->ships[j];
            ship->section = &game->pad_sections[game_random() % 3];
            ship->flags_ec = game_random() % 6 == 0 ? 0x8000u | game_random() : game_random() & ~0x8000u;
            ship->flags = game_random();
            ship->pickup = game_random() % 10 < 7 ? 0 : (uint8_t)(1 + game_random() % 13);
            ship->last_rolled_pickup = previous[game_random() % 5];
            Racer *racer = &game->racers[j];
            racer->control_type = (uint8_t)(game_random() % 3 == 0);
            racer->participant_enabled = (uint8_t)(game_random() & 1);
            racer->pickup_blink_timer = (int32_t)game_random();
        }
        for (int32_t i = 0; i < count; ++i) {
            SectionMarker *pad = &game->pads[i];
            pad->section = &game->pad_sections[game_random() % 2];
            pad->flags = (int16_t)game_random(); pad->angle = (int16_t)game_random();
            pad->respawn_timer = delays[game_random() % 8];
            pad->ship_exclusion_mask = (int32_t)(game_random() & game_random());
        }
        begin(); emit(24); emit(n);
        for (unsigned i = 0; i < 64; ++i) {
            uint32_t value = 0x9e3779b9u * (i + n + 1);
            if (i < 32) gte_write_data(geometry_gte, i, value);
            else gte_write_ctrl(geometry_gte, i - 32, value);
        }
        Ship before[12]; Racer racers_before[12];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        int32_t delays_before[6];
        for (int32_t i = 0; i < count; ++i) delays_before[i] = game->pads[i].ship_exclusion_mask;
        const ShipPickupRoll roll = {&random, &reserved, type8, four_first, control,
                                     (const int16_t (*)[8])game->thresholds, (const uint8_t (*)[4][8])game->enabled};
        const ShipPickupPads pads = {sound, spatial, geometry_gte, game->faces, game->racers, &roll,
                                     phase, speed_scale, speed_class, challenge_kind};
        ship_pickup_pads(&pads, game->ships, game->pads, count);
        for (unsigned i = 0; i < 64; ++i)
            emit(i < 32 ? gte_read_data(geometry_gte, i) : gte_read_ctrl(geometry_gte, i - 32));
        for (unsigned f = 0; f < 64; ++f) {
            const uint8_t *bytes = (const uint8_t *)&game->faces[f];
            for (unsigned b = 0; b < sizeof game->faces[f]; b += 4)
                emit((uint32_t)bytes[b] | (uint32_t)bytes[b + 1] << 8 | (uint32_t)bytes[b + 2] << 16 | (uint32_t)bytes[b + 3] << 24);
        }
        for (int32_t i = 0; i < count; ++i) {
            const SectionMarker *pad = &game->pads[i];
            emit((uint16_t)pad->flags | (uint32_t)(uint16_t)pad->angle << 16);
            emit((uint32_t)pad->respawn_timer); emit((uint32_t)pad->ship_exclusion_mask);
            pad_collections += pad->ship_exclusion_mask != delays_before[i];
        }
        for (unsigned j = 0; j < 12; ++j) {
            emit(game->ships[j].pickup | (uint32_t)game->ships[j].last_rolled_pickup << 8);
            emit((uint32_t)game->racers[j].pickup_blink_timer);
            Ship a = game->ships[j], b = before[j];
            a.pickup = b.pickup = 0; a.last_rolled_pickup = b.last_rolled_pickup = 0;
            assert(!memcmp(&a, &b, sizeof a));
            Racer ra = game->racers[j], rb = racers_before[j];
            pad_sounds += ra.pickup_blink_timer == 31 && rb.pickup_blink_timer != 31;
            ra.pickup_blink_timer = rb.pickup_blink_timer = 0;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        emit((uint32_t)random); emit(reserved);
        snapshot(); ++pad_calls;
    }
}
/* Gate hazard 8014df60 over a 32-point, 64-face circuit with four linked
 * sections. Ships sit near random points so the plane window, both edge
 * tests and the stale probe point are reached; weapons share the record's
 * sections; scene entry 1 (retail Scene.node) carries two kind-4 pulse
 * records. */
static int32_t hazard_coordinate(bool wide, int32_t spread)
{
    return wide ? (int32_t)game_random() : (int32_t)(game_random() % (uint32_t)(2 * spread + 1)) - spread;
}
static void gate_hazard_cases(void)
{
    static const int16_t lives[] = {INT16_MIN,-1,0,1,2,40,114,115,116,117,125,126,200,INT16_MAX};
    static const int32_t speed_scales[] = {1,2,3,4,1,2,-1,0x7fffffff,-2,-300};
    static const int32_t shifts[] = {0,1,2,3,4,5,26,31,32,-1,INT32_MAX};
    static const int32_t gate_scales[] = {1,-1,7,600,4096,0x7fffffff,INT32_MIN,-4096};
    static const int32_t sizes[] = {0,1,64,100,1000,4096,0x40000000,-600,INT32_MIN,INT32_MAX};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    static const int32_t values[] = {0,1,0x7fff,0x8000,0x8001,-1,INT32_MIN,INT32_MAX};
    static const int32_t priorities[] = {0,1,1,2,-1,INT32_MIN,INT32_MAX,0};
    static const uint8_t types[] = {8,8,8,8,7,6,0,255};
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x4e, sizeof *game);
        const bool two = n & 1, wide = n % 16 == 5;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        const int32_t speed_scale = speed_scales[game_random() % 10];
        const int32_t physics_shift = shifts[game_random() % 11];
        const int32_t random_a = (int32_t)game_random(), random_b = (int32_t)game_random();
        const int32_t life_base = n % 7 ? 10 : (int32_t)(game_random() % 64) - 16;
        const int32_t life_limit = n % 7 ? 25 : (int32_t)(game_random() % 64) - 16;
        uint8_t type8 = (uint8_t)game_random(), four = (uint8_t)game_random();
        for (unsigned p = 0; p < 32; ++p)
            game->points[p] = (TrackPoint){hazard_coordinate(wide, 4000), hazard_coordinate(wide, 4000),
                                           hazard_coordinate(wide, 4000)};
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            for (unsigned k = 0; k < 4; ++k) face->point[k] = (int16_t)(game_random() % 32);
            face->flags = (uint8_t)((face->flags & ~1u) | (f >= 56 || game_random() % 3 == 0));
        }
        Section *sections = game->hazard_sections;
        for (unsigned k = 0; k < 4; ++k) {
            sections[k].next = &sections[(k + 1) % 4];
            sections[k].face = (int16_t)(game_random() % 51);
            for (unsigned a = 0; a < 3; ++a) sections[k].pos[a] = hazard_coordinate(wide, 20000);
        }
        Position *gate = &game->gate;
        for (unsigned b = 0; b < sizeof *gate; ++b) ((uint8_t *)gate)[b] = (uint8_t)game_random();
        if (n % 5) {
            const int16_t *normal = normals[game_random() % 8];
            gate->normal = (SVECTOR){normal[0], normal[1], normal[2], (int16_t)game_random()};
        }
        gate->scale = gate_scales[game_random() % 8];
        gate->activity_counter = sizes[game_random() % 10]; gate->full_scale = sizes[game_random() % 10];
        game->circuit = (Circuit){32, 64, 4, game->points, game->faces, sections, 0, 0, {0}};
        for (unsigned j = 0; j < 15; ++j) {
            Ship *ship = &game->ships[j];
            const TrackPoint *base = &game->points[game_random() % 32];
            ship->pos = (VECTOR){(int32_t)((uint32_t)base->vx + (uint32_t)hazard_coordinate(wide, 1500)),
                                 (int32_t)((uint32_t)base->vy + (uint32_t)hazard_coordinate(wide, 1500)),
                                 (int32_t)((uint32_t)base->vz + (uint32_t)hazard_coordinate(wide, 1500)),
                                 (int32_t)game_random()};
            ship->vel = (VECTOR){hazard_coordinate(wide, 100000), hazard_coordinate(wide, 100000),
                                 hazard_coordinate(wide, 100000), (int32_t)game_random()};
            for (unsigned a = 0; a < 3; ++a) {
                ship->acc[a] = (int32_t)game_random();
                ship->angle[a] = (int16_t)game_random(); ship->rate[a] = (int16_t)game_random();
            }
            ship->section = &sections[game_random() % 4];
            ship->flags_ec = game_random() % 6 == 0 ? 0x8000u | game_random() : game_random() & ~0x8000u;
            ShipRacerFeedback *feedback = &game->racers[j].feedback;
            feedback->enabled = (int32_t)(game_random() & 1);
            feedback->request_value = (int32_t)game_random(); feedback->request_priority = (int32_t)game_random();
            feedback->effect_value = values[game_random() % 8];
            feedback->effect_priority = priorities[game_random() % 8];
            feedback->effect_payload = (int32_t)game_random();
        }
        for (unsigned i = 0; i < 31; ++i) {
            CallbackRecord *w = &game->weapons[i];
            w->section = &sections[game_random() % 4];
            w->active = lives[game_random() % 14]; w->kind = types[game_random() % 8];
            w->kind_data[0] = (uint8_t)game_random(); w->ship_index = (uint8_t)game_random();
            w->x = hazard_coordinate(wide, 20000); w->y = hazard_coordinate(wide, 2000);
            w->z = hazard_coordinate(wide, 20000); w->pos_pad = (int32_t)game_random();
        }
        const unsigned record_index = n % 4 == 0 ? game_random() % 30 : 30;
        CallbackRecord *record = &game->weapons[record_index];
        record->ship_index = (uint8_t)(n % 3 ? game_random() % 15 : game_random());
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
            game->entries[i].node = &game->nodes[i];
        }
        const unsigned slot_index = game_random() % 92;
        VariableRecordList *pulse = &game->nodes[1].list;
        pulse->vertex_count = (uint8_t)(game_random() % 2); pulse->count = 2;
        pulse->table = game->pulse_table; pulse->records = (VariableRecord *)game->pulse_records;
        for (unsigned i = 0; i < 2; ++i)
            game->pulse_table[i] = (VariableRecordTableEntry){(int16_t)game_random(), (int16_t)game_random(),
                                                              (int16_t)game_random()};
        for (unsigned b = 0; b < sizeof game->pulse_records; ++b) game->pulse_records[b] = (uint8_t)game_random();
        game->pulse_records[0] = game->pulse_records[24] = 4;
        game->pulse_records[0x10] = (uint8_t)(game_random() & 1);
        game->pulse_records[24 + 0x10] = (uint8_t)(game_random() & 1);

        geometry_begin(); emit(25); emit(n);
        Ship before[15]; Racer racers_before[15]; CallbackRecord weapons_before[31]; SceneNodeEntry entries_before[92];
        Section sections_before[4]; Position gate_before; memcpy(&gate_before, gate, sizeof gate_before);
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(weapons_before, game->weapons, sizeof weapons_before);
        memcpy(entries_before, game->entries, sizeof entries_before);
        memcpy(sections_before, sections, sizeof sections_before);
        TrackFace faces_before[64]; TrackPoint points_before[32];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        const ShipGateHazard hazard = {gate, &game->circuit, game->racers,
                                       &input->cameras[input->geometry.selected[0]],
                                       two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                       pulse, geometry_gte, random_a, random_b, physics_shift, &type8, &four};
        const int32_t durations[13] = {[3] = life_base, [4] = life_limit};
        /* The reference passes entry slot_index as 8014df60's slot, which the
         * dispatcher's entries base supplies as entry 0. */
        const ShipWeapons weapons = {.records = game->weapons, .ships = game->ships,
                                     .entries = &game->entries[slot_index], .speed_scale = speed_scale,
                                     .sound = sound, .spatial = spatial, .durations = durations,
                                     .gate_hazard = &hazard};
        ship_gate_hazard_update(record, &weapons);
        assert(!memcmp(sections, sections_before, sizeof sections_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        assert(!memcmp(gate, &gate_before, offsetof(Position, normal)));
        /* As in check-camera: retail's grid pass sets the padding halfword
         * before target to grid_short[1][1]; nothing reads it, so it stays
         * out of the capture. */
        _Static_assert(offsetof(Position, grid_short) + sizeof gate->grid_short == 0x4fa &&
                       offsetof(Position, target) == 0x4fc, "retail layout");
        uint8_t gate_bytes[sizeof *gate];
        memcpy(gate_bytes, gate, sizeof gate_bytes);
        memset(gate_bytes + 0x4fa, 0, 2);
        for (size_t b = offsetof(Position, normal); b + 4 <= sizeof gate_bytes; b += 4) {
            uint32_t word; memcpy(&word, gate_bytes + b, 4); emit(word);
        }
        hazard_near += (gate->flags & 2) != 0; hazard_far += (gate->flags & 1) != 0;
        hazard_both += (gate->flags & 3) == 3;
        for (unsigned j = 0; j < 15; ++j) {
            Ship a = game->ships[j], b = before[j];
            const int32_t words[] = {a.pos.vx, a.pos.vy, a.pos.vz, a.vel.vx, a.vel.vy, a.vel.vz,
                                     a.acc[0], a.acc[1], a.acc[2]};
            for (unsigned k = 0; k < 9; ++k) emit((uint32_t)words[k]);
            emit((uint16_t)a.angle[1] | (uint32_t)(uint16_t)a.rate[2] << 16);
            a.pos = b.pos; a.vel = b.vel; memcpy(a.acc, b.acc, sizeof a.acc);
            a.angle[1] = b.angle[1]; a.rate[2] = b.rate[2];
            assert(!memcmp(&a, &b, sizeof a));
            const ShipRacerFeedback *f = &game->racers[j].feedback;
            const int32_t lanes[] = {f->enabled, f->request_value, f->request_priority,
                                     f->effect_value, f->effect_priority, f->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            hazard_feedback += memcmp(f, &racers_before[j].feedback, sizeof *f) != 0;
            Racer ra = game->racers[j], rb = racers_before[j];
            ra.feedback = rb.feedback;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        for (unsigned i = 0; i < 31; ++i) {
            emit((uint16_t)game->weapons[i].active);
            hazard_weapons += i < 30 && game->weapons[i].active == -1 && weapons_before[i].active > 0;
            CallbackRecord a = game->weapons[i], b = weapons_before[i];
            a.active = b.active = 0;
            assert(callback_records_equal(&a, &b));
        }
        for (unsigned i = 0; i < 92; ++i) {
            assert(game->entries[i].node == entries_before[i].node &&
                   game->entries[i].unknown_06 == entries_before[i].unknown_06);
            emit(game->entries[i].reserved);
        }
        for (unsigned b = 0; b < sizeof game->pulse_records; b += 4)
            emit((uint32_t)game->pulse_records[b] | (uint32_t)game->pulse_records[b + 1] << 8 |
                 (uint32_t)game->pulse_records[b + 2] << 16 | (uint32_t)game->pulse_records[b + 3] << 24);
        emit(type8 | (uint32_t)four << 8);
        geometry_snapshot(); ++hazard_calls;
    }
}
/* Damage 801562b8, appended after the gate hazards: every table id plus
 * unknown ids, table and explicit amounts (including wrapping extremes),
 * every class, destroyed/disabled/walk-mode exits, both race flag gates,
 * challenge multipliers, thrust controls, the targeted phase, fractions
 * around the 0x4c warning and 100 wreck energies, wreck counters, and
 * cheat clears of the damaged or another viewed racer before wreck checks. */
static unsigned damage_calls, damage_wrecks, damage_shields, damage_warnings, damage_feedback,
    damage_clamped, damage_ignored, damage_cheat_self, damage_cheat_other,
    damage_cheat_early, damage_cheat_wreck;
static void damage_chase(ViewCamera *camera, Racer *racer) { (void)camera; (void)racer; abort(); }
static void damage_other(ViewCamera *camera, Racer *racer) { (void)camera; (void)racer; abort(); }
static void damage_cases(void)
{
    static const int32_t ids[] = {0,1,2,3,5,12,13,14,15,0x10,0x80,0x81,0x82,0x83,4,0x7f,0x84,-1};
    static const int32_t amounts[] = {1,-1,0x100,-0x5000,0x7fffffff,INT32_MIN,0x1000000,-0x4c00};
    static const int32_t energies[] = {0,10,0x4b,0x4c,0x4d,80,99,100,101,200};
    static const int32_t previous[] = {0,0x4b,0x4c,0x4d,99,100,-1,0x4b};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    static const int32_t effect_values[] = {0,0x8000,0xb400,0x12c00,0x20000,-1};
    static const uint32_t flag_bits[] = {0x4000,0x20000,4,0x10000,0x80000000u,1};
    for (unsigned n = 0; n < 6000; ++n) {
        prepare(); memset(game, 0x5d, sizeof *game);
        const int32_t id = ids[n % 18], index = (int32_t)(n / 18 % 15);
        const uint8_t cheat = n % 3 ? (uint8_t)(1 + n % 255) : 0;
        const uint8_t viewed = (uint8_t)(n % 2 ? (index + 1) % 15 : index);
        const int32_t amount = n % 4 ? 0 : (n / 4 % 3 ? amounts[game_random() % 8] : (int32_t)game_random());
        const uint16_t count = (uint16_t)(n % 37 == 0 ? 0 : n % 11 == 0 ? 1 + game_random() % 14 : 15);
        const int32_t walk_mode = n % 23 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
        RaceFlags flags; memset(&flags, 0xc4, sizeof flags);
        flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        const int32_t challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
        const int32_t phase = game_random() % 2 ? 1 : (int32_t[]){0,6,7,8}[game_random() % 4];
        const int32_t target = game_random() % 2 ? index : (int32_t)(game_random() % 16) - 1;
        const int8_t control = (int8_t)((int32_t)(game_random() % 7) - 1);
        int32_t fractions[15], levels[15], wrecks[15], timers5[15], timers11[15], last[15];
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            uint32_t bits = game_random();
            r->control_type = (uint8_t)(bits % 3 == 2 ? 0x41 : bits % 3);
            r->participant_enabled = (uint8_t)(bits >> 4 & 1 ? 1 : bits >> 5 & 3);
            r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
            r->f34c = game_random();
            r->f39c = damage_other;
            r->feedback = (ShipRacerFeedback){(int32_t)(game_random() & 1), (int32_t)game_random(),
                (int32_t)game_random(), effect_values[game_random() % 6], (int32_t)(game_random() % 4) - 1,
                (int32_t)game_random()};
            Ship *s = &game->ships[i];
            s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
            s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
            s->cls = (uint8_t)(game_random() % 8);
            s->flags = game_random() & ~(0x4000u | 0x20000u | 4u | 0x10000u);
            for (unsigned b = 0; b < 6; ++b) if (game_random() % 3 == 0) s->flags |= flag_bits[b];
            bits = game_random();
            const int32_t level = energies[bits % 10];
            fractions[i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
            levels[i] = (int32_t)game_random(); wrecks[i] = wreck_values[game_random() % 8];
            timers5[i] = (int32_t)game_random(); timers11[i] = (int32_t)game_random();
            last[i] = previous[game_random() % 8];
        }
        if (n % 9 == 1) game->racers[index].destroyed = 0;
        begin(); emit(26); emit(n);
        Ship before[15]; Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        const int32_t fraction_before = fractions[index], level_before = levels[index], last_before = last[index];
        const int32_t viewed_before = levels[viewed], wreck_before = wrecks[index];
        const ShipDamage damage = {game->racers, game->ships, count, walk_mode, &flags, challenge, phase,
                                   target, control, fractions, levels, wrecks, timers5, timers11, last,
                                   damage_chase, sound, spatial, cheat, viewed};
        ship_damage(&damage, id, index, amount);
        const int32_t *arrays_after[] = {fractions, levels, wrecks, timers5, timers11, last};
        for (unsigned k = 0; k < 6; ++k)
            for (unsigned i = 0; i < 15; ++i) emit((uint32_t)arrays_after[k][i]);
        for (unsigned j = 0; j < 15; ++j) {
            Ship a = game->ships[j], b = before[j];
            emit((uint16_t)a.thrust_scalar); emit(a.flags);
            a.thrust_scalar = b.thrust_scalar; a.flags = b.flags;
            assert(!memcmp(&a, &b, sizeof a));
            Racer ra = game->racers[j], rb = racers_before[j];
            const ShipRacerFeedback *f = &ra.feedback;
            const int32_t lanes[] = {f->enabled, f->request_value, f->request_priority,
                                     f->effect_value, f->effect_priority, f->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            damage_feedback += memcmp(f, &rb.feedback, sizeof *f) != 0;
            assert(ra.f39c == damage_chase || ra.f39c == damage_other);
            emit(ra.f34c); emit(ra.f39c == damage_chase);
            damage_wrecks += ra.f39c == damage_chase;
            ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        damage_shields += flags.shield_gate && game->racers[index].f34c == 0 && fractions[index] == fraction_before &&
                          racers_before[index].f34c != 0 && !racers_before[index].destroyed;
        damage_warnings += last_before < 0x4c && levels[index] >= 0x4c && levels[index] < 100 &&
                           last[index] == levels[index] && racers_before[index].control_type == 0 &&
                           racers_before[index].participant_enabled == 1;
        damage_clamped += fractions[index] == 0 && fraction_before != 0;
        damage_ignored += fractions[index] == fraction_before && levels[index] == level_before &&
                          last[index] == last_before;
        if (cheat && viewed_before && !levels[viewed]) {
            if (viewed == index) {
                ++damage_cheat_self;
                if (fractions[index] >= 100 * 256 && wreck_before == -1) {
                    assert(wrecks[index] == -1 && last[index] == 0);
                    ++damage_cheat_wreck;
                }
            } else {
                ++damage_cheat_other;
            }
        }
        if (cheat && (racers_before[index].destroyed || walk_mode == 1)) {
            assert(levels[viewed] == viewed_before);
            ++damage_cheat_early;
        }
        snapshot(); ++damage_calls;
    }
}
/* Type-8 projectile 80154e34, appended after damage: holds in front of
 * type-zero and other owners around start * 5 (including wrapped tuning),
 * first-call launches over every shift wrap, ring walks in all walk modes
 * with and without branches, track riding along distinct points, hits on
 * plain, shielded (0x4000 / flags_ec 0x10000) and 0x20000 ships of both
 * racer kinds with kill credits, skipped 0x8000 ships, walls behind
 * unflagged faces, flags-2 sections, and birds woken or not. */
static unsigned projectile_calls, projectile_holds, projectile_launches, projectile_hits, projectile_shielded,
    projectile_marked, projectile_walls, projectile_wakes, projectile_kills, projectile_clears;
static ShipBirds *projectile_birds;
static void projectile_cases(void)
{
    static const int16_t lives[] = {INT16_MIN,-1,0,1,2,49,50,51,52,53,60,75,76,200,INT16_MAX,3};
    static const int32_t speed_scales[] = {1,2,3,4,1,2,-1,0x10001};
    static const int32_t shifts[] = {0,1,2,12,26,31,-6,INT32_MAX};
    static const int32_t starts[] = {10,1,3,-2,0x40000000,10};
    static const int32_t lengths[] = {15,11,0,30,-5,9};
    static const int32_t energies[] = {0,10,0x4b,0x4c,80,99,100,101};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    if (!projectile_birds) assert((projectile_birds = calloc(1, sizeof *projectile_birds)));
    for (unsigned n = 0; n < 4000; ++n) {
        geometry_prepare(); memset(game, 0x6b, sizeof *game);
        const bool two = n & 1;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        /* Points 3000 apart on an 8 x 4 grid: every face's first point
         * differs in x/z from its successor's and from the next section's. */
        for (unsigned p = 0; p < 32; ++p)
            game->points[p] = (TrackPoint){(int32_t)(p % 8) * 3000 - 10500 + (int32_t)(game_random() % 1000) - 500,
                                           (int32_t)(game_random() % 800) - 400,
                                           (int32_t)(p / 8) * 3000 - 4500 + (int32_t)(game_random() % 1000) - 500};
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            face->point[0] = (int16_t)(f % 32);
            const int16_t *normal = normals[game_random() % 8];
            face->normal = (Normal){normal[0], normal[1], normal[2]};
            face->flags = (uint8_t)((face->flags & ~1u) | (game_random() % 3 == 0));
        }
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *s = &ring[k];
            s->flags = (uint8_t)game_random();
            s->next = &ring[(k + 1) % 8]; s->prev = &ring[(k + 7) % 8]; s->branch = NULL;
            s->face = (int16_t)(k * 6);
            game->faces[k * 6 + game_random() % 3].flags |= 1;
            s->face_count = (int16_t)(1 + game_random() % 6);
            s->flags = (uint8_t)(game_random() % 4 == 0 ? s->flags | 2 : s->flags & ~2u);
            const TrackPoint *base = &game->points[k * 6 % 32];
            for (unsigned a = 0; a < 3; ++a)
                s->pos[a] = (int32_t)((uint32_t)(&base->vx)[a] + game_random() % 2000 - 1000);
        }
        if (n % 5 == 2) ring[game_random() % 8].branch = &ring[game_random() % 8];
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};

        const int32_t speed_scale = speed_scales[game_random() % 8];
        const int32_t physics_shift = n % 3 ? 2 : shifts[game_random() % 8];
        const int32_t start = n % 7 ? 10 : starts[game_random() % 6];
        const int32_t length = n % 7 ? 15 : lengths[game_random() % 6];
        const int32_t random_a = (int32_t)game_random(), random_b = (int32_t)game_random();
        uint32_t bird_random = game_random();
        uint8_t type8 = (uint8_t)game_random();
        const uint16_t count = (uint16_t)(n % 29 == 0 ? 0 : n % 13 == 0 ? 1 + game_random() % 14 : 15);
        const int32_t walk_mode = n % 11 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
        RaceFlags flags; memset(&flags, 0xc4, sizeof flags);
        flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        const int32_t challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
        const int32_t phase = (int32_t[]){1,6,7,8}[game_random() % 4];
        const int32_t target = (int32_t)(game_random() % 16) - 1;
        const int8_t control = (int8_t)((int32_t)(game_random() % 7) - 1);

        /* Field by field: byte fills would draw per pointer width. */
        CallbackRecord *record = &game->projectile;
        record->callback = NULL; record->notify = NULL;
        record->floor_distance_or_wave_steps = (int16_t)game_random(); record->scene_slot = (int16_t)game_random();
        record->kind_data[1] = (uint8_t)game_random(); record->dir[3] = (int32_t)game_random();
        const uint32_t retail_heading_tail = seed_heading_words(record, false);
        record->pos_pad = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        record->active = lives[game_random() % 16];
        record->ship_index = (uint8_t)(game_random() % 15);
        record->kind_data[0] = (uint8_t)(n % 2 ? 0 : game_random() % 3);
        record->section = &ring[game_random() % 8];
        const TrackPoint *spot = &game->points[game_random() % 32];
        record->x = spot->vx + (int32_t)(game_random() % 3000) - 1500;
        record->y = (int32_t)(game_random() % 4000) - 2000;
        record->z = spot->vz + (int32_t)(game_random() % 3000) - 1500;
        for (unsigned k = 0; k < 3; ++k) record->dir[k] = (int32_t)(game_random() % 800) - 400;
        record->vel_x = (int32_t)(game_random() % 3000) - 1500;
        record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)(game_random() % 3000) - 1500;

        int32_t fractions[15], levels[15], wrecks[15], timers5[15], timers11[15], last[15];
        uint32_t scores[15]; uint8_t tallies[0x24], league[0xac];
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            uint32_t bits = game_random();
            r->control_type = (uint8_t)(bits % 3 == 2 ? 0x41 : bits % 3);
            r->participant_enabled = (uint8_t)(bits >> 4 & 1 ? 1 : bits >> 5 & 3);
            r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
            r->f34c = game_random(); r->f39c = damage_other;
            r->feedback = (ShipRacerFeedback){(int32_t)(game_random() & 1), (int32_t)game_random(),
                (int32_t)game_random(), (int32_t)(game_random() % 0x20000), (int32_t)(game_random() % 4) - 1,
                (int32_t)game_random()};
            Ship *s = &game->ships[i];
            const bool near = game_random() % 3 == 0;
            const int32_t reach = near ? 1600 : 30000;
            s->pos = (VECTOR){record->x + (int32_t)(game_random() % (uint32_t)reach) - reach / 2,
                              (int32_t)(game_random() % 1600) - 1100,
                              record->z + (int32_t)(game_random() % (uint32_t)reach) - reach / 2, (int32_t)game_random()};
            s->vel = (VECTOR){(int32_t)(game_random() % 200000) - 100000, (int32_t)(game_random() % 200000) - 100000,
                              (int32_t)(game_random() % 200000) - 100000, (int32_t)game_random()};
            for (unsigned a = 0; a < 3; ++a) {
                s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
                s->up_axis[a] = (int32_t)(game_random() % 16384) - 8192;
                s->rate[a] = (int16_t)game_random();
            }
            s->section = &ring[game_random() % 8];
            s->speed = (uint16_t)game_random(); s->yaw_bias = (int16_t)game_random();
            s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
            s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
            s->cls = (uint8_t)(game_random() % 8);
            s->flags = game_random() & ~(0x4000u | 0x20000u | 4u | 0x10000u);
            if (game_random() % 4 == 0) s->flags |= 0x4000;
            if (game_random() % 3 == 0) s->flags |= 4;
            s->flags_ec = game_random() & ~(0x8000u | 0x10000u | 0x20000u);
            if (game_random() % 6 == 0) s->flags_ec |= 0x8000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x10000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x20000;
            bits = game_random();
            const int32_t level = energies[bits % 8];
            fractions[i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
            levels[i] = energies[game_random() % 8]; wrecks[i] = wreck_values[game_random() % 8];
            timers5[i] = (int32_t)game_random(); timers11[i] = (int32_t)game_random();
            last[i] = (int32_t)(game_random() % 120);
            scores[i] = game_random();
        }
        for (unsigned b = 0; b < sizeof tallies; ++b) tallies[b] = (uint8_t)game_random();
        for (unsigned b = 0; b < sizeof league; ++b) league[b] = (uint8_t)game_random();
        const int32_t bird_count = (int32_t)(n % 6 == 0 ? 0 : 1 + game_random() % 4);
        const int32_t gulls = (int32_t[]){0,1,-1,3}[game_random() % 4];
        const int32_t bbirds = (int32_t[]){0,2,-1,0}[game_random() % 4];
        for (unsigned i = 0; i < 4; ++i) {
            BirdEntry *c = &game->birds[i];
            c->active = (uint8_t)game_random(); c->orbit_phase_or_timer = (int16_t)game_random();
            c->species = (uint8_t)(game_random() % 3);
            c->bird_id = (uint8_t)(game_random() % 4);
            c->group_id = (int16_t)(game_random() % 4 ? -1 : (int32_t)(game_random() % 4));
            c->placement_mode = (uint8_t)(game_random() % 4 ? 1 : game_random());
            c->shown = (uint8_t)(game_random() % 4 ? 1 + game_random() % 255 : 0);
            c->section = &ring[game_random() % 8];
            c->face = NULL; c->retail_frame_callback = c->retail_regroup_callback = c->wing_frames = NULL;
            ShipBirdRecord *r = &game->bird_records[i];
            r->model = NULL;
            r->mode = (uint8_t)(game_random() % 3 ? 4 + game_random() % 2 : game_random() % 4);
            c->state = (uint8_t *)r;
        }

        geometry_begin(); emit(27); emit(n);
        const CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15]; Section ring_before[8]; BirdEntry birds_before[4];
        ShipBirdRecord bird_records_before[4]; TrackFace faces_before[64]; TrackPoint points_before[32];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(ring_before, ring, sizeof ring_before); memcpy(birds_before, game->birds, sizeof birds_before);
        memcpy(bird_records_before, game->bird_records, sizeof bird_records_before);
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        uint32_t scores_before[15]; memcpy(scores_before, scores, sizeof scores_before);
        const int16_t decremented = (int16_t)(uint16_t)((uint32_t)record->active - (uint32_t)speed_scale);
        const bool hold = decremented > (int32_t)((uint32_t)start * 5u) &&
                          racers_before[record->ship_index].control_type == 0;
        const ShipDamage damage = {game->racers, game->ships, count, walk_mode, &flags, challenge, phase,
                                   target, control, fractions, levels, wrecks, timers5, timers11, last,
                                   damage_chase, sound, spatial, 0, 0};
        *projectile_birds = (ShipBirds){.entries = game->birds, .count = bird_count, .circuit = &game->circuit,
                                          .random = &bird_random, .gte = geometry_gte, .walk_mode = walk_mode,
                                          .gull_count = gulls, .bbird_count = bbirds};
        const ShipProjectile projectile = {&damage, scores, tallies, league, &game->circuit, projectile_birds,
                                           geometry_gte, &input->cameras[input->geometry.selected[0]],
                                           two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                           random_a, random_b, speed_scale, physics_shift, start, length, &type8};
        ship_weapon_projectile_update(record, &(ShipWeapons){.projectile = &projectile});
        assert(!memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        assert(record->callback == NULL && record->notify == NULL);
        const int32_t section_index = (int32_t)(record->section - ring);
        assert(section_index >= 0 && section_index < 8);
        const uint32_t words[] = {(uint16_t)record->active | (uint32_t)(uint16_t)record->floor_distance_or_wave_steps << 16,
            record->kind_data[0] | (uint32_t)record->kind_data[1] << 8 | (uint32_t)(uint16_t)record->scene_slot << 16,
            (uint32_t)section_index, (uint32_t)record->dir[0], (uint32_t)record->dir[1],
            (uint32_t)record->dir[2], (uint32_t)record->dir[3], (uint32_t)record->vel_x,
            (uint32_t)record->vel_y, (uint32_t)record->vel_z,
            record->velocity_pad[0] | (uint32_t)record->velocity_pad[1] << 8 | (uint32_t)record->velocity_pad[2] << 16 |
                (uint32_t)record->velocity_pad[3] << 24,
            (uint32_t)record->x, (uint32_t)record->y, (uint32_t)record->z, (uint32_t)record->pos_pad,
            (uint32_t)record->launch_heading[0], (uint32_t)record->launch_heading[1], (uint32_t)record->launch_heading[2],
            retail_heading_tail, (uint16_t)record->angle_x | (uint32_t)(uint16_t)record->angle_y << 16,
            (uint16_t)record->angle_z | (uint32_t)record->target_ship << 16 | (uint32_t)record->ship_index << 24,
            record->kind};
        for (unsigned k = 0; k < sizeof words / sizeof *words; ++k) emit(words[k]);
        const int32_t *arrays_after[] = {fractions, levels, wrecks, timers5, timers11, last};
        for (unsigned k = 0; k < 6; ++k)
            for (unsigned i = 0; i < 15; ++i) emit((uint32_t)arrays_after[k][i]);
        for (unsigned i = 0; i < 15; ++i) emit(scores[i]);
        for (unsigned b = 0; b < sizeof tallies; b += 4)
            emit(tallies[b] | (uint32_t)tallies[b + 1] << 8 | (uint32_t)tallies[b + 2] << 16 | (uint32_t)tallies[b + 3] << 24);
        for (unsigned b = 0; b < sizeof league; b += 4)
            emit(league[b] | (uint32_t)league[b + 1] << 8 | (uint32_t)league[b + 2] << 16 | (uint32_t)league[b + 3] << 24);
        for (unsigned j = 0; j < 15; ++j) {
            Ship a = game->ships[j], b = before[j];
            const uint32_t ship_words[] = {(uint32_t)a.vel.vx, (uint32_t)a.vel.vy, (uint32_t)a.vel.vz,
                a.speed | (uint32_t)(uint16_t)a.rate[2] << 16,
                (uint16_t)a.yaw_bias | (uint32_t)(uint16_t)a.thrust_scalar << 16, a.flags};
            for (unsigned k = 0; k < 6; ++k) emit(ship_words[k]);
            a.vel = b.vel; a.speed = b.speed; a.rate[2] = b.rate[2]; a.yaw_bias = b.yaw_bias;
            a.thrust_scalar = b.thrust_scalar; a.flags = b.flags;
            assert(!memcmp(&a, &b, sizeof a));
            Racer ra = game->racers[j], rb = racers_before[j];
            const ShipRacerFeedback *f = &ra.feedback;
            const int32_t lanes[] = {f->enabled, f->request_value, f->request_priority,
                                     f->effect_value, f->effect_priority, f->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            assert(ra.f39c == damage_chase || ra.f39c == damage_other);
            emit(ra.f34c); emit(ra.f39c == damage_chase);
            ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        bool woken = false;
        for (unsigned i = 0; i < 4; ++i) {
            BirdEntry a = game->birds[i], b = birds_before[i];
            emit(a.active | (uint32_t)a.shown << 8 | (uint32_t)(uint16_t)a.orbit_phase_or_timer << 16);
            emit(game->bird_records[i].mode);
            woken |= memcmp(&a, &b, sizeof a) != 0 || game->bird_records[i].mode != bird_records_before[i].mode;
            a.active = b.active; a.shown = b.shown; a.orbit_phase_or_timer = b.orbit_phase_or_timer;
            assert(!memcmp(&a, &b, sizeof a));
            ShipBirdRecord ca = game->bird_records[i];
            ca.mode = bird_records_before[i].mode;
            assert(!memcmp(&ca, &bird_records_before[i], sizeof ca));
        }
        emit(bird_random); emit(type8);
        projectile_holds += hold;
        projectile_launches += !hold && record_before.kind_data[0] == 0;
        if (!hold && record->active == -1 && decremented != -1) {
            ++projectile_hits;
            projectile_shielded += (before[record->target_ship].flags & 0x4000) != 0;
            projectile_marked += (before[record->target_ship].flags_ec & 0x20000) != 0;
        }
        projectile_walls += !hold && record->active == -2 && decremented != -2;
        projectile_wakes += woken;
        projectile_kills += memcmp(scores, scores_before, sizeof scores) != 0;
        projectile_clears += type8 == 0 && game->projectile.active <= 0;
        geometry_snapshot(); ++projectile_calls;
    }
}
/* Shield countdown 8015bb58, appended after the projectile: lives and
 * speed scales around 0x33 and 0 (halfword-only, wrapping and full-word
 * scales), every racer kind, owners viewed or not, and row-8 spatial slots
 * live or idle in either column. */
static unsigned shield_calls, shield_warnings, shield_expiries, shield_stops;
static void shield_cases(void)
{
    static const int16_t lives[] = {INT16_MIN,-1,0,1,2,0x32,0x33,0x34,0x35,0x36,0x40,100,INT16_MAX,0x34};
    static const int32_t speed_scales[] = {1,2,3,1,2,0x10001,0xffff,-1,0x10000,0x7fffffff,INT32_MIN,0x33,0x34,-0x10000};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    for (unsigned n = 0; n < 3000; ++n) {
        prepare(); memset(game, 0x3c, sizeof *game);
        const int32_t speed_scale = speed_scales[game_random() % 14];
        CallbackRecord *record = &game->projectile;
        record->callback = NULL; record->notify = NULL;
        record->active = lives[game_random() % 14];
        record->ship_index = (uint8_t)(game_random() % 15);
        const int32_t viewed = game_random() % 2 ? record->ship_index : (int32_t[]){0,14,-1,15}[game_random() % 4];
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *kind = kinds[game_random() % 6];
            game->racers[i].control_type = kind[0]; game->racers[i].participant_enabled = kind[1];
            game->ships[i].flags_ec = game_random();
        }
        for (unsigned col = 0; col < 2; ++col) {
            spatial->slot[8][col] = game_random() % 3 ? (int32_t)(game_random() % 24) : -1;
            spatial->target[8][col] = (int16_t)game_random(); spatial->current[8][col] = (int16_t)game_random();
        }
        begin(); emit(28); emit(n);
        const CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        const int32_t slot_before = spatial->slot[8][record->ship_index != viewed];
        ship_shield_update(record, &(ShipWeapons){.ships = game->ships, .racers = game->racers,
                                                   .speed_scale = speed_scale, .viewed = viewed,
                                                   .sound = sound, .spatial = spatial});
        const int32_t slot_after = spatial->slot[8][record->ship_index != viewed];
        emit((uint16_t)record->active);
        CallbackRecord a = *record; a.active = record_before.active;
        assert(callback_records_equal(&a, &record_before));
        for (unsigned j = 0; j < 15; ++j) {
            emit(game->ships[j].flags_ec);
            Ship s = game->ships[j]; s.flags_ec = before[j].flags_ec;
            assert(!memcmp(&s, &before[j], sizeof s));
        }
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        const bool mode_one = racers_before[record->ship_index].control_type == 0 &&
                              racers_before[record->ship_index].participant_enabled == 1;
        const int16_t life = (int16_t)(uint16_t)((uint32_t)record_before.active - (uint16_t)speed_scale);
        shield_warnings += mode_one && life < 0x33 && (int32_t)((uint32_t)life + (uint32_t)speed_scale) >= 0x33;
        shield_expiries += life <= 0;
        shield_stops += slot_before != -1 && slot_after == -1;
        snapshot(); ++shield_calls;
    }
}
/* Pickup-11 and pickup-5 status countdowns 801531b4/80153780, appended after
 * the shield: the shared countdown inputs, timers around the 4 and 8 steps
 * and the integer extremes, full-word positions and directions, the ship's
 * flags 4 and 0x4000 and flags_ec 0x20000, and rows 11 and 5 live or idle. */
static unsigned status_calls, status_warnings, status_expiries, status_stops, status_leads;
static void status_cases(void)
{
    static const int16_t lives[] = {INT16_MIN,-1,0,1,2,0x32,0x33,0x34,0x35,0x36,0x40,100,INT16_MAX,0x34};
    static const int32_t speed_scales[] = {1,2,3,1,2,0x10001,0xffff,-1,0x10000,0x7fffffff,INT32_MIN,0x33,0x34,-0x10000};
    static const int32_t timer_values[] = {INT32_MIN,-9,-1,0,1,3,4,5,7,8,9,100,INT32_MAX};
    static const int32_t extremes[] = {0,1,-1,63,64,-64,-65,INT32_MAX,INT32_MIN,0x12345678};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    for (unsigned n = 0; n < 4000; ++n) {
        prepare(); memset(game, 0x3c, sizeof *game);
        const unsigned eleven = n % 2, row = eleven ? 11 : 5;
        const int32_t speed_scale = speed_scales[game_random() % 14];
        CallbackRecord *record = &game->projectile;
        record->callback = NULL; record->notify = NULL;
        record->active = lives[game_random() % 14];
        record->ship_index = (uint8_t)(game_random() % 15);
        const int32_t viewed = game_random() % 2 ? record->ship_index : (int32_t[]){0,14,-1,15}[game_random() % 4];
        int32_t timers5[15], timers11[15];
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *kind = kinds[game_random() % 6];
            game->racers[i].control_type = kind[0]; game->racers[i].participant_enabled = kind[1];
            game->ships[i].flags = game_random(); game->ships[i].flags_ec = game_random();
            game->ships[i].pos.vx = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            game->ships[i].pos.vy = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            game->ships[i].pos.vz = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            for (unsigned k = 0; k < 3; ++k)
                game->ships[i].dir[k] = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            timers5[i] = game_random() % 4 ? (int32_t)game_random() : timer_values[game_random() % 13];
            timers11[i] = game_random() % 4 ? (int32_t)(game_random() % 32) - 8 : timer_values[game_random() % 13];
        }
        for (unsigned col = 0; col < 2; ++col) {
            spatial->slot[row][col] = game_random() % 3 ? (int32_t)(game_random() % 24) : -1;
            spatial->target[row][col] = (int16_t)game_random(); spatial->current[row][col] = (int16_t)game_random();
        }
        begin(); emit(29); emit(n);
        const CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        const unsigned column = record->ship_index != viewed;
        const int32_t slot_before = spatial->slot[row][column];
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .timers5 = timers5,
                                     .timers11 = timers11, .speed_scale = speed_scale, .viewed = viewed,
                                     .sound = sound, .spatial = spatial};
        if (eleven) ship_pickup11_status_update(record, &weapons);
        else ship_pickup5_status_update(record, &weapons);
        const int32_t slot_after = spatial->slot[row][column];
        emit((uint16_t)record->active);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z);
        CallbackRecord a = *record;
        a.active = record_before.active; a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        assert(callback_records_equal(&a, &record_before));
        for (unsigned j = 0; j < 15; ++j) {
            emit(game->ships[j].flags); emit(game->ships[j].flags_ec);
            emit((uint32_t)timers5[j]); emit((uint32_t)timers11[j]);
            Ship s = game->ships[j]; s.flags = before[j].flags; s.flags_ec = before[j].flags_ec;
            assert(!memcmp(&s, &before[j], sizeof s));
        }
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        const bool mode_one = racers_before[record->ship_index].control_type == 0 &&
                              racers_before[record->ship_index].participant_enabled == 1;
        const int16_t life = (int16_t)(uint16_t)((uint32_t)record_before.active - (uint16_t)speed_scale);
        status_warnings += mode_one && life < 0x33 && (int32_t)((uint32_t)life + (uint32_t)speed_scale) >= 0x33;
        status_expiries += life <= 0;
        status_stops += slot_before != -1 && slot_after == -1;
        status_leads += !eleven && (before[record->ship_index].flags & 4) != 0;
        snapshot(); ++status_calls;
    }
}
/* Laid mine 80151c64, appended after the pickup countdowns: lives around 0
 * with halfword-only and wrapping speed scales, entries 2..16 and the rest of
 * 0..91, five record-list layouts for the pulse (written, skipped and
 * revisited kinds), ships near and far of both racer kinds, shielded
 * (0x4000 / flags_ec 0x10000) and skipped 0x8000 ships, damage and kill
 * credits as for the projectile, and one or two cameras. */
static unsigned mine_update_calls, mine_update_expiries, mine_update_hits, mine_update_shielded,
    mine_update_kills;
static void mine_update_cases(void)
{
    static const int16_t lives[] = {INT16_MIN,-1,0,1,2,3,4,5,100,350,INT16_MAX,2};
    static const int32_t speed_scales[] = {1,2,3,4,-1,0x10001,0xffff,0x10002};
    static const int32_t energies[] = {0,10,0x4b,0x4c,80,99,100,101};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    static const uint8_t layouts[5][4] = {{7,1,3,0},{5,1,3,0},{2,7,0,0},{9,1,0,0},{0,0,0,0}};
    static const int16_t layout_counts[5] = {3,3,2,2,0};
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x7d, sizeof *game);
        const bool two = n & 1;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        const int32_t speed_scale = speed_scales[game_random() % 8];
        const uint16_t count = (uint16_t)(n % 29 == 0 ? 0 : n % 13 == 0 ? 1 + game_random() % 14 : 15);
        const int32_t walk_mode = n % 11 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
        RaceFlags flags; memset(&flags, 0xc4, sizeof flags);
        flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        const int32_t challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
        const int32_t phase = (int32_t[]){1,6,7,8}[game_random() % 4];
        const int32_t target = (int32_t)(game_random() % 16) - 1;
        const int8_t control = (int8_t)((int32_t)(game_random() % 7) - 1);

        /* Field by field: byte fills would draw per pointer width. */
        CallbackRecord *record = &game->projectile;
        record->callback = NULL; record->notify = NULL; record->section = NULL;
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = (uint8_t)game_random(); record->kind_data[1] = (uint8_t)game_random();
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        record->active = lives[game_random() % 12];
        record->ship_index = (uint8_t)(game_random() % 15);
        const int16_t slot = (int16_t)(n % 5 ? 2 + game_random() % 15 : game_random() % 92);
        record->scene_slot = slot;
        record->x = (int32_t)(game_random() % 200000) - 100000;
        record->y = (int32_t)(game_random() % 4000) - 2000;
        record->z = (int32_t)(game_random() % 200000) - 100000;

        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
            game->entries[i].node = &game->nodes[i];
        }
        const unsigned layout = game_random() % 5;
        VariableRecordList *list = &game->nodes[slot].list;
        list->vertex_count = (uint8_t)game_random(); list->count = layout_counts[layout];
        list->table = game->pulse_table; list->records = (VariableRecord *)game->pulse_records;
        for (unsigned b = 0; b < sizeof game->pulse_records; ++b) game->pulse_records[b] = (uint8_t)game_random();
        static const uint8_t sizes[10] = {0, 12, 24, 12, 24, 20, 28, 24, 36, 0};
        for (unsigned k = 0, offset = 0; k < (unsigned)layout_counts[layout]; ++k) {
            game->pulse_records[offset] = layouts[layout][k];
            offset += sizes[layouts[layout][k]];
        }

        int32_t fractions[15], levels[15], wrecks[15], timers5[15], timers11[15], last[15];
        uint32_t scores[15]; uint8_t tallies[0x24], league[0xac];
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            uint32_t bits = game_random();
            r->control_type = (uint8_t)(bits % 3 == 2 ? 0x41 : bits % 3);
            r->participant_enabled = (uint8_t)(bits >> 4 & 1 ? 1 : bits >> 5 & 3);
            r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
            r->f34c = game_random(); r->f39c = damage_other;
            r->feedback = (ShipRacerFeedback){(int32_t)(game_random() & 1), (int32_t)game_random(),
                (int32_t)game_random(), (int32_t)(game_random() % 0x20000), (int32_t)(game_random() % 4) - 1,
                (int32_t)game_random()};
            Ship *s = &game->ships[i];
            const bool near = game_random() % 3 == 0;
            const int32_t reach = near ? 900 : 30000;
            s->pos = (VECTOR){record->x + (int32_t)(game_random() % (uint32_t)reach) - reach / 2,
                              record->y + (int32_t)(game_random() % 400) - 200,
                              record->z + (int32_t)(game_random() % (uint32_t)reach) - reach / 2, (int32_t)game_random()};
            s->vel = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                              (int32_t)game_random()};
            for (unsigned a = 0; a < 3; ++a) {
                s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
                s->up_axis[a] = (int32_t)(game_random() % 16384) - 8192;
                s->rate[a] = (int16_t)game_random();
            }
            s->section = NULL;
            s->speed = (uint16_t)game_random(); s->yaw_bias = (int16_t)game_random();
            s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
            s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
            s->cls = (uint8_t)(game_random() % 8);
            s->flags = game_random() & ~0x4000u;
            if (game_random() % 4 == 0) s->flags |= 0x4000;
            s->flags_ec = game_random() & ~(0x8000u | 0x10000u);
            if (game_random() % 6 == 0) s->flags_ec |= 0x8000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x10000;
            bits = game_random();
            const int32_t level = energies[bits % 8];
            fractions[i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
            levels[i] = energies[game_random() % 8]; wrecks[i] = wreck_values[game_random() % 8];
            timers5[i] = (int32_t)game_random(); timers11[i] = (int32_t)game_random();
            last[i] = (int32_t)(game_random() % 120);
            scores[i] = game_random();
        }
        for (unsigned b = 0; b < sizeof tallies; ++b) tallies[b] = (uint8_t)game_random();
        for (unsigned b = 0; b < sizeof league; ++b) league[b] = (uint8_t)game_random();

        geometry_begin(); emit(30); emit(n);
        const CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15]; SceneNodeEntry entries_before[92];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(entries_before, game->entries, sizeof entries_before);
        uint32_t scores_before[15]; memcpy(scores_before, scores, sizeof scores_before);
        const int16_t decremented = (int16_t)(uint16_t)((uint32_t)record->active - (uint16_t)speed_scale);
        const ShipDamage damage = {game->racers, game->ships, count, walk_mode, &flags, challenge, phase,
                                   target, control, fractions, levels, wrecks, timers5, timers11, last,
                                   damage_chase, sound, spatial, 0, 0};
        const ShipMine mine = {&damage, scores, tallies, league, game->entries, geometry_gte,
                               &input->cameras[input->geometry.selected[0]],
                               two ? &input->cameras[input->geometry.selected[1]] : NULL, speed_scale};
        ship_mine_update(record, &(ShipWeapons){.mine = &mine});
        assert(list->table == game->pulse_table && list->records == (VariableRecord *)game->pulse_records);
        assert(record->callback == NULL && record->notify == NULL && record->section == NULL);
        CallbackRecord a = *record;
        emit((uint16_t)record->active); emit((uint16_t)record->angle_x); emit(record->target_ship);
        a.active = record_before.active; a.angle_x = record_before.angle_x; a.target_ship = record_before.target_ship;
        assert(callback_records_equal(&a, &record_before));
        const int32_t *arrays_after[] = {fractions, levels, wrecks, timers5, timers11, last};
        for (unsigned k = 0; k < 6; ++k)
            for (unsigned i = 0; i < 15; ++i) emit((uint32_t)arrays_after[k][i]);
        for (unsigned i = 0; i < 15; ++i) emit(scores[i]);
        for (unsigned b = 0; b < sizeof tallies; b += 4)
            emit(tallies[b] | (uint32_t)tallies[b + 1] << 8 | (uint32_t)tallies[b + 2] << 16 | (uint32_t)tallies[b + 3] << 24);
        for (unsigned b = 0; b < sizeof league; b += 4)
            emit(league[b] | (uint32_t)league[b + 1] << 8 | (uint32_t)league[b + 2] << 16 | (uint32_t)league[b + 3] << 24);
        for (unsigned j = 0; j < 15; ++j) {
            Ship sa = game->ships[j], sb = before[j];
            const uint32_t ship_words[] = {(uint32_t)sa.vel.vx, (uint32_t)sa.vel.vy, (uint32_t)sa.vel.vz,
                sa.speed, (uint16_t)sa.thrust_scalar, sa.flags, sa.flags_ec};
            for (unsigned k = 0; k < 7; ++k) emit(ship_words[k]);
            sa.vel = sb.vel; sa.speed = sb.speed; sa.thrust_scalar = sb.thrust_scalar;
            sa.flags = sb.flags; sa.flags_ec = sb.flags_ec;
            assert(!memcmp(&sa, &sb, sizeof sa));
            Racer ra = game->racers[j], rb = racers_before[j];
            const ShipRacerFeedback *f = &ra.feedback;
            const int32_t lanes[] = {f->enabled, f->request_value, f->request_priority,
                                     f->effect_value, f->effect_priority, f->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            assert(ra.f39c == damage_chase || ra.f39c == damage_other);
            emit(ra.f34c); emit(ra.f39c == damage_chase);
            ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        for (unsigned i = 0; i < 92; ++i) {
            assert(game->entries[i].node == entries_before[i].node &&
                   game->entries[i].unknown_06 == entries_before[i].unknown_06);
            emit(game->entries[i].reserved);
        }
        for (unsigned b = 0; b < sizeof game->pulse_records; b += 4)
            emit((uint32_t)game->pulse_records[b] | (uint32_t)game->pulse_records[b + 1] << 8 |
                 (uint32_t)game->pulse_records[b + 2] << 16 | (uint32_t)game->pulse_records[b + 3] << 24);
        mine_update_expiries += decremented <= 0;
        if (decremented > 0 && record->active == -1) {
            ++mine_update_hits;
            mine_update_shielded += record->target_ship == record_before.target_ship;
        }
        mine_update_kills += memcmp(scores, scores_before, sizeof scores) != 0;
        geometry_snapshot(); ++mine_update_calls;
    }
}
/* Track wave callback 801508cc, appended after the mine update: rings of 8
 * to 200 sections (rings longer than the 80-section walks make the past-40
 * double lowering and the 20/30-section branch runs observable, and longer
 * than both expiry walks the full flatten; some long rings start mid-ring
 * with the last section, or as a near miss the one before it, marked so the
 * full flatten reaches it),
 * marks from negative to past the raise cap, flags-4/8 branches, step
 * accumulators, heights 0..8 and lives around 9, type 4/6/10 records (one
 * type 10 for the full flatten), particle pools from exhausted to full,
 * event indices through the 255 wrap and one or two cameras. Some section
 * keeps a non-negative mark: otherwise retail's marked walk never ends
 * (native aborts). Colour top bytes of events and particles are retail
 * stack and masked. */
static unsigned wave_calls, wave_steps, wave_hits, wave_throws, wave_clears, wave_reservations,
    wave_expiries, wave_full_flattens, wave_kills, wave_negative, wave_long;
enum { WAVE_RING = 0x80070000, WAVE_EVENTS = 0x8006c000, WAVE_POOL = 0x8006f100 };
static ShipParticleStorage *wave_storage;
static uint32_t wave_index_of(const Section *section, const Section *ring, unsigned length)
{
    if (!section) return 0xffffffffu;
    assert(section >= ring && section < ring + length);
    return (uint32_t)(section - ring);
}
static void wave_particle(const ParticlePoolRecord *pool, const Section *ring, unsigned length)
{
    const ParticleRecord *r = &pool->body;
    const uint32_t section = wave_index_of(r->section, ring, length);
    const uint32_t words[] = {pool->slot_prefix, r->data0, r->data1, r->data2, r->position_pad,
        r->velocity_x | (uint32_t)r->velocity_y << 16, r->velocity_z | (uint32_t)r->velocity_pad << 16,
        r->acceleration_x | (uint32_t)r->acceleration_y << 16, r->acceleration_z, r->src_word & 0xffffffu, section,
        r->progress, r->progress_rate, r->kind,
        r->id | (uint32_t)r->kind_pad_0 << 8 | (uint32_t)r->kind_pad_1 << 16 | (uint32_t)r->kind_pad_2 << 24,
        r->stack_arg0, r->stack_arg1,
        r->active | (uint32_t)r->active_pad_0 << 8 | (uint32_t)r->active_pad_1 << 16 | (uint32_t)r->active_pad_2 << 24,
        r->rotation, r->spin, r->tail_pad_0, r->tail_pad_1, r->tail_pad_2};
    for (unsigned k = 0; k < sizeof words / sizeof *words; ++k) emit(words[k]);
}
static void wave_record(const CallbackRecord *record, const Section *ring, unsigned length, uint32_t retail_heading_tail)
{
    assert(record->callback == NULL && record->notify == NULL);
    const uint32_t words[] = {(uint16_t)record->active | (uint32_t)(uint16_t)record->floor_distance_or_wave_steps << 16,
        record->kind_data[0] | (uint32_t)record->kind_data[1] << 8 | (uint32_t)(uint16_t)record->scene_slot << 16,
        wave_index_of(record->section, ring, length), (uint32_t)record->dir[0], (uint32_t)record->dir[1],
        (uint32_t)record->dir[2], (uint32_t)record->dir[3], (uint32_t)record->vel_x,
        (uint32_t)record->vel_y, (uint32_t)record->vel_z,
        record->velocity_pad[0] | (uint32_t)record->velocity_pad[1] << 8 | (uint32_t)record->velocity_pad[2] << 16 |
            (uint32_t)record->velocity_pad[3] << 24,
        (uint32_t)record->x, (uint32_t)record->y, (uint32_t)record->z, (uint32_t)record->pos_pad,
        (uint32_t)record->launch_heading[0], (uint32_t)record->launch_heading[1], (uint32_t)record->launch_heading[2],
        retail_heading_tail, (uint16_t)record->angle_x | (uint32_t)(uint16_t)record->angle_y << 16,
        (uint16_t)record->angle_z | (uint32_t)record->target_ship << 16 | (uint32_t)record->ship_index << 24,
        record->kind};
    for (unsigned k = 0; k < sizeof words / sizeof *words; ++k) emit(words[k]);
}
static void wave_cases(void)
{
    static const int16_t lives[] = {-5,0,1,2,3,8,9,10,11,12,40,300,INT16_MAX,9};
    static const int16_t heights[] = {-1,0,0,1,4,7,8,8,9,0};
    static const int32_t speed_scales[] = {1,2,3,4,1,2,0x10001,-1};
    static const int8_t marks[] = {1,2,3,5,7,8,9,-1,-2,-128};
    static const unsigned lengths[] = {128,200,100,81,41,12,8,170};
    static const uint8_t types[] = {6,6,4,10,0,5,255,10};
    static const int16_t weapon_lives[] = {-1,0,1,2,100,1};
    static const int32_t energies[] = {0,10,0x4b,0x4c,80,99,100,101};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    static const uint32_t free_counts[] = {0,1,2,3,5,8,31,31};
    static const uint8_t increments[12] = {7,8,9,10,12,13,14,15,0,0,0,0};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    static ShipEventStorage events_before;
    static ParticlePoolRecord particles_before[32];
    static Section ring_before[200];
    if (!projectile_birds) assert((projectile_birds = calloc(1, sizeof *projectile_birds)));
    if (!wave_storage) assert((wave_storage = calloc(1, sizeof *wave_storage)));
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x4e, sizeof *game);
        const bool two = n & 1;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        for (unsigned p = 0; p < 32; ++p) {
            game->points[p].vx = (int32_t)(game_random() % 200000) - 100000;
            game->points[p].vy = n % 13 == 0 ? (int32_t)game_random() : (int32_t)(game_random() % 4000) - 2000;
            game->points[p].vz = (int32_t)(game_random() % 200000) - 100000;
        }
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            for (unsigned k = 0; k < 4; ++k) face->point[k] = (int16_t)(game_random() % 32);
            const int16_t *normal = normals[game_random() % 8];
            face->normal = (Normal){normal[0], normal[1], normal[2]};
            face->flags = (uint8_t)((face->flags & ~1u) | (game_random() % 3 == 0));
        }
        for (unsigned k = 0; k < 8; ++k) game->faces[k * 6 + game_random() % 3].flags |= 1;
        const unsigned length = lengths[game_random() % 8];
        Section *ring = game->wave_ring;
        bool open = false, negative = false;
        for (unsigned k = 0; k < length; ++k) {
            Section *s = &ring[k];
            s->visibility_stamp = game_random();
            s->branch = NULL; s->next = &ring[(k + 1) % length]; s->prev = &ring[(k + length - 1) % length];
            s->pos[0] = (int32_t)(k * 4000u) - 200000 + (int32_t)(game_random() % 1000) - 500;
            s->pos[1] = (int32_t)(game_random() % 2000) - 1000;
            s->pos[2] = (int32_t)(game_random() % 1000) - 500;
            s->objects = NULL; s->visibility_lists[0] = s->visibility_lists[1] = s->visibility_lists[2] = NULL;
            s->face = (int16_t)(k % 8 * 6);
            s->face_count = (int16_t)(1 + game_random() % 6);
            s->flags = (uint8_t)game_random();
            const uint32_t r = game_random();
            s->wave_mark = r % 4 ? 0 : marks[(r >> 2) % 10];
            if (n % 8 == 4 && length > 160 && k + 1 + n % 16 / 8 == length) s->wave_mark = 5;
            open |= s->wave_mark >= 0; negative |= s->wave_mark < 0;
        }
        if (!open) ring[0].wave_mark = 0;
        const unsigned branches = n % 3 ? 0 : 1 + game_random() % 3;
        for (unsigned b = 0; b < branches; ++b) {
            const unsigned from = game_random() % length;
            const unsigned to = game_random() % length;
            ring[from].branch = &ring[to];
        }
        game->circuit = (Circuit){32, 64, (int32_t)length, game->points, game->faces, ring, 0, 0, {0}};

        const unsigned wave_index = game_random() % 30;
        uint32_t retail_heading_tail[30];
        for (unsigned i = 0; i < 30; ++i) {
            CallbackRecord *w = &game->wave_weapons[i];
            w->callback = NULL; w->notify = NULL; w->section = NULL;
            w->floor_distance_or_wave_steps = (int16_t)game_random();
            w->kind_data[0] = (uint8_t)game_random(); w->kind_data[1] = (uint8_t)game_random();
            retail_heading_tail[i] = seed_heading_words(w, true);
            w->vel_x = (int32_t)game_random(); w->vel_y = (int32_t)game_random();
            w->vel_z = (int32_t)game_random(); w->pos_pad = (int32_t)game_random();
            w->angle_x = (int16_t)game_random(); w->angle_y = (int16_t)game_random();
            w->angle_z = (int16_t)game_random(); w->target_ship = (uint8_t)game_random();
            skip_retail_callback_draws();
            w->kind = types[game_random() % 8];
            w->active = weapon_lives[game_random() % 6];
            w->ship_index = (uint8_t)game_random();
            w->scene_slot = (int16_t)(game_random() % 92);
            w->x = (int32_t)game_random(); w->y = (int32_t)game_random(); w->z = (int32_t)game_random();
        }
        CallbackRecord *record = &game->wave_weapons[wave_index];
        const unsigned at = n % 8 == 4 && length > 160 ? length / 2 - 10 + game_random() % 20
                                                       : game_random() % length;
        record->section = &ring[at];
        record->x = ring[at].pos[0] + (int32_t)(game_random() % 1000) - 500;
        record->y = ring[at].pos[1] + (int32_t)(game_random() % 400) - 200;
        record->z = ring[at].pos[2] + (int32_t)(game_random() % 1000) - 500;
        record->active = lives[game_random() % 14];
        record->floor_distance_or_wave_steps = heights[game_random() % 10];
        record->ship_index = (uint8_t)(game_random() % 15);
        record->kind = n % 7 == 3 ? types[game_random() % 8] : 10;
        for (unsigned i = 0; i < 30; ++i) {
            CallbackRecord *w = &game->wave_weapons[i];
            if (i == wave_index) continue;
            if (n % 4 == 0 && w->kind == 10) w->kind = 0;
            const uint32_t r = game_random();
            w->section = r % 3 == 0 ? NULL : &ring[(at + length + (r >> 2) % 7 - 3) % length];
        }
        unsigned tens = 0;
        for (unsigned i = 0; i < 30; ++i) tens += game->wave_weapons[i].kind == 10;

        const int32_t speed_scale = speed_scales[game_random() % 8];
        const int32_t random_a = (int32_t)game_random();
        const int32_t random_b = (int32_t)game_random();
        uint32_t random = n % 17 == 0 ? 0 : game_random();
        const uint16_t count = (uint16_t)(n % 29 == 0 ? 0 : n % 13 == 0 ? 1 + game_random() % 14 : 15);
        const int32_t walk_mode = n % 11 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
        RaceFlags flags; memset(&flags, 0xc4, sizeof flags);
        flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        const int32_t challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
        const int32_t phase = (int32_t[]){1,6,7,8}[game_random() % 4];
        const int32_t target = (int32_t)(game_random() % 16) - 1;
        const int8_t control = (int8_t)(game_random() % 8);
        const uint8_t speed_flag = (uint8_t[]){0,1,0x80,0}[game_random() % 4];
        uint8_t distance = (uint8_t)game_random();
        uint8_t reservation = (uint8_t)game_random();
        ShipEventStorage *events = &game->wave_events;
        for (unsigned b = 0; b < sizeof *events; ++b) ((uint8_t *)events)[b] = (uint8_t)game_random();
        events->index = n % 23 == 0 ? game_random() : n % 9 == 0 ? 200 + game_random() % 56 : game_random() % 256;
        events->mask = 255;
        memset(game->wave_particles, 0, sizeof game->wave_particles);
        for (unsigned i = 0; i < 32; ++i) {
            game->wave_particles[i].slot_prefix = 0x7700 + i;
            game->wave_particles[i].body.data0 = 0x5500 + i;
        }
        uint32_t free_count = free_counts[game_random() % 8];
        uint32_t free_list[31];
        for (unsigned i = 0; i < 31; ++i) free_list[i] = game_random() % 32;

        int32_t fractions[15], levels[15], wrecks[15], timers5[15], timers11[15], last[15];
        uint32_t scores[15]; uint8_t tallies[0x24], league[0xac];
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            uint32_t bits = game_random();
            r->control_type = (uint8_t)(bits % 3 == 2 ? 0x41 : bits % 3);
            r->participant_enabled = (uint8_t)(bits >> 4 & 1 ? 1 : bits >> 5 & 3);
            r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
            r->ship_index = (uint8_t)(game_random() % 15);
            r->f34c = game_random(); r->f39c = damage_other;
            r->feedback.enabled = (int32_t)(game_random() & 1);
            r->feedback.request_value = (int32_t)game_random();
            r->feedback.request_priority = (int32_t)game_random();
            r->feedback.effect_value = (int32_t)(game_random() % 0x20000);
            r->feedback.effect_priority = (int32_t)(game_random() % 4) - 1;
            r->feedback.effect_payload = (int32_t)game_random();
            Ship *s = &game->ships[i];
            s->pos.vx = (int32_t)(game_random() % 400000) - 200000;
            s->pos.vy = (int32_t)(game_random() % 4000) - 2000;
            s->pos.vz = (int32_t)(game_random() % 4000) - 2000;
            s->pos.pad = (int32_t)game_random();
            s->vel.vx = (int32_t)game_random(); s->vel.vy = (int32_t)game_random();
            s->vel.vz = (int32_t)game_random(); s->vel.pad = (int32_t)game_random();
            for (unsigned a = 0; a < 3; ++a) {
                s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
                s->up_axis[a] = (int32_t)(game_random() % 16384) - 8192;
                s->rate[a] = (int16_t)game_random();
                s->angle[a] = (int16_t)game_random();
            }
            const uint32_t place = game_random();
            s->section = place % 4 ? &ring[(at + length + (place >> 2) % 9 - 4) % length] : &ring[(place >> 2) % length];
            s->speed = (uint16_t)game_random(); s->yaw_bias = (int16_t)game_random();
            s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
            s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
            s->cls = (uint8_t)(game_random() % 8);
            s->flags = game_random() & ~0x4000u;
            if (game_random() % 4 == 0) s->flags |= 0x4000;
            s->flags_ec = game_random() & ~(0x8000u | 0x10000u | 0x20000u);
            if (game_random() % 6 == 0) s->flags_ec |= 0x8000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x10000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x20000;
            bits = game_random();
            const int32_t level = energies[bits % 8];
            fractions[i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
            levels[i] = energies[game_random() % 8]; wrecks[i] = wreck_values[game_random() % 8];
            timers5[i] = (int32_t)game_random(); timers11[i] = (int32_t)game_random();
            last[i] = (int32_t)(game_random() % 120);
            scores[i] = game_random();
        }
        for (unsigned b = 0; b < sizeof tallies; ++b) tallies[b] = (uint8_t)game_random();
        for (unsigned b = 0; b < sizeof league; ++b) league[b] = (uint8_t)game_random();
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
            game->entries[i].node = &game->nodes[i];
        }
        const int32_t bird_count = (int32_t)(n % 6 == 0 ? 0 : 1 + game_random() % 4);
        const int32_t gulls = (int32_t[]){0,1,-1,3}[game_random() % 4];
        const int32_t bbirds = (int32_t[]){0,2,-1,0}[game_random() % 4];
        for (unsigned i = 0; i < 4; ++i) {
            BirdEntry *c = &game->birds[i];
            c->active = (uint8_t)game_random(); c->orbit_phase_or_timer = (int16_t)game_random();
            c->species = (uint8_t)(game_random() % 3);
            c->bird_id = (uint8_t)(game_random() % 4);
            c->group_id = (int16_t)(game_random() % 4 ? -1 : (int32_t)(game_random() % 4));
            c->placement_mode = (uint8_t)(game_random() % 4 ? 1 : game_random());
            c->shown = (uint8_t)(game_random() % 4 ? 1 + game_random() % 255 : 0);
            c->section = &ring[(at + length + game_random() % 5 - 2) % length];
            c->face = NULL; c->retail_frame_callback = c->retail_regroup_callback = c->wing_frames = NULL;
            ShipBirdRecord *r = &game->bird_records[i];
            r->model = NULL;
            r->mode = (uint8_t)(game_random() % 3 ? 4 + game_random() % 2 : game_random() % 4);
            c->state = (uint8_t *)r;
        }

        geometry_begin(); emit(31); emit(n);
        CallbackRecord weapons_before[30]; memcpy(weapons_before, game->wave_weapons, sizeof weapons_before);
        Ship before[15]; Racer racers_before[15]; SceneNodeEntry entries_before[92]; BirdEntry birds_before[4];
        ShipBirdRecord bird_records_before[4]; TrackFace faces_before[64];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(entries_before, game->entries, sizeof entries_before);
        memcpy(birds_before, game->birds, sizeof birds_before);
        memcpy(bird_records_before, game->bird_records, sizeof bird_records_before);
        memcpy(faces_before, game->faces, sizeof faces_before);
        memcpy(ring_before, ring, length * sizeof *ring);
        memcpy(&events_before, events, sizeof events_before);
        memcpy(particles_before, game->wave_particles, sizeof particles_before);
        uint32_t scores_before[15]; memcpy(scores_before, scores, sizeof scores_before);
        const unsigned steps = (uint8_t)(distance + increments[control + (speed_flag ? 4 : 0)] * (uint32_t)speed_scale) >> 4;
        const int16_t decremented = (int16_t)(uint16_t)((uint32_t)record->active - (uint32_t)speed_scale);
        const ShipDamage damage = {game->racers, game->ships, count, walk_mode, &flags, challenge, phase,
                                   target, control, fractions, levels, wrecks, timers5, timers11, last,
                                   damage_chase, sound, spatial, 0, 0};
        *projectile_birds = (ShipBirds){.entries = game->birds, .count = bird_count, .circuit = &game->circuit,
                                          .random = &random, .gte = geometry_gte, .walk_mode = walk_mode,
                                          .gull_count = gulls, .bbird_count = bbirds};
        wave_storage->records = game->wave_particles; wave_storage->free_count = free_count;
        memcpy(wave_storage->free_indices, free_list, sizeof free_list);
        const ShipTrackWave wave = {&damage, scores, tallies, league, &game->circuit, projectile_birds,
                                    wave_storage, events, &random, random_a, random_b,
                                    &input->cameras[input->geometry.selected[0]],
                                    two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                    game->wave_weapons, game->entries, &reservation, &distance, speed_flag,
                                    speed_scale};
        ship_track_wave_update(record, &(ShipWeapons){.wave = &wave});
        free_count = wave_storage->free_count;
        memcpy(free_list, wave_storage->free_indices, sizeof free_list);
        for (unsigned k = 0; k < length; ++k) {
            Section a = ring[k];
            a.wave_mark = ring_before[k].wave_mark;
            assert(!memcmp(&a, &ring_before[k], sizeof a));
        }
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        emit(distance); emit(reservation); emit(random); emit(events->index); emit(free_count);
        for (unsigned i = 0; i < 31; ++i) emit(free_list[i]);
        const uint32_t written = 8 * steps;
        assert(events->index == (written ? (events_before.index + written) & 255 : events_before.index));
        for (unsigned i = 0; i < 256; ++i) {
            if (((uint32_t)i - events_before.index - 1u) % 256u >= written) {
                assert(!memcmp(&events->records[i], &events_before.records[i], sizeof events->records[i]));
                continue;
            }
            uint8_t bytes[sizeof(EventRec48)]; memcpy(bytes, &events->records[i], sizeof bytes);
            bytes[offsetof(EventRec48, src_word) + 3] = 0;
            for (unsigned b = 0; b < sizeof bytes; b += 4)
                emit(bytes[b] | (uint32_t)bytes[b + 1] << 8 | (uint32_t)bytes[b + 2] << 16 | (uint32_t)bytes[b + 3] << 24);
        }
        for (unsigned i = 0; i < 32; ++i) wave_particle(&game->wave_particles[i], ring, length);
        for (unsigned i = 0; i < 30; ++i) wave_record(&game->wave_weapons[i], ring, length, retail_heading_tail[i]);
        for (unsigned k = 0; k < length; k += 4) {
            uint32_t word = 0;
            for (unsigned b = 0; b < 4 && k + b < length; ++b) word |= (uint32_t)(uint8_t)ring[k + b].wave_mark << (8 * b);
            emit(word);
        }
        for (unsigned p = 0; p < 32; ++p) {
            emit((uint32_t)game->points[p].vx); emit((uint32_t)game->points[p].vy); emit((uint32_t)game->points[p].vz);
        }
        const int32_t *arrays_after[] = {fractions, levels, wrecks, timers5, timers11, last};
        for (unsigned k = 0; k < 6; ++k)
            for (unsigned i = 0; i < 15; ++i) emit((uint32_t)arrays_after[k][i]);
        for (unsigned i = 0; i < 15; ++i) emit(scores[i]);
        for (unsigned b = 0; b < sizeof tallies; b += 4)
            emit(tallies[b] | (uint32_t)tallies[b + 1] << 8 | (uint32_t)tallies[b + 2] << 16 | (uint32_t)tallies[b + 3] << 24);
        for (unsigned b = 0; b < sizeof league; b += 4)
            emit(league[b] | (uint32_t)league[b + 1] << 8 | (uint32_t)league[b + 2] << 16 | (uint32_t)league[b + 3] << 24);
        for (unsigned j = 0; j < 15; ++j) {
            Ship sa = game->ships[j], sb = before[j];
            const uint32_t ship_words[] = {(uint32_t)sa.vel.vx, (uint32_t)sa.vel.vy, (uint32_t)sa.vel.vz,
                sa.speed | (uint32_t)(uint16_t)sa.thrust_scalar << 16, sa.flags, sa.flags_ec,
                (uint16_t)sa.angle[0] | (uint32_t)(uint16_t)sa.angle[2] << 16,
                (uint16_t)sa.rate[0] | (uint32_t)(uint16_t)sa.rate[2] << 16};
            for (unsigned k = 0; k < 8; ++k) emit(ship_words[k]);
            wave_hits += sa.speed != sb.speed;
            wave_throws += sa.rate[0] != sb.rate[0] || sa.angle[2] != sb.angle[2];
            sa.vel = sb.vel; sa.speed = sb.speed; sa.thrust_scalar = sb.thrust_scalar;
            sa.flags = sb.flags; sa.flags_ec = sb.flags_ec;
            sa.angle[0] = sb.angle[0]; sa.angle[2] = sb.angle[2]; sa.rate[0] = sb.rate[0]; sa.rate[2] = sb.rate[2];
            assert(!memcmp(&sa, &sb, sizeof sa));
            Racer ra = game->racers[j], rb = racers_before[j];
            const ShipRacerFeedback *f = &ra.feedback;
            const int32_t lanes[] = {f->enabled, f->request_value, f->request_priority,
                                     f->effect_value, f->effect_priority, f->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            assert(ra.f39c == damage_chase || ra.f39c == damage_other);
            emit(ra.f34c); emit(ra.f39c == damage_chase);
            ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        for (unsigned i = 0; i < 92; ++i) {
            assert(game->entries[i].node == entries_before[i].node &&
                   game->entries[i].unknown_06 == entries_before[i].unknown_06);
            emit(game->entries[i].reserved);
        }
        for (unsigned i = 0; i < 4; ++i) {
            BirdEntry a = game->birds[i], b = birds_before[i];
            emit(a.active | (uint32_t)a.shown << 8 | (uint32_t)(uint16_t)a.orbit_phase_or_timer << 16);
            emit(game->bird_records[i].mode);
            a.active = b.active; a.shown = b.shown; a.orbit_phase_or_timer = b.orbit_phase_or_timer;
            assert(!memcmp(&a, &b, sizeof a));
            ShipBirdRecord ca = game->bird_records[i];
            ca.mode = bird_records_before[i].mode;
            assert(!memcmp(&ca, &bird_records_before[i], sizeof ca));
        }
        for (unsigned i = 0; i < 30; ++i) {
            const CallbackRecord *w = &game->wave_weapons[i], *b = &weapons_before[i];
            wave_clears += b->kind == 6 && b->active > 0 && w->active == -1;
            wave_reservations += b->kind == 4 && b->active > 0 && w->active == -1;
        }
        wave_steps += steps;
        wave_expiries += steps && decremented <= 0;
        wave_full_flattens += steps && decremented <= 0 && tens == 1;
        wave_kills += memcmp(scores, scores_before, sizeof scores) != 0;
        wave_negative += steps && negative;
        wave_long += steps && length > 80;
        geometry_snapshot(); ++wave_calls;
    }
}
/* Untargeted missile 80158fa4, appended after the track wave, then the
 * targeted missile 8015a45c (targeted, with its own draws only): the wave ring,
 * faces and points; kind 1 holds the missile still beside one ship at
 * quartered distance 198..201 (half with the first wall point at the missile
 * offset by -1..1 per axis), kind 2 beside a type-6 mine at 118..121 on a ring
 * of flag-2 sections, kind 3 among near ships; the rest move with random
 * heights, lives, reflect tunings and speed scales, a quarter starting six
 * sections behind so only the wide walk reaches the missile. Targeted runs
 * add targets -1, the owner or any ship (kind 1 at eighth-scale distance
 * 98..101 with speed_scale 0 over a flat world of up normals 5000 below),
 * kind 3 over the same world 1999..2001 below with the target dead ahead on
 * z and angles at the +-0x800 turn folds; a quarter of moving cases put the
 * target within 400), thrust controls 0..3, speed flags, physics shifts past
 * 31, reflect life 12 and lives around both trail thresholds. The pulse list, debris
 * ring (801e1b10, masks 127/15/0/31), event ring, kill credit, sounds and
 * birds are captured; sections, faces and points must survive. */
static unsigned missile_calls[2], missile_reflects[2], missile_hits[2], missile_shielded[2],
    missile_zero_hits[2], missile_walls[2], missile_trails[2], missile_mine_hits[2], missile_kills[2],
    missile_heights[2], missile_fallbacks, missile_double_trails;
enum { MISSILE_DEBRIS = 0x80074000 };
static void missile_cases(bool targeted)
{
    static const int16_t lives[] = {-5,0,1,2,149,150,151,300,INT16_MAX,INT16_MIN};
    static const int16_t target_lives[] = {141,142,143,117,118,119,-9,-8,1,INT16_MAX,INT16_MIN,150};
    static const int32_t physics_shifts[] = {6,8,4,0,10,26,27,-7};
    static const int16_t heights[] = {-1,-1,0,1,200,-200,700,INT16_MAX,INT16_MIN,-2};
    static const int32_t speed_scales[] = {1,2,3,4,1,2,0x10001,-1};
    static const int32_t reflect_lives[] = {30,30,0,-1,INT32_MAX,13107};
    static const unsigned lengths[] = {128,64,100,81,41,12,8,170};
    static const uint8_t types[] = {6,6,6,4,0,5,255,7};
    static const int16_t weapon_lives[] = {-1,0,1,2,100,1};
    static const int32_t energies[] = {0,10,0x4b,0x4c,80,99,100,101};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    static const int32_t masks[] = {127,15,0,31};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    static const uint8_t layouts[5][4] = {{7,1,3,0},{5,1,3,0},{2,7,0,0},{9,1,0,0},{0,0,0,0}};
    static const int16_t layout_counts[5] = {3,3,2,2,0};
    static const uint8_t sizes[10] = {0, 12, 24, 12, 24, 20, 28, 24, 36, 0};
    static ShipEventStorage events_before;
    static Section ring_before[200];
    static DebrisRecord debris_before[128];
    if (!projectile_birds) assert((projectile_birds = calloc(1, sizeof *projectile_birds)));
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x4d, sizeof *game);
        const bool two = n & 1;
        const unsigned kind = n % 8;
        const bool still = kind >= 1 && kind <= 3;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        for (unsigned p = 0; p < 32; ++p) {
            game->points[p].vx = (int32_t)(game_random() % 200000) - 100000;
            game->points[p].vy = n % 13 == 0 ? (int32_t)game_random() : (int32_t)(game_random() % 4000) - 2000;
            game->points[p].vz = (int32_t)(game_random() % 200000) - 100000;
        }
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            for (unsigned k = 0; k < 4; ++k) face->point[k] = (int16_t)(game_random() % 32);
            const int16_t *normal = normals[game_random() % 8];
            face->normal = (Normal){normal[0], normal[1], normal[2]};
            face->flags = (uint8_t)((face->flags & ~1u) | (game_random() % 3 == 0));
        }
        for (unsigned k = 0; k < 8; ++k) game->faces[k * 6 + game_random() % 3].flags |= 1;
        const unsigned length = lengths[game_random() % 8];
        Section *ring = game->wave_ring;
        for (unsigned k = 0; k < length; ++k) {
            Section *s = &ring[k];
            s->visibility_stamp = game_random();
            s->branch = NULL; s->next = &ring[(k + 1) % length]; s->prev = &ring[(k + length - 1) % length];
            s->pos[0] = (int32_t)(k * 4000u) - 200000 + (int32_t)(game_random() % 1000) - 500;
            s->pos[1] = (int32_t)(game_random() % 2000) - 1000;
            s->pos[2] = (int32_t)(game_random() % 1000) - 500;
            s->objects = NULL; s->visibility_lists[0] = s->visibility_lists[1] = s->visibility_lists[2] = NULL;
            s->face = (int16_t)(k % 8 * 6);
            s->face_count = (int16_t)(1 + game_random() % 6);
            s->flags = (uint8_t)game_random();
            if (kind == 2) s->flags |= 2;
            s->wave_mark = (int8_t)game_random();
        }
        const unsigned branches = n % 3 ? 0 : 1 + game_random() % 3;
        for (unsigned b = 0; b < branches; ++b) {
            const unsigned from = game_random() % length;
            const unsigned to = game_random() % length;
            ring[from].branch = &ring[to];
        }
        game->circuit = (Circuit){32, 64, (int32_t)length, game->points, game->faces, ring, 0, 0, {0}};

        const unsigned missile_index = game_random() % 30;
        uint32_t retail_heading_tail[30];
        for (unsigned i = 0; i < 30; ++i) {
            CallbackRecord *w = &game->wave_weapons[i];
            w->callback = NULL; w->notify = NULL; w->section = NULL;
            w->floor_distance_or_wave_steps = (int16_t)game_random();
            w->kind_data[0] = (uint8_t)game_random(); w->kind_data[1] = (uint8_t)game_random();
            retail_heading_tail[i] = seed_heading_words(w, true);
            w->vel_x = (int32_t)game_random(); w->vel_y = (int32_t)game_random();
            w->vel_z = (int32_t)game_random(); w->pos_pad = (int32_t)game_random();
            w->angle_x = (int16_t)game_random(); w->angle_y = (int16_t)game_random();
            w->angle_z = (int16_t)game_random(); w->target_ship = (uint8_t)game_random();
            skip_retail_callback_draws();
            w->kind = types[game_random() % 8];
            w->active = weapon_lives[game_random() % 6];
            w->ship_index = (uint8_t)game_random();
            w->scene_slot = (int16_t)(game_random() % 92);
            w->x = (int32_t)game_random(); w->y = (int32_t)game_random(); w->z = (int32_t)game_random();
        }
        CallbackRecord *record = &game->wave_weapons[missile_index];
        const unsigned at = game_random() % length;
        record->section = &ring[at];
        record->x = ring[at].pos[0] + (int32_t)(game_random() % 1000) - 500;
        record->y = ring[at].pos[1] + (int32_t)(game_random() % 400) - 200;
        record->z = ring[at].pos[2] + (int32_t)(game_random() % 1000) - 500;
        record->active = targeted ? target_lives[game_random() % 12] : lives[game_random() % 10];
        record->floor_distance_or_wave_steps = still ? -1 : heights[game_random() % 10];
        record->ship_index = (uint8_t)(game_random() % 15);
        record->kind = (uint8_t)(n % 5 == 0 ? types[game_random() % 8] : 9);
        const int16_t slot = (int16_t)(n % 5 ? 2 + game_random() % 15 : game_random() % 92);
        record->scene_slot = slot;
        if (still) {
            for (unsigned k = 0; k < 3; ++k) record->dir[k] = 0;
            record->vel_x = record->vel_y = record->vel_z = 0;
        } else {
            const int32_t spread = n % 3 ? 64 : 4096;
            for (unsigned k = 0; k < 3; ++k)
                record->dir[k] = (int32_t)(game_random() % (uint32_t)(2 * spread + 1)) - spread;
            record->vel_x = (int32_t)(game_random() % 4001) - 2000;
            record->vel_y = (int32_t)(game_random() % 4001) - 2000;
            record->vel_z = (int32_t)(game_random() % 4001) - 2000;
        }
        const VECTOR origin = {record->x, record->y, record->z, 0};
        if (targeted && still) {
            for (unsigned k = 0; k < 64; ++k) game->faces[k].normal = (Normal){0, 4096, 0};
            for (unsigned p = 0; p < 32; ++p)
                game->points[p].vy = origin.vy - (kind == 3 ? 1999 + (int32_t)(n >> 3) % 3 : 5000);
        }
        if (!still && n % 4 == 0) record->section = &ring[(at + 2 * length - 6) % length];
        if (kind == 1 && n % 16 == 1) {
            TrackFace *wall = &game->faces[ring[at].face];
            const int32_t d = (int32_t)(n >> 4) % 3 - 1;
            wall->flags &= (uint8_t)~1u;
            game->points[wall->point[0]] = (TrackPoint){origin.vx + d, origin.vy + d, origin.vz + d};
        }
        const unsigned mine_index = (missile_index + 1 + game_random() % 29) % 30;
        for (unsigned i = 0; i < 30; ++i) {
            CallbackRecord *w = &game->wave_weapons[i];
            if (i == missile_index) continue;
            const uint32_t r = game_random();
            w->section = r % 3 == 0 ? NULL : &ring[(at + length + (r >> 2) % 7 - 3) % length];
            if (kind == 2 && i == mine_index) {
                const uint32_t m = game_random();
                const int32_t offset = (118 + (int32_t)(m % 4)) * 4 + (int32_t)(m >> 2 & 3);
                int32_t *axis[3] = {&w->x, &w->y, &w->z};
                w->x = origin.vx; w->y = origin.vy; w->z = origin.vz;
                *axis[(m >> 4) % 3] += m >> 6 & 1 ? -offset : offset;
                w->kind = 6; w->active = (int16_t)(1 + m % 100);
            } else if (r >> 8 & 3) {
                continue;
            } else {
                w->x = origin.vx + (int32_t)(game_random() % 4001) - 2000;
                w->y = origin.vy + (int32_t)(game_random() % 4001) - 2000;
                w->z = origin.vz + (int32_t)(game_random() % 4001) - 2000;
            }
        }
        const int32_t drawn_scale = speed_scales[game_random() % 8];
        const int32_t speed_scale = targeted && still ? 0 : drawn_scale;
        const int32_t reflect_life = reflect_lives[game_random() % 6];
        const uint8_t speed_flag = targeted ? (uint8_t[]){0, 1, 0x80}[game_random() % 3] : 0;
        const int32_t physics_shift = targeted ? physics_shifts[game_random() % 8] : 0;
        const int32_t target_reflect = targeted ? reflect_lives[game_random() % 6] : 0;
        const int32_t random_a = (int32_t)game_random();
        const int32_t random_b = (int32_t)game_random();
        uint32_t random = n % 17 == 0 ? 0 : game_random();
        const uint16_t count = (uint16_t)(n % 29 == 0 ? 0 : n % 13 == 0 ? 1 + game_random() % 14 : 15);
        const int32_t walk_mode = n % 11 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
        RaceFlags flags; memset(&flags, 0xc4, sizeof flags);
        flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        const int32_t challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
        const int32_t phase = (int32_t[]){1,6,7,8}[game_random() % 4];
        const int32_t target = (int32_t)(game_random() % 16) - 1;
        const int8_t control = (int8_t)(game_random() % (targeted ? 4 : 8));
        ShipEventStorage *events = &game->wave_events;
        for (unsigned b = 0; b < sizeof *events; ++b) ((uint8_t *)events)[b] = (uint8_t)game_random();
        events->index = n % 23 == 0 ? game_random() : n % 9 == 0 ? 250 + game_random() % 6 : game_random() % 256;
        events->mask = 255;
        for (unsigned b = 0; b < sizeof game->missile_debris; ++b) ((uint8_t *)game->missile_debris)[b] = (uint8_t)game_random();
        DebrisRing debris = {.mask = masks[game_random() % 4], .records = game->missile_debris};
        debris.index = n % 19 == 0 ? (int32_t)game_random() : (int32_t)(game_random() % 128);
        (void)game_random(); /* Retired retail +0x08's draw keeps the sequence. */

        int32_t fractions[15], levels[15], wrecks[15], timers5[15], timers11[15], last[15];
        uint32_t scores[15]; uint8_t tallies[0x24], league[0xac];
        const unsigned boundary_ship = (record->ship_index + 1 + game_random() % 14) % 15;
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            uint32_t bits = game_random();
            r->control_type = (uint8_t)(bits % 3 == 2 ? 0x41 : bits % 3);
            r->participant_enabled = (uint8_t)(bits >> 4 & 1 ? 1 : bits >> 5 & 3);
            r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
            r->ship_index = (uint8_t)(game_random() % 15);
            r->f34c = game_random(); r->f39c = damage_other;
            r->feedback.enabled = (int32_t)(game_random() & 1);
            r->feedback.request_value = (int32_t)game_random();
            r->feedback.request_priority = (int32_t)game_random();
            r->feedback.effect_value = (int32_t)(game_random() % 0x20000);
            r->feedback.effect_priority = (int32_t)(game_random() % 4) - 1;
            r->feedback.effect_payload = (int32_t)game_random();
            Ship *s = &game->ships[i];
            const uint32_t place = game_random();
            if (kind == 1 && i == boundary_ship) {
                const int32_t offset = targeted ? (98 + (int32_t)(place % 4)) * 8 + (int32_t)(place >> 2 & 7)
                                                : (198 + (int32_t)(place % 4)) * 4 + (int32_t)(place >> 2 & 3);
                int32_t *axis[3] = {&s->pos.vx, &s->pos.vy, &s->pos.vz};
                s->pos.vx = origin.vx; s->pos.vy = origin.vy; s->pos.vz = origin.vz;
                *axis[(place >> 4) % 3] += place >> 6 & 1 ? -offset : offset;
            } else if (kind == 1 || kind == 2) {
                s->pos.vx = origin.vx + 100000 + (int32_t)(game_random() % 100000);
                s->pos.vy = (int32_t)(game_random() % 4000) - 2000;
                s->pos.vz = (int32_t)(game_random() % 4000) - 2000;
            } else if (kind == 3 || place % 4 == 0) {
                s->pos.vx = origin.vx + (int32_t)(game_random() % 2401) - 1200;
                s->pos.vy = origin.vy + (int32_t)(game_random() % 2401) - 1200;
                s->pos.vz = origin.vz + (int32_t)(game_random() % 2401) - 1200;
            } else {
                s->pos.vx = (int32_t)(game_random() % 400000) - 200000;
                s->pos.vy = (int32_t)(game_random() % 4000) - 2000;
                s->pos.vz = (int32_t)(game_random() % 4000) - 2000;
            }
            s->pos.pad = (int32_t)game_random();
            s->vel.vx = (int32_t)game_random(); s->vel.vy = (int32_t)game_random();
            s->vel.vz = (int32_t)game_random(); s->vel.pad = (int32_t)game_random();
            for (unsigned a = 0; a < 3; ++a) {
                s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
                s->up_axis[a] = (int32_t)(game_random() % 16384) - 8192;
                s->rate[a] = (int16_t)game_random();
                s->angle[a] = (int16_t)game_random();
            }
            s->section = &ring[(at + length + game_random() % 9 - 4) % length];
            s->speed = (uint16_t)game_random(); s->yaw_bias = (int16_t)game_random();
            s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
            s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
            s->cls = (uint8_t)(game_random() % 8);
            s->flags = game_random() & ~0x4000u;
            if (game_random() % 4 == 0) s->flags |= 0x4000;
            s->flags_ec = game_random() & ~(0x8000u | 0x10000u | 0x20000u);
            if (game_random() % 6 == 0 && !(kind == 1 && i == boundary_ship)) s->flags_ec |= 0x8000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x10000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x20000;
            bits = game_random();
            const int32_t level = energies[bits % 8];
            fractions[i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
            levels[i] = energies[game_random() % 8]; wrecks[i] = wreck_values[game_random() % 8];
            timers5[i] = (int32_t)game_random(); timers11[i] = (int32_t)game_random();
            last[i] = (int32_t)(game_random() % 120);
            scores[i] = game_random();
        }
        if (targeted) {
            const uint32_t pick = game_random();
            const int32_t target = kind == 1 ? (int32_t)boundary_ship
                                 : kind == 2 ? (int32_t)((record->ship_index + 1 + pick % 14) % 15)
                                 : pick % 8 == 0 ? -1 : pick % 8 == 1 ? (int32_t)record->ship_index
                                 : (int32_t)((pick >> 3) % 15);
            record->target_ship = (uint8_t)target;
            if (target >= 0 && kind == 3) {
                Ship *aim = &game->ships[target];
                const uint32_t r = game_random();
                aim->pos.vx = record->x + (int32_t)(r % 8);
                aim->pos.vy = record->y + (int32_t)(r >> 3 & 7);
                aim->pos.vz = record->z + (r >> 6 & 1 ? -1 : 1) * (600 + (int32_t)((r >> 7) % 600));
                record->angle_x = (int16_t[]){-2048, 2048, 0, -4096}[r >> 20 & 3];
                record->angle_y = (int16_t[]){-2048, 2048, 0, 1}[r >> 22 & 3];
            } else if (target >= 0 && !still && pick % 4 == 2) {
                Ship *aim = &game->ships[target];
                aim->pos.vx = record->x + (int32_t)(game_random() % 801) - 400;
                aim->pos.vy = record->y + (int32_t)(game_random() % 801) - 400;
                aim->pos.vz = record->z + (int32_t)(game_random() % 801) - 400;
            }
        }
        for (unsigned b = 0; b < sizeof tallies; ++b) tallies[b] = (uint8_t)game_random();
        for (unsigned b = 0; b < sizeof league; ++b) league[b] = (uint8_t)game_random();
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
            game->entries[i].node = &game->nodes[i];
        }
        const unsigned layout = game_random() % 5;
        VariableRecordList *list = &game->nodes[slot].list;
        list->vertex_count = (uint8_t)game_random(); list->count = layout_counts[layout];
        list->table = game->pulse_table; list->records = (VariableRecord *)game->pulse_records;
        for (unsigned b = 0; b < sizeof game->pulse_records; ++b) game->pulse_records[b] = (uint8_t)game_random();
        for (unsigned k = 0, offset = 0; k < (unsigned)layout_counts[layout]; ++k) {
            game->pulse_records[offset] = layouts[layout][k];
            offset += sizes[layouts[layout][k]];
        }
        const int32_t bird_count = (int32_t)(n % 6 == 0 ? 0 : 1 + game_random() % 4);
        const int32_t gulls = (int32_t[]){0,1,-1,3}[game_random() % 4];
        const int32_t bbirds = (int32_t[]){0,2,-1,0}[game_random() % 4];
        for (unsigned i = 0; i < 4; ++i) {
            BirdEntry *c = &game->birds[i];
            c->active = (uint8_t)game_random(); c->orbit_phase_or_timer = (int16_t)game_random();
            c->species = (uint8_t)(game_random() % 3);
            c->bird_id = (uint8_t)(game_random() % 4);
            c->group_id = (int16_t)(game_random() % 4 ? -1 : (int32_t)(game_random() % 4));
            c->placement_mode = (uint8_t)(game_random() % 4 ? 1 : game_random());
            c->shown = (uint8_t)(game_random() % 4 ? 1 + game_random() % 255 : 0);
            c->section = &ring[(at + length + game_random() % 5 - 2) % length];
            c->face = NULL; c->retail_frame_callback = c->retail_regroup_callback = c->wing_frames = NULL;
            ShipBirdRecord *r = &game->bird_records[i];
            r->model = NULL;
            r->mode = (uint8_t)(game_random() % 3 ? 4 + game_random() % 2 : game_random() % 4);
            c->state = (uint8_t *)r;
        }

        geometry_begin(); emit(32); emit(n);
        CallbackRecord weapons_before[30]; memcpy(weapons_before, game->wave_weapons, sizeof weapons_before);
        Ship before[15]; Racer racers_before[15]; SceneNodeEntry entries_before[92]; BirdEntry birds_before[4];
        ShipBirdRecord bird_records_before[4]; TrackFace faces_before[64]; TrackPoint points_before[32];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(entries_before, game->entries, sizeof entries_before);
        memcpy(birds_before, game->birds, sizeof birds_before);
        memcpy(bird_records_before, game->bird_records, sizeof bird_records_before);
        memcpy(faces_before, game->faces, sizeof faces_before);
        memcpy(points_before, game->points, sizeof points_before);
        memcpy(ring_before, ring, length * sizeof *ring);
        memcpy(&events_before, events, sizeof events_before);
        memcpy(debris_before, game->missile_debris, sizeof debris_before);
        const ObjectHeader node_before = game->nodes[slot];
        uint32_t scores_before[15]; memcpy(scores_before, scores, sizeof scores_before);
        const int32_t debris_index_before = debris.index;
        const ShipDamage damage = {game->racers, game->ships, count, walk_mode, &flags, challenge, phase,
                                   target, control, fractions, levels, wrecks, timers5, timers11, last,
                                   damage_chase, sound, spatial, 0, 0};
        *projectile_birds = (ShipBirds){.entries = game->birds, .count = bird_count, .circuit = &game->circuit,
                                          .random = &random, .gte = geometry_gte, .walk_mode = walk_mode,
                                          .gull_count = gulls, .bbird_count = bbirds};
        const ShipMissile missile = {&damage, scores, tallies, league, &game->circuit, projectile_birds,
                                     &debris, &random, events, geometry_gte,
                                     &input->cameras[input->geometry.selected[0]],
                                     two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                     random_a, random_b, physics_shift};
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = INT32_MIN + (int32_t)k;
        durations[11] = reflect_life; durations[12] = target_reflect;
        const ShipWeapons weapons = {.records = game->wave_weapons, .entries = game->entries,
                                     .speed_scale = speed_scale, .durations = durations,
                                     .speed_flag = speed_flag, .missile = &missile};
        if (targeted)
            ship_targeted_missile_update(record, &weapons);
        else
            ship_missile_update(record, &weapons);
        assert(!memcmp(ring, ring_before, length * sizeof *ring));
        assert(debris.records == game->missile_debris);
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        assert(game->nodes[slot].list.table == node_before.list.table &&
               game->nodes[slot].list.records == node_before.list.records);
        emit(random); emit(events->index); emit((uint32_t)debris.index);
        const uint32_t first_event = (events_before.index + 1) & 255, second_event = (first_event + 1) & 255;
        const unsigned spawned = events->index == events_before.index ? 0 : events->index == first_event ? 1 : 2;
        assert(spawned < 2 || (targeted && events->index == second_event));
        for (unsigned i = 0; i < 256; ++i) {
            if (!((spawned >= 1 && i == first_event) || (spawned == 2 && i == second_event))) {
                assert(!memcmp(&events->records[i], &events_before.records[i], sizeof events->records[i]));
                continue;
            }
            uint8_t bytes[sizeof(EventRec48)]; memcpy(bytes, &events->records[i], sizeof bytes);
            bytes[offsetof(EventRec48, src_word) + 3] = 0;
            for (unsigned b = 0; b < sizeof bytes; b += 4)
                emit(bytes[b] | (uint32_t)bytes[b + 1] << 8 | (uint32_t)bytes[b + 2] << 16 | (uint32_t)bytes[b + 3] << 24);
        }
        for (unsigned i = 0; i < 128; ++i) {
            if (i > (uint32_t)debris.mask) {
                assert(!memcmp(&game->missile_debris[i], &debris_before[i], sizeof debris_before[i]));
                continue;
            }
            uint32_t words[12]; memcpy(words, &game->missile_debris[i], sizeof words);
            for (unsigned k = 0; k < 12; ++k) emit(words[k]);
        }
        for (unsigned b = 0; b < sizeof game->pulse_records; b += 4)
            emit((uint32_t)game->pulse_records[b] | (uint32_t)game->pulse_records[b + 1] << 8 |
                 (uint32_t)game->pulse_records[b + 2] << 16 | (uint32_t)game->pulse_records[b + 3] << 24);
        for (unsigned i = 0; i < 30; ++i) wave_record(&game->wave_weapons[i], ring, length, retail_heading_tail[i]);
        const int32_t *arrays_after[] = {fractions, levels, wrecks, timers5, timers11, last};
        for (unsigned k = 0; k < 6; ++k)
            for (unsigned i = 0; i < 15; ++i) emit((uint32_t)arrays_after[k][i]);
        for (unsigned i = 0; i < 15; ++i) emit(scores[i]);
        for (unsigned b = 0; b < sizeof tallies; b += 4)
            emit(tallies[b] | (uint32_t)tallies[b + 1] << 8 | (uint32_t)tallies[b + 2] << 16 | (uint32_t)tallies[b + 3] << 24);
        for (unsigned b = 0; b < sizeof league; b += 4)
            emit(league[b] | (uint32_t)league[b + 1] << 8 | (uint32_t)league[b + 2] << 16 | (uint32_t)league[b + 3] << 24);
        const CallbackRecord *was = &weapons_before[missile_index];
        const int32_t aimed = (int8_t)was->target_ship;
        const bool fallback = !targeted || aimed == -1 || (before[aimed].flags_ec & 0x8000);
        unsigned mines_hit = 0;
        for (unsigned i = 0; i < 30; ++i)
            mines_hit += i != missile_index && weapons_before[i].kind == 6 &&
                         weapons_before[i].active > 0 && game->wave_weapons[i].active == 0;
        const bool reflected = record->ship_index != was->ship_index;
        const bool wall = !reflected && !spawned && record->active == -2 && (fallback || !mines_hit);
        const bool hit = fallback ? !reflected && !spawned && !wall
                                  : !reflected && !spawned && !wall && !mines_hit && record->active == -1;
        bool shielded = false, zero_hit = false;
        for (unsigned j = 0; j < 15; ++j) {
            Ship sa = game->ships[j], sb = before[j];
            const uint32_t ship_words[] = {(uint32_t)sa.vel.vx, (uint32_t)sa.vel.vy, (uint32_t)sa.vel.vz,
                sa.speed | (uint32_t)(uint16_t)sa.thrust_scalar << 16, sa.flags, sa.flags_ec,
                (uint16_t)sa.rate[2] | (uint32_t)(uint16_t)sa.yaw_bias << 16};
            for (unsigned k = 0; k < 7; ++k) emit(ship_words[k]);
            sa.vel = sb.vel; sa.speed = sb.speed; sa.thrust_scalar = sb.thrust_scalar;
            sa.flags = sb.flags; sa.flags_ec = sb.flags_ec; sa.rate[2] = sb.rate[2]; sa.yaw_bias = sb.yaw_bias;
            assert(!memcmp(&sa, &sb, sizeof sa));
            Racer ra = game->racers[j], rb = racers_before[j];
            const ShipRacerFeedback *f = &ra.feedback;
            const int32_t lanes[] = {f->enabled, f->request_value, f->request_priority,
                                     f->effect_value, f->effect_priority, f->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            assert(ra.f39c == damage_chase || ra.f39c == damage_other);
            emit(ra.f34c); emit(ra.f39c == damage_chase);
            ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
            assert(!memcmp(&ra, &rb, sizeof ra));
            if (hit && record->target_ship == j) {
                shielded = (before[j].flags & 0x4000) || (before[j].flags_ec & 0x10000);
                zero_hit = !shielded && game->racers[j].control_type == 0;
            }
        }
        for (unsigned i = 0; i < 92; ++i) {
            assert(game->entries[i].node == entries_before[i].node &&
                   game->entries[i].unknown_06 == entries_before[i].unknown_06);
            emit(game->entries[i].reserved);
        }
        for (unsigned i = 0; i < 4; ++i) {
            BirdEntry a = game->birds[i], b = birds_before[i];
            emit(a.active | (uint32_t)a.shown << 8 | (uint32_t)(uint16_t)a.orbit_phase_or_timer << 16);
            emit(game->bird_records[i].mode);
            a.active = b.active; a.shown = b.shown; a.orbit_phase_or_timer = b.orbit_phase_or_timer;
            assert(!memcmp(&a, &b, sizeof a));
            ShipBirdRecord ca = game->bird_records[i];
            ca.mode = bird_records_before[i].mode;
            assert(!memcmp(&ca, &bird_records_before[i], sizeof ca));
        }
        if (hit) assert(record->active == -1);
        if (wall && fallback)
            assert(debris.index == (int32_t)(((uint32_t)debris_index_before + 16u) & (uint32_t)debris.mask));
        else assert(debris.index == debris_index_before);
        missile_reflects[targeted] += reflected; missile_hits[targeted] += hit;
        missile_shielded[targeted] += shielded; missile_zero_hits[targeted] += zero_hit;
        missile_walls[targeted] += wall; missile_trails[targeted] += spawned != 0;
        missile_mine_hits[targeted] += mines_hit;
        missile_kills[targeted] += memcmp(scores, scores_before, sizeof scores) != 0;
        missile_heights[targeted] += was->floor_distance_or_wave_steps != -1 && record->floor_distance_or_wave_steps != was->floor_distance_or_wave_steps;
        if (targeted) { missile_fallbacks += fallback; missile_double_trails += spawned == 2; }
        geometry_snapshot(); ++missile_calls[targeted];
    }
}
/* Status launchers 8015baa4/8015300c/801535e4, appended after the targeted
 * missile: every racer kind, owners viewed or not, the countdown bytes around
 * the muted pair, the launched row live, idle or without a source sample,
 * full-word positions, flags and timers, ship sections, and a previous notify
 * present or absent. Installed hooks serialize as their retail addresses. */
static uint32_t hook_address(void (*hook)(CallbackRecord *, const ShipWeapons *))
{
    if (hook == NULL) return 0;
    if (hook == ship_shield_launch) return 0x8015baa4;
    if (hook == ship_pickup11_launch) return 0x8015300c;
    if (hook == ship_pickup5_launch) return 0x801535e4;
    if (hook == ship_shield_update) return 0x8015bb58;
    if (hook == ship_pickup11_status_update) return 0x801531b4;
    if (hook == ship_racer_clone_stamp_draw) return 0x80153400;
    if (hook == ship_pickup5_status_update) return 0x80153780;
    if (hook == ship_racer_clone_animate_draw) return 0x80153a68;
    if (hook == ship_mine_launch) return 0x80151a84;
    if (hook == ship_mine_update) return 0x80151c64;
    if (hook == ship_record_model_pitch_draw) return 0x8015b44c;
    if (hook == ship_weapon_idle_launch) return 0x8015bc7c;
    if (hook == ship_weapon_idle) return 0x8015bc90;
    if (hook == ship_track_wave_launch) return 0x80150578;
    if (hook == ship_track_wave_update) return 0x801508cc;
    if (hook == ship_weapon_projectile_launch) return 0x801549f8;
    if (hook == ship_weapon_projectile_update) return 0x80154e34;
    if (hook == ship_effect_expanding_burst) return 0x80155e40;
    if (hook == ship_homing_launch) return 0x8014c214;
    if (hook == ship_homing_update) return 0x8014cb54;
    if (hook == ship_record_model_first_draw) return 0x8015b904;
    if (hook == ship_drain_launch) return 0x80151f90;
    if (hook == ship_drain_update) return 0x8015228c;
    if (hook == ship_drain_draw) return 0x8015ba80;
    if (hook == ship_missile_launch) return 0x801587a8;
    if (hook == ship_missile_launch_minus) return 0x801589c0;
    if (hook == ship_missile_launch_plus) return 0x80158cbc;
    if (hook == ship_missile_update) return 0x80158fa4;
    if (hook == ship_targeted_missile_launch) return 0x80159aec;
    if (hook == ship_targeted_missile_update) return 0x8015a45c;
    if (hook == ship_gate_hazard_launch) return 0x8014d964;
    if (hook == ship_gate_hazard_update) return 0x8014df60;
    if (hook == ship_gate_hazard_draw) return 0x8015b9d0;
    /* The missile launchers install 801599c4, whose instructions match 8015b188's. */
    if (hook == ship_record_model_draw) return 0x801599c4;
    abort();
}
static unsigned launch_calls, launch_starts, launch_muted, launch_unsampled;
static void launcher_cases(void)
{
    static const int32_t extremes[] = {0,1,-1,63,64,-64,-65,INT32_MAX,INT32_MIN,0x12345678};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static const unsigned rows[] = {8, 11, 5};
    static Section sections[8];
    for (unsigned n = 0; n < 1500; ++n) {
        prepare(); memset(game, 0x3c, sizeof *game);
        const unsigned kind = n % 3, row = rows[kind];
        CallbackRecord *record = &game->projectile;
        record->active = (int16_t)game_random();
        record->ship_index = (uint8_t)(game_random() % 15);
        record->scene_slot = (int16_t)game_random();
        record->section = &sections[game_random() % 8];
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        const bool had_notify = game_random() % 2;
        const int32_t viewed = game_random() % 2 ? record->ship_index : (int32_t[]){0,14,-1,15}[game_random() % 4];
        const uint8_t countdown_low = (uint8_t)(game_random() % 3), countdown_high = (uint8_t)(game_random() % 3);
        int32_t timers5[15], timers11[15];
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *racer_kind = kinds[game_random() % 6];
            game->racers[i].control_type = racer_kind[0]; game->racers[i].participant_enabled = racer_kind[1];
            game->ships[i].flags = game_random(); game->ships[i].flags_ec = game_random();
            game->ships[i].section = game_random() % 5 ? &sections[game_random() % 8] : NULL;
            game->ships[i].pos.vx = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            game->ships[i].pos.vy = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            game->ships[i].pos.vz = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            timers5[i] = (int32_t)game_random(); timers11[i] = (int32_t)game_random();
        }
        for (unsigned col = 0; col < 2; ++col) {
            spatial->slot[row][col] = game_random() % 3 ? (int32_t)(game_random() % 24) : -1;
            spatial->target[row][col] = (int16_t)game_random(); spatial->current[row][col] = (int16_t)game_random();
        }
        if (game_random() % 5 == 0) spatial->source[row].sample = -1;
        begin(); emit(30); emit(n);
        const unsigned column = record->ship_index != (uint32_t)viewed;
        const int32_t slot_before = spatial->slot[row][column];
        CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        void (*const launch[])(CallbackRecord *, const ShipWeapons *) =
            {ship_shield_launch, ship_pickup11_launch, ship_pickup5_launch};
        record->callback = launch[kind];
        record->notify = had_notify ? ship_racer_clone_stamp_draw : NULL;
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .timers5 = timers5,
                                     .timers11 = timers11, .viewed = viewed,
                                     .countdown = ship_countdown(countdown_high, countdown_low),
                                     .sound = sound, .spatial = spatial};
        launch[kind](record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        const int32_t slots[2] = {spatial->slot[row][0], spatial->slot[row][1]};
        const uint32_t targets = (uint16_t)spatial->target[row][0] | (uint32_t)(uint16_t)spatial->target[row][1] << 16;
        const uint32_t currents = (uint16_t)spatial->current[row][0] | (uint32_t)(uint16_t)spatial->current[row][1] << 16;
        emit(callback); emit(notify);
        emit(record->section == NULL ? 0xffffffffu : (uint32_t)(record->section - sections));
        emit((uint16_t)record->scene_slot);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z);
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        a.section = record_before.section; a.scene_slot = record_before.scene_slot;
        a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        assert(callback_records_equal(&a, &record_before));
        for (unsigned j = 0; j < 15; ++j) {
            emit(game->ships[j].flags); emit(game->ships[j].flags_ec);
            emit((uint32_t)timers5[j]); emit((uint32_t)timers11[j]);
            Ship s = game->ships[j]; s.flags = before[j].flags; s.flags_ec = before[j].flags_ec;
            assert(!memcmp(&s, &before[j], sizeof s));
        }
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        emit((uint32_t)slots[0]); emit((uint32_t)slots[1]); emit(targets); emit(currents);
        const bool mode_one = racers_before[record->ship_index].control_type == 0 &&
                              racers_before[record->ship_index].participant_enabled == 1;
        launch_starts += mode_one && slot_before == -1 && slots[column] != -1;
        launch_muted += mode_one && countdown_high == 1 && countdown_low == 0;
        launch_unsampled += mode_one && spatial->source[row].sample == -1;
        snapshot(); ++launch_calls;
    }
}
/* Mine launcher 80151a84, appended after the status launchers: lives in and
 * around 1..4 plus counting lives, the first free scene entry anywhere in
 * 2..16 or none, entry markers near 1, full-word positions and directions,
 * every racer kind and halfword-wrapping speed scales. Then the idle launcher
 * 8015bc7c and both idle twins 8015bc90/8015bc98 on random records. */
static unsigned mine_launch_calls, mine_launches, mine_full, mine_counts, mine_sounds, idle_calls;
static void mine_launcher_cases(void)
{
    static const int32_t extremes[] = {0,1,-1,15,16,-16,-17,INT32_MAX,INT32_MIN,0x12345678};
    static const int16_t lives[] = {0,5,-1,350,0x7fff,-0x8000,6,1};
    static const int32_t scales[] = {0,1,2,0x10001,0xffff,-1,7,0x12345};
    static const uint16_t markers[] = {0,2,0x101,0xffff,0x8001,0x100};
    static const uint8_t kinds[][2] = {{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static Section sections[8];
    for (unsigned n = 0; n < 1200; ++n) {
        prepare(); memset(game, 0x3c, sizeof *game);
        CallbackRecord *record = &game->projectile;
        record->active = game_random() % 10 < 7 ? (int16_t)(1 + game_random() % 4)
                       : game_random() % 4 ? lives[game_random() % 8] : (int16_t)game_random();
        record->ship_index = (uint8_t)(game_random() % 15);
        record->scene_slot = (int16_t)game_random();
        record->section = &sections[game_random() % 8];
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        record->angle_x = (int16_t)game_random();
        const bool had_notify = game_random() % 2;
        const int32_t speed_scale = game_random() % 3 ? (int32_t)(game_random() % 8) : scales[game_random() % 8];
        const unsigned free_entry = game_random() % 6 == 0 ? 17 : 2 + game_random() % 15;
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].node = &game->nodes[i];
            game->entries[i].unknown_06 = (int16_t)game_random();
            if (i < 2 || i > free_entry)
                game->entries[i].reserved = game_random() % 2 ? 1 : markers[game_random() % 6];
            else
                game->entries[i].reserved = i < free_entry ? 1 : markers[game_random() % 6];
        }
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *racer_kind = kinds[game_random() % 5];
            game->racers[i].control_type = racer_kind[0]; game->racers[i].participant_enabled = racer_kind[1];
            Ship *s = &game->ships[i];
            s->section = game_random() % 5 ? &sections[game_random() % 8] : NULL;
            s->pos.vx = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            s->pos.vy = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            s->pos.vz = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
            for (unsigned a = 0; a < 3; ++a)
                s->dir[a] = game_random() % 4 ? (int32_t)game_random() : extremes[game_random() % 10];
        }
        begin(); emit(31); emit(n);
        CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15]; SceneNodeEntry entries_before[92];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(entries_before, game->entries, sizeof entries_before);
        record->callback = ship_mine_launch;
        record->notify = had_notify ? ship_record_model_pitch_draw : NULL;
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .entries = game->entries,
                                     .speed_scale = speed_scale, .sound = sound, .spatial = spatial};
        ship_mine_launch(record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        emit(callback); emit(notify);
        emit(record->section == NULL ? 0xffffffffu : (uint32_t)(record->section - sections));
        emit((uint16_t)record->scene_slot); emit((uint16_t)record->active); emit((uint16_t)record->angle_x);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z);
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        a.section = record_before.section; a.scene_slot = record_before.scene_slot;
        a.active = record_before.active; a.angle_x = record_before.angle_x;
        a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        assert(callback_records_equal(&a, &record_before));
        for (unsigned i = 0; i < 92; ++i) {
            emit(game->entries[i].reserved);
            assert(game->entries[i].node == entries_before[i].node &&
                   game->entries[i].unknown_06 == entries_before[i].unknown_06);
        }
        assert(!memcmp(game->ships, before, sizeof before));
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        const bool launch = (uint32_t)(uint16_t)record_before.active - 1u < 4u;
        mine_launches += launch && free_entry < 17; mine_full += launch && free_entry == 17;
        mine_counts += !launch && record_before.active > 0;
        mine_sounds += launch && free_entry < 17 && racers_before[record_before.ship_index].control_type == 0;
        snapshot(); ++mine_launch_calls;
    }
    for (unsigned n = 0; n < 96; ++n) {
        CallbackRecord *record = &game->projectile;
        record->active = (int16_t)game_random(); record->ship_index = (uint8_t)(game_random() % 15);
        record->scene_slot = (int16_t)game_random(); record->section = &sections[game_random() % 8];
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        const bool had_notify = game_random() % 2;
        begin(); emit(32); emit(n);
        CallbackRecord record_before = *record;
        void (*const hooks[])(CallbackRecord *, const ShipWeapons *) =
            {ship_weapon_idle_launch, ship_weapon_idle, ship_weapon_idle};
        record->callback = n % 3 == 0 ? ship_weapon_idle_launch : ship_weapon_idle;
        record->notify = had_notify ? ship_record_model_pitch_draw : NULL;
        hooks[n % 3](record, &(const ShipWeapons){0});
        uint32_t callback = hook_address(record->callback);
        if (n % 3 == 2 && callback == 0x8015bc90) callback = 0x8015bc98; /* the folded twin */
        const uint32_t notify = hook_address(record->notify);
        emit(callback); emit(notify);
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        assert(callback_records_equal(&a, &record_before));
        ++idle_calls;
    }
}
/* Track wave launcher 80150578, appended after the mine launcher: owners of
 * every racer kind with lives around the count-down edge 5, halfword-wrapping
 * speed scales, durations that wrap the life halfword, ring sections with
 * full-word positions and ships with full-word directions (so the dot product
 * wraps either way), first flagged faces anywhere ahead of the section's
 * face, and a random step accumulator. */
static unsigned wave_launch_calls, wave_launches, wave_counts, wave_ahead, wave_behind, wave_dot_ahead, wave_dot_behind;
/* forced_dot (appended after the homing launcher) forces a launch (life 4 or
 * -1) with the owner's section offset (1, 0, 0) and dir.x 0, 1, -1,
 * INT32_MIN or INT32_MAX, or offset and dir.x 0x10000 so the dot product
 * wraps to 0; it draws no extra random numbers. */
static void wave_launcher_cases(unsigned count, bool forced_dot)
{
    static const int32_t extremes[] = {0,1,-1,0x7fff,-0x8000,0x10000,INT32_MAX,INT32_MIN,0x12345678,-0x40000};
    static const int16_t lives[] = {5,4,6,0x7fff,-1,0,1,-0x8000};
    static const int32_t scales[] = {0,1,2,0x10001,0xffff,-1,7,0x12345};
    static const int32_t durations_8[] = {15,0,1,6553,6554,-3,0x7fffffff,13107};
    static const uint8_t kinds[][2] = {{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static const int32_t dots[] = {0, 1, -1, INT32_MIN, INT32_MAX, 0x10000};
    for (unsigned n = 0; n < count; ++n) {
        prepare(); memset(game, 0x3c, sizeof *game);
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            ring[k].next = &ring[(k + 1) % 8]; ring[k].prev = &ring[(k + 7) % 8];
            ring[k].branch = NULL;
            for (unsigned a = 0; a < 3; ++a)
                ring[k].pos[a] = game_random() % 4 ? (int32_t)(game_random() % 0x40000) - 0x20000
                                                   : extremes[game_random() % 10];
            ring[k].face = (int16_t)(game_random() % 64);
        }
        for (unsigned f = 0; f < 64; ++f) game->faces[f].flags = (uint8_t)(game_random() % 5 ? game_random() & ~1u : game_random());
        game->faces[63].flags |= 1;
        game->circuit.face_count = 64; game->circuit.faces = game->faces;
        CallbackRecord *record = &game->projectile;
        record->active = game_random() % 4 ? lives[game_random() % 8] : (int16_t)game_random();
        record->ship_index = (uint8_t)(game_random() % 15);
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = (uint8_t)game_random(); record->kind_data[1] = (uint8_t)game_random();
        record->scene_slot = (int16_t)game_random();
        record->section = NULL;
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        const int32_t speed_scale = game_random() % 3 ? (int32_t)(game_random() % 8) : scales[game_random() % 8];
        const int32_t duration = game_random() % 3 ? 15 : durations_8[game_random() % 8];
        uint8_t distance = (uint8_t)game_random();
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = (int32_t)game_random();
        durations[8] = duration;
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *racer_kind = kinds[game_random() % 5];
            game->racers[i].control_type = racer_kind[0]; game->racers[i].participant_enabled = racer_kind[1];
            Ship *s = &game->ships[i];
            s->section = i == record->ship_index || game_random() % 5 ? &ring[game_random() % 8] : NULL;
            for (unsigned a = 0; a < 3; ++a)
                s->dir[a] = game_random() % 4 ? (int32_t)(game_random() % 8192) - 4096 : extremes[game_random() % 10];
        }
        if (forced_dot) {
            const unsigned v = n % 6;
            Ship *owner = &game->ships[record->ship_index];
            Section *at = owner->section;
            at->next->pos[0] = (int32_t)((uint32_t)at->pos[0] + (v == 5 ? 0x10000u : 1u));
            at->next->pos[1] = at->pos[1]; at->next->pos[2] = at->pos[2];
            owner->dir[0] = dots[v];
            record->active = (int16_t)(n % 12 < 6 ? 4 : -1);
        }
        begin(); emit(forced_dot ? 36 : 33); emit(n);
        CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15]; Section ring_before[8]; TrackFace faces_before[64];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(ring_before, ring, sizeof ring_before); memcpy(faces_before, game->faces, sizeof faces_before);
        ShipTrackWave wave = {0};
        wave.circuit = &game->circuit; wave.distance = &distance;
        record->callback = ship_track_wave_launch; record->notify = NULL;
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .speed_scale = speed_scale,
                                     .durations = durations, .wave = &wave};
        ship_track_wave_launch(record, &weapons);
        const uint32_t callback = hook_address(record->callback);
        uint32_t notify = hook_address(record->notify);
        if (notify == 0x8015bc90) notify = 0x8015b444; /* the folded twin */
        assert(!memcmp(game->ships, before, sizeof before) && !memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        emit(callback); emit(notify);
        emit(record->section == NULL ? 0xffffffffu : (uint32_t)(record->section - ring));
        emit((uint16_t)record->active); emit((uint16_t)record->floor_distance_or_wave_steps); emit(record->kind_data[0]);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z); emit(distance);
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        a.section = record_before.section; a.active = record_before.active; a.floor_distance_or_wave_steps = record_before.floor_distance_or_wave_steps;
        a.kind_data[0] = record_before.kind_data[0];
        a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        assert(callback_records_equal(&a, &record_before));
        if (forced_dot) {
            wave_dot_ahead += record->kind_data[0] == 0x40; wave_dot_behind += record->kind_data[0] == 0;
            continue;
        }
        const bool launch = racers_before[record_before.ship_index].control_type == 0 || record_before.active < 5;
        wave_launches += launch; wave_counts += !launch;
        wave_ahead += launch && record->kind_data[0] == 0x40; wave_behind += launch && record->kind_data[0] == 0;
        ++wave_launch_calls;
    }
}
/* Type-8 projectile launcher 801549f8, appended after the wave launcher: the
 * type-8 byte clear or set, owners of every racer kind with lives around the
 * count-down edge 5, every thrust control with and without the speed flag,
 * speed scales and physics shifts that wrap, durations around the life
 * halfword's sign, and launches projected onto the first flagged face of
 * sections on the projectile's 8 x 4 point grid. */
static unsigned projectile_launch_calls, projectile_launch_starts, projectile_launch_counts, projectile_launch_held;
static void projectile_launcher_cases(void)
{
    static const int16_t lives[] = {5,4,6,0x7fff,-1,0,1,-0x8000};
    static const int32_t scales[] = {1,2,3,4,-1,0x10001,0xffff,0};
    static const int32_t shifts[] = {0,1,2,12,26,31,-6,INT32_MAX};
    static const int32_t durations_7[] = {15,0,1,6553,6554,-3,0x7fffffff,13107};
    static const uint8_t type8_bytes[] = {1,0x80,0xff};
    static const uint8_t kinds[][2] = {{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    for (unsigned n = 0; n < 1200; ++n) {
        geometry_prepare(); memset(game, 0x6b, sizeof *game);
        for (unsigned p = 0; p < 32; ++p)
            game->points[p] = (TrackPoint){(int32_t)(p % 8) * 3000 - 10500 + (int32_t)(game_random() % 1000) - 500,
                                           (int32_t)(game_random() % 800) - 400,
                                           (int32_t)(p / 8) * 3000 - 4500 + (int32_t)(game_random() % 1000) - 500};
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            face->point[0] = (int16_t)(f % 32);
            const int16_t *normal = normals[game_random() % 8];
            face->normal = (Normal){normal[0], normal[1], normal[2]};
            face->flags = (uint8_t)((face->flags & ~1u) | (game_random() % 3 == 0));
        }
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *s = &ring[k];
            s->next = &ring[(k + 1) % 8]; s->prev = &ring[(k + 7) % 8]; s->branch = NULL;
            s->face = (int16_t)(k * 6);
            game->faces[k * 6 + game_random() % 3].flags |= 1;
            const TrackPoint *base = &game->points[k * 6 % 32];
            for (unsigned a = 0; a < 3; ++a)
                s->pos[a] = (int32_t)((uint32_t)(&base->vx)[a] + game_random() % 2000 - 1000);
        }
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        const int32_t speed_scale = game_random() % 3 ? (int32_t)(1 + game_random() % 4) : scales[game_random() % 8];
        const int32_t physics_shift = game_random() % 3 ? 2 : shifts[game_random() % 8];
        const int8_t control = (int8_t)(game_random() % 4);
        const uint8_t speed_flag = (uint8_t[]){0,1,0x80,0}[game_random() % 4];
        uint8_t type8 = game_random() % 5 ? 0 : type8_bytes[game_random() % 3];
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = (int32_t)game_random();
        durations[7] = game_random() % 3 ? 15 : durations_7[game_random() % 8];
        CallbackRecord *record = &game->projectile;
        record->active = game_random() % 4 ? lives[game_random() % 8] : (int16_t)game_random();
        record->ship_index = (uint8_t)(game_random() % 15);
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = (uint8_t)game_random(); record->kind_data[1] = (uint8_t)game_random();
        record->scene_slot = (int16_t)game_random(); record->section = NULL;
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *racer_kind = kinds[game_random() % 5];
            game->racers[i].control_type = racer_kind[0]; game->racers[i].participant_enabled = racer_kind[1];
            Ship *s = &game->ships[i];
            s->section = &ring[game_random() % 8];
            const TrackPoint *spot = &game->points[game_random() % 32];
            s->pos = (VECTOR){spot->vx + (int32_t)(game_random() % 3000) - 1500, (int32_t)(game_random() % 1600) - 1100,
                              spot->vz + (int32_t)(game_random() % 3000) - 1500, (int32_t)game_random()};
            s->vel = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                              (int32_t)game_random()};
            for (unsigned a = 0; a < 3; ++a) s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
        }
        geometry_begin(); emit(34); emit(n);
        CallbackRecord record_before = *record;
        const uint8_t type8_before = type8;
        Ship before[15]; Racer racers_before[15]; Section ring_before[8]; TrackFace faces_before[64];
        TrackPoint points_before[32];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(ring_before, ring, sizeof ring_before); memcpy(faces_before, game->faces, sizeof faces_before);
        memcpy(points_before, game->points, sizeof points_before);
        const ShipDamage damage = {.thrust_control = control};
        const ShipProjectile projectile = {.damage = &damage, .circuit = &game->circuit, .gte = geometry_gte,
                                           .physics_shift = physics_shift, .type8 = &type8};
        record->callback = ship_weapon_projectile_launch; record->notify = NULL;
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .speed_scale = speed_scale,
                                     .durations = durations, .projectile = &projectile, .speed_flag = speed_flag};
        ship_weapon_projectile_launch(record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        assert(!memcmp(game->ships, before, sizeof before) && !memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        emit(callback); emit(notify); emit(type8);
        emit(record->section == NULL ? 0xffffffffu : (uint32_t)(record->section - ring));
        emit((uint16_t)record->active); emit((uint16_t)record->floor_distance_or_wave_steps); emit(record->kind_data[0]);
        for (unsigned k = 0; k < 3; ++k) emit((uint32_t)record->dir[k]);
        emit((uint32_t)record->vel_x); emit((uint32_t)record->vel_y); emit((uint32_t)record->vel_z);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z);
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        a.section = record_before.section; a.active = record_before.active; a.floor_distance_or_wave_steps = record_before.floor_distance_or_wave_steps;
        a.kind_data[0] = record_before.kind_data[0];
        for (unsigned k = 0; k < 3; ++k) a.dir[k] = record_before.dir[k];
        a.vel_x = record_before.vel_x; a.vel_y = record_before.vel_y;
        a.vel_z = record_before.vel_z;
        a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        assert(callback_records_equal(&a, &record_before));
        const bool counted = type8_before == 0 && racers_before[record_before.ship_index].control_type != 0 &&
                             record_before.active >= 5;
        projectile_launch_held += type8_before != 0;
        projectile_launch_counts += counted;
        projectile_launch_starts += type8_before == 0 && !counted;
        geometry_snapshot(); ++projectile_launch_calls;
    }
}
/* Homing launcher 8014c214, appended after the projectile launcher: scene
 * entry 0's halfword clear or set (1, 0x8000, 0xffff), every speed mode with
 * and without the speed flag, wrapping speed scales and physics shifts,
 * full-word velocities and some full-word positions so the side test wraps,
 * and launches projected onto the first flagged face of sections on the
 * 8 x 4 point grid, with point[1] anywhere on the grid. */
static unsigned homing_launch_calls, homing_launch_starts, homing_launch_busy, homing_launch_sides[2];
static void homing_launcher_cases(void)
{
    static const int32_t scales[] = {1,2,3,4,-1,0x10001,0xffff,0};
    static const int32_t shifts[] = {0,1,2,12,26,31,-6,INT32_MAX};
    static const uint16_t busy[] = {1,0x8000,0xffff};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    for (unsigned n = 0; n < 1200; ++n) {
        geometry_prepare(); memset(game, 0x6b, sizeof *game);
        for (unsigned p = 0; p < 32; ++p)
            game->points[p] = (TrackPoint){(int32_t)(p % 8) * 3000 - 10500 + (int32_t)(game_random() % 1000) - 500,
                                           (int32_t)(game_random() % 800) - 400,
                                           (int32_t)(p / 8) * 3000 - 4500 + (int32_t)(game_random() % 1000) - 500};
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            face->point[0] = (int16_t)(f % 32);
            face->point[1] = (int16_t)(game_random() % 32);
            const int16_t *normal = normals[game_random() % 8];
            face->normal = (Normal){normal[0], normal[1], normal[2]};
            face->flags = (uint8_t)((face->flags & ~1u) | (game_random() % 3 == 0));
        }
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *s = &ring[k];
            s->next = &ring[(k + 1) % 8]; s->prev = &ring[(k + 7) % 8]; s->branch = NULL;
            s->face = (int16_t)(k * 6);
            game->faces[k * 6 + game_random() % 3].flags |= 1;
            const TrackPoint *base = &game->points[k * 6 % 32];
            for (unsigned a = 0; a < 3; ++a)
                s->pos[a] = (int32_t)((uint32_t)(&base->vx)[a] + game_random() % 2000 - 1000);
        }
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        const int32_t speed_scale = game_random() % 3 ? (int32_t)(1 + game_random() % 4) : scales[game_random() % 8];
        const int32_t physics_shift = game_random() % 3 ? 2 : shifts[game_random() % 8];
        const int8_t mode = (int8_t)(game_random() % 4);
        const uint8_t speed_flag = (uint8_t[]){0,1,0x80,0}[game_random() % 4];
        game->entries[0].reserved = game_random() % 5 ? 0 : busy[game_random() % 3];
        game->entries[0].unknown_06 = (int16_t)game_random();
        CallbackRecord *record = &game->projectile;
        record->active = (int16_t)game_random();
        record->ship_index = (uint8_t)(game_random() % 15);
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = (uint8_t)game_random(); record->kind_data[1] = (uint8_t)game_random();
        record->scene_slot = (int16_t)game_random(); record->section = NULL;
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        for (unsigned i = 0; i < 15; ++i) {
            Ship *s = &game->ships[i];
            s->section = &ring[game_random() % 8];
            const TrackPoint *spot = &game->points[game_random() % 32];
            if (game_random() % 9 == 0)
                s->pos = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                                  (int32_t)game_random()};
            else
                s->pos = (VECTOR){spot->vx + (int32_t)(game_random() % 3000) - 1500,
                                  (int32_t)(game_random() % 1600) - 1100,
                                  spot->vz + (int32_t)(game_random() % 3000) - 1500, (int32_t)game_random()};
            s->vel = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                              (int32_t)game_random()};
            for (unsigned a = 0; a < 3; ++a) {
                s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
                s->angle[a] = (int16_t)game_random();
            }
        }
        geometry_begin(); emit(35); emit(n);
        CallbackRecord record_before = *record;
        const SceneNodeEntry entry_before = game->entries[0];
        Ship before[15]; Section ring_before[8]; TrackFace faces_before[64]; TrackPoint points_before[32];
        memcpy(before, game->ships, sizeof before); memcpy(ring_before, ring, sizeof ring_before);
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        const ShipHomingUpdate homing = {.circuit = &game->circuit, .gte = geometry_gte,
                                         .steer = {.speed_mode = mode, .physics_shift = physics_shift}};
        record->callback = ship_homing_launch; record->notify = NULL;
        const ShipWeapons weapons = {.ships = game->ships, .entries = game->entries, .speed_scale = speed_scale,
                                     .speed_flag = speed_flag, .homing = &homing};
        ship_homing_launch(record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        assert(!memcmp(game->ships, before, sizeof before) && !memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        assert(game->entries[0].node == entry_before.node && game->entries[0].unknown_06 == entry_before.unknown_06);
        emit(callback); emit(notify); emit(game->entries[0].reserved);
        emit((uint32_t)(record->section - ring));
        emit((uint16_t)record->active); emit((uint16_t)record->floor_distance_or_wave_steps); emit(record->kind_data[0]);
        emit((uint16_t)record->scene_slot);
        for (unsigned k = 0; k < 3; ++k) emit((uint32_t)record->dir[k]);
        emit((uint32_t)record->vel_x); emit((uint32_t)record->vel_y); emit((uint32_t)record->vel_z);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z);
        emit((uint16_t)record->angle_x | (uint32_t)(uint16_t)record->angle_y << 16);
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        a.section = record_before.section; a.active = record_before.active; a.floor_distance_or_wave_steps = record_before.floor_distance_or_wave_steps;
        a.kind_data[0] = record_before.kind_data[0]; a.scene_slot = record_before.scene_slot;
        for (unsigned k = 0; k < 3; ++k) a.dir[k] = record_before.dir[k];
        a.vel_x = record_before.vel_x; a.vel_y = record_before.vel_y;
        a.vel_z = record_before.vel_z;
        a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        a.angle_x = record_before.angle_x; a.angle_y = record_before.angle_y;
        assert(callback_records_equal(&a, &record_before));
        homing_launch_busy += entry_before.reserved != 0;
        homing_launch_starts += entry_before.reserved == 0;
        if (entry_before.reserved == 0) ++homing_launch_sides[record->kind_data[0] == 2];
        geometry_snapshot(); ++homing_launch_calls;
    }
}
/* Drain launcher 80151f90, appended after the forced wave dot products:
 * shuffled neighbour orders with short counts, both section-flag classes,
 * lap gaps around the -3..47 window with and without a lap wrap (lap length
 * 0 too), flags_ec bits 0x8000/0x10000/0x20000 around the neighbour's
 * exclusions, every racer kind, viewed ships on and off the owner, the
 * countdown condition and spatial row 9 slots free, busy or unsampled. */
static unsigned drain_launch_calls, drain_launches, drain_launch_slow, drain_launch_misses;
static void drain_launch_order(int16_t *count, int16_t *lap_length, unsigned n)
{
    *lap_length = (int16_t)(n % 4 == 0 ? 0 : 60 + game_random() % 400);
    *count = (int16_t)(n % 9 == 0 ? 1 + game_random() % 14 : 15);
    for (unsigned i = 0; i < 15; ++i) game->order[i] = (ShipListEntry){(int16_t)game_random(), (int16_t)i};
    for (unsigned i = 14; i > 0; --i) {
        const unsigned j = game_random() % (i + 1);
        const int16_t t = game->order[i].ship_index;
        game->order[i].ship_index = game->order[j].ship_index; game->order[j].ship_index = t;
    }
    game->sections[0].flags = (uint8_t)game_random(); game->sections[1].flags = (uint8_t)game_random();
}
static void drain_launcher_cases(void)
{
    static const uint32_t flags[] = {0,0,0,0x20000,0x8000,0x10000,0x18000,0x20000,0x40000,0x80000};
    static const int32_t gaps[] = {-60,-4,-3,-1,0,1,20,47,48,100};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    for (unsigned n = 0; n < 1500; ++n) {
        prepare(); memset(game, 0x3c, sizeof *game);
        int16_t count, lap_length;
        drain_launch_order(&count, &lap_length, n);
        const unsigned owner = n % 15;
        const int32_t base = (int32_t)(game_random() % 1000) - 500;
        for (unsigned i = 0; i < 15; ++i) {
            Ship *s = &game->ships[i];
            s->lap_slot = (int16_t)(i * 7 % 15);
            s->flags_ec = (game_random() & ~0xf8000u) | flags[game_random() % 10];
            s->section = &game->sections[game_random() & 1];
            const uint32_t r = game_random();
            int32_t gap = gaps[(r >> 4) % 10];
            if (lap_length && (r >> 12) % 3 == 0) gap -= lap_length;
            game->laps[s->lap_slot].pos = (int16_t)(base + (i == owner ? 0 : gap));
            game->targeted[i] = (uint8_t)game_random();
            const uint8_t *racer_kind = kinds[game_random() % 6];
            game->racers[i].control_type = racer_kind[0]; game->racers[i].participant_enabled = racer_kind[1];
        }
        CallbackRecord *record = &game->projectile;
        record->active = (int16_t)game_random();
        record->ship_index = (uint8_t)owner;
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = (uint8_t)game_random(); record->kind_data[1] = (uint8_t)game_random();
        record->scene_slot = (int16_t)game_random(); record->section = NULL;
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        const int32_t viewed = game_random() % 2 ? (int32_t)owner : (int32_t[]){0,14,-1,15}[game_random() % 4];
        const uint8_t countdown_low = (uint8_t)(game_random() % 3), countdown_high = (uint8_t)(game_random() % 3);
        for (unsigned col = 0; col < 2; ++col) {
            spatial->slot[9][col] = game_random() % 3 ? (int32_t)(game_random() % 24) : -1;
            spatial->target[9][col] = (int16_t)game_random(); spatial->current[9][col] = (int16_t)game_random();
        }
        if (game_random() % 5 == 0) spatial->source[9].sample = -1;
        begin(); emit(37); emit(n);
        const CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15]; uint8_t targeted_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(targeted_before, game->targeted, sizeof targeted_before);
        const ShipDrain drain = {.order = game->order, .count = count, .lap_slots = game->laps,
                                 .lap_length = lap_length, .targeted = game->targeted};
        record->callback = ship_drain_launch; record->notify = NULL;
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .viewed = viewed,
                                     .countdown = ship_countdown(countdown_high, countdown_low),
                                     .sound = sound, .spatial = spatial, .drain = &drain};
        ship_drain_launch(record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        const int32_t slots[2] = {spatial->slot[9][0], spatial->slot[9][1]};
        const uint32_t targets = (uint16_t)spatial->target[9][0] | (uint32_t)(uint16_t)spatial->target[9][1] << 16;
        const uint32_t currents = (uint16_t)spatial->current[9][0] | (uint32_t)(uint16_t)spatial->current[9][1] << 16;
        emit(callback); emit(notify); emit((uint16_t)record->active); emit(record->kind_data[0]);
        CallbackRecord a = *record;
        a.callback = NULL; a.notify = NULL; a.active = record_before.active; a.kind_data[0] = record_before.kind_data[0];
        CallbackRecord b = record_before; b.callback = NULL; b.notify = NULL;
        assert(callback_records_equal(&a, &b));
        for (unsigned j = 0; j < 15; ++j) {
            emit(game->ships[j].flags_ec);
            Ship s = game->ships[j]; s.flags_ec = before[j].flags_ec;
            assert(!memcmp(&s, &before[j], sizeof s));
        }
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        assert(!memcmp(game->targeted, targeted_before, sizeof targeted_before));
        emit((uint32_t)slots[0]); emit((uint32_t)slots[1]); emit(targets); emit(currents);
        if (callback == 0x8015228c) {
            ++drain_launches;
            drain_launch_slow += (before[record->kind_data[0]].flags_ec & 0x20000) != 0;
        } else {
            assert(callback == 0x80151f90 && record->active == 0);
            ++drain_launch_misses;
        }
        snapshot(); ++drain_launch_calls;
    }
}
/* Drain callback 8015228c, appended after its launcher: the owner and
 * target equal or not, both section-flag classes, lap gaps around the
 * window with and without a lap wrap, flags_ec 0x10000/0x20000 (the swap)
 * and the 0x40000/0x80000 pair bits on either ship, target flags 0x4000,
 * halfword lives around 0 with wrapping speed scales, source fractions
 * around 0 and 64, target energies 99..101 with fractions crossing 100 and
 * the damage inputs of the mine update (feedback lanes, wrecks, phases,
 * gates and kill-credit tallies). */
static unsigned drain_calls, drain_moves, drain_running, drain_swaps, drain_stops, drain_kills, drain_floors;
static void drain_update_cases(void)
{
    static const int32_t gaps[] = {-60,-4,-3,-1,0,1,20,47,48,100};
    static const int16_t lives[] = {INT16_MIN,-1,0,1,2,3,4,5,100,600,INT16_MAX,2};
    static const int32_t speed_scales[] = {1,2,3,4,-1,0x10001,0xffff,0x10002};
    static const int32_t energies[] = {0,10,0x4b,0x4c,80,99,100,101};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    static const int32_t source_fractions[] = {0,-5,1,63,64,65,0x7fffffff,INT32_MIN};
    static const int32_t target_fractions[] = {25535,25536,25537,25599,25600,0x7fffffc0,0x7fffffff,-64};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    for (unsigned n = 0; n < 3000; ++n) {
        prepare(); memset(game, 0x7d, sizeof *game);
        const int16_t lap_length = (int16_t)(n % 4 == 0 ? 0 : 60 + game_random() % 400);
        game->sections[0].flags = (uint8_t)game_random(); game->sections[1].flags = (uint8_t)game_random();
        const unsigned source = n % 15;
        const unsigned target = n % 13 == 0 ? source : (source + 1 + game_random() % 14) % 15;
        const int32_t speed_scale = speed_scales[game_random() % 8];
        const uint16_t count = (uint16_t)(n % 29 == 0 ? 0 : n % 13 == 1 ? 1 + game_random() % 14 : 15);
        const int32_t walk_mode = n % 11 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
        RaceFlags flags; memset(&flags, 0xc4, sizeof flags);
        flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
        const int32_t challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
        const int32_t phase = (int32_t[]){1,6,7,8}[game_random() % 4];
        const int32_t damage_target = (int32_t)(game_random() % 16) - 1;
        const int8_t control = (int8_t)((int32_t)(game_random() % 7) - 1);
        const int32_t viewed = game_random() % 2 ? (int32_t)source : (int32_t[]){0,14,-1,15}[game_random() % 4];
        const uint8_t countdown_low = (uint8_t)(game_random() % 3), countdown_high = (uint8_t)(game_random() % 3);
        for (unsigned col = 0; col < 2; ++col) {
            spatial->slot[9][col] = game_random() % 4 ? (int32_t)(game_random() % 24) : -1;
            spatial->target[9][col] = (int16_t)game_random(); spatial->current[9][col] = (int16_t)game_random();
        }

        CallbackRecord *record = &game->projectile;
        record->callback = NULL; record->notify = NULL; record->section = NULL;
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = (uint8_t)target; record->kind_data[1] = (uint8_t)game_random();
        record->scene_slot = (int16_t)game_random();
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        record->active = lives[game_random() % 12];
        record->ship_index = (uint8_t)source;

        int32_t fractions[15], levels[15], wrecks[15], timers5[15], timers11[15], last[15];
        uint32_t scores[15]; uint8_t tallies[0x24], league[0xac];
        const int32_t base = (int32_t)(game_random() % 1000) - 500;
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            uint32_t bits = game_random();
            const uint8_t *racer_kind = kinds[bits % 6];
            r->control_type = racer_kind[0]; r->participant_enabled = racer_kind[1];
            r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
            r->f34c = game_random(); r->f39c = damage_other;
            r->feedback = (ShipRacerFeedback){(int32_t)(game_random() & 1), (int32_t)game_random(),
                (int32_t)game_random(), (int32_t)(game_random() % 0x20000), (int32_t)(game_random() % 4) - 1,
                (int32_t)game_random()};
            Ship *s = &game->ships[i];
            s->section = &game->sections[game_random() & 1];
            s->lap_slot = (int16_t)(i * 7 % 15);
            const uint32_t r2 = game_random();
            int32_t gap = gaps[(r2 >> 4) % 10];
            if (lap_length && (r2 >> 12) % 3 == 0) gap -= lap_length;
            game->laps[s->lap_slot].pos = (int16_t)(base + (i == source ? 0 : gap));
            s->speed = (uint16_t)game_random();
            s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
            s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
            s->cls = (uint8_t)(game_random() % 8);
            s->flags = game_random() & ~0x4000u;
            if (game_random() % 5 == 0) s->flags |= 0x4000;
            s->flags_ec = game_random() & ~0xf0000u;
            if (game_random() % 6 == 0) s->flags_ec |= 0x10000;
            if (game_random() % 4 == 0) s->flags_ec |= 0x20000;
            if (game_random() % 4) s->flags_ec |= 0x40000;
            if (game_random() % 4) s->flags_ec |= 0x80000;
            bits = game_random();
            const int32_t level = energies[bits % 8];
            fractions[i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
            levels[i] = energies[game_random() % 8]; wrecks[i] = wreck_values[game_random() % 8];
            timers5[i] = (int32_t)game_random(); timers11[i] = (int32_t)game_random();
            last[i] = (int32_t)(game_random() % 120);
            scores[i] = game_random();
            game->targeted[i] = (uint8_t)game_random();
        }
        const uint32_t pick = game_random();
        if (pick % 3 == 0) fractions[source] = source_fractions[pick >> 2 & 7];
        if (pick >> 5 & 1) fractions[target] = target_fractions[pick >> 6 & 7];
        if (pick >> 9 & 1) levels[target] = (int32_t)(99 + (pick >> 10) % 3);
        for (unsigned b = 0; b < sizeof tallies; ++b) tallies[b] = (uint8_t)game_random();
        for (unsigned b = 0; b < sizeof league; ++b) league[b] = (uint8_t)game_random();

        begin(); emit(38); emit(n);
        const CallbackRecord record_before = *record;
        Ship before[15]; Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        const int32_t source_fraction = fractions[source], target_fraction = fractions[target];
        uint32_t scores_before[15]; memcpy(scores_before, scores, sizeof scores_before);
        const ShipDamage damage = {game->racers, game->ships, count, walk_mode, &flags, challenge, phase,
                                   damage_target, control, fractions, levels, wrecks, timers5, timers11, last,
                                   damage_chase, sound, spatial, 0, 0};
        const ShipDrain drain = {.lap_slots = game->laps, .lap_length = lap_length, .targeted = game->targeted,
                                 .damage = &damage, .scores = scores, .tallies = tallies, .league = league};
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .speed_scale = speed_scale,
                                     .viewed = viewed, .countdown = ship_countdown(countdown_high, countdown_low),
                                     .sound = sound, .spatial = spatial, .drain = &drain};
        ship_drain_update(record, &weapons);
        const int32_t slots[2] = {spatial->slot[9][0], spatial->slot[9][1]};
        const uint32_t targets = (uint16_t)spatial->target[9][0] | (uint32_t)(uint16_t)spatial->target[9][1] << 16;
        const uint32_t currents = (uint16_t)spatial->current[9][0] | (uint32_t)(uint16_t)spatial->current[9][1] << 16;
        assert(record->callback == NULL && record->notify == NULL && record->section == NULL);
        emit((uint16_t)record->active);
        CallbackRecord a = *record; a.active = record_before.active;
        assert(callback_records_equal(&a, &record_before));
        for (unsigned i = 0; i < 15; ++i) emit(game->targeted[i]);
        const int32_t *arrays_after[] = {fractions, levels, wrecks, timers5, timers11, last};
        for (unsigned k = 0; k < 6; ++k)
            for (unsigned i = 0; i < 15; ++i) emit((uint32_t)arrays_after[k][i]);
        for (unsigned i = 0; i < 15; ++i) emit(scores[i]);
        for (unsigned b = 0; b < sizeof tallies; b += 4)
            emit(tallies[b] | (uint32_t)tallies[b + 1] << 8 | (uint32_t)tallies[b + 2] << 16 | (uint32_t)tallies[b + 3] << 24);
        for (unsigned b = 0; b < sizeof league; b += 4)
            emit(league[b] | (uint32_t)league[b + 1] << 8 | (uint32_t)league[b + 2] << 16 | (uint32_t)league[b + 3] << 24);
        for (unsigned j = 0; j < 15; ++j) {
            Ship sa = game->ships[j], sb = before[j];
            const uint32_t ship_words[] = {sa.speed, (uint16_t)sa.thrust_scalar, (uint16_t)sa.base_max_thrust,
                                           sa.flags, sa.flags_ec};
            for (unsigned k = 0; k < 5; ++k) emit(ship_words[k]);
            sa.speed = sb.speed; sa.thrust_scalar = sb.thrust_scalar; sa.base_max_thrust = sb.base_max_thrust;
            sa.flags = sb.flags; sa.flags_ec = sb.flags_ec;
            assert(!memcmp(&sa, &sb, sizeof sa));
            Racer ra = game->racers[j], rb = racers_before[j];
            const ShipRacerFeedback *f = &ra.feedback;
            const int32_t lanes[] = {f->enabled, f->request_value, f->request_priority,
                                     f->effect_value, f->effect_priority, f->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            assert(ra.f39c == damage_chase || ra.f39c == damage_other);
            emit(ra.f34c); emit(ra.f39c == damage_chase);
            ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        emit((uint32_t)slots[0]); emit((uint32_t)slots[1]); emit(targets); emit(currents);
        drain_swaps += (before[target].flags_ec & 0x20000) != 0;
        drain_stops += record->active == 0;
        const bool moved = fractions[source] != source_fraction || fractions[target] != target_fraction;
        drain_moves += moved; drain_running += moved && record->active != 0;
        drain_floors += source_fraction > 0 && source_fraction < 64 && fractions[source] == 0;
        drain_kills += memcmp(scores, scores_before, sizeof scores) != 0;
        snapshot(); ++drain_calls;
    }
}
/* Missile launchers 801587a8, 801589c0 and 80158cbc (and their aim
 * 80158388), appended after the drain update, 600 calls each: lives around
 * the countdown's zero with wrapping speed scales, pickup durations[11]
 * wrapping as halfwords, scene entries 17..31 free, partly taken (unknown_04
 * 1 against 0, 2 or 0xffff) or all taken, every thrust control with and
 * without the speed flag, wrapping physics shifts, every racer kind, and
 * ships on the 8 x 4 point grid's eight-section ring with full-word
 * velocities, side vectors (lateral_x/y/z) and some full-word positions. */
static unsigned missile_launch_calls, missile_launches[3], missile_launch_full[3], missile_launch_type_zero;
static void missile_launcher_cases(void)
{
    static const int32_t scales[] = {1,2,3,4,-1,0x10001,0xffff,0};
    static const int32_t shifts[] = {0,1,2,12,26,31,-6,INT32_MAX};
    static const int16_t lives[] = {1,2,3,4,5,0,-1,INT16_MAX,INT16_MIN,6};
    static const int32_t reflects[] = {30,0,-1,0x3333,0x7fffffff,13107};
    static const uint16_t not_one[] = {0,2,0xffff};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static const uint32_t addresses[3] = {0x801587a8, 0x801589c0, 0x80158cbc};
    for (unsigned n = 0; n < 1800; ++n) {
        const unsigned kind = n % 3;
        geometry_prepare(); memset(game, 0x5e, sizeof *game);
        for (unsigned p = 0; p < 32; ++p)
            game->points[p] = (TrackPoint){(int32_t)(p % 8) * 3000 - 10500 + (int32_t)(game_random() % 1000) - 500,
                                           (int32_t)(game_random() % 800) - 400,
                                           (int32_t)(p / 8) * 3000 - 4500 + (int32_t)(game_random() % 1000) - 500};
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            face->point[0] = (int16_t)(f % 32);
            face->point[1] = (int16_t)(game_random() % 32);
            const int16_t *normal = normals[game_random() % 8];
            face->normal = (Normal){normal[0], normal[1], normal[2]};
            face->flags = (uint8_t)((face->flags & ~1u) | (game_random() % 3 == 0));
        }
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *s = &ring[k];
            s->next = &ring[(k + 1) % 8]; s->prev = &ring[(k + 7) % 8]; s->branch = NULL;
            s->face = (int16_t)(k * 6);
            game->faces[k * 6 + game_random() % 3].flags |= 1;
            const TrackPoint *base = &game->points[k * 6 % 32];
            for (unsigned a = 0; a < 3; ++a)
                s->pos[a] = (int32_t)((uint32_t)(&base->vx)[a] + game_random() % 2000 - 1000);
        }
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        const int32_t speed_scale = game_random() % 3 ? (int32_t)(1 + game_random() % 4) : scales[game_random() % 8];
        const int32_t physics_shift = game_random() % 3 ? 2 : shifts[game_random() % 8];
        const int8_t mode = (int8_t)(game_random() % 4);
        const uint8_t speed_flag = (uint8_t[]){0,1,0x80,0}[game_random() % 4];
        const int32_t reflect = game_random() % 2 ? 30 : reflects[game_random() % 6];
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
        }
        const unsigned occupancy = game_random() % 8;
        for (unsigned i = 17; i < 32; ++i)
            game->entries[i].reserved = occupancy == 0 || (occupancy < 6 && game_random() % 2)
                                          ? 1 : not_one[game_random() % 3];
        CallbackRecord *record = &game->projectile;
        record->active = game_random() % 4 ? lives[game_random() % 10] : (int16_t)game_random();
        record->ship_index = (uint8_t)(game_random() % 15);
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = (uint8_t)game_random(); record->kind_data[1] = (uint8_t)game_random();
        record->scene_slot = (int16_t)game_random(); record->section = NULL;
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        for (unsigned i = 0; i < 15; ++i) {
            Ship *s = &game->ships[i];
            s->section = &ring[game_random() % 8];
            const TrackPoint *spot = &game->points[game_random() % 32];
            if (game_random() % 9 == 0)
                s->pos = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                                  (int32_t)game_random()};
            else
                s->pos = (VECTOR){spot->vx + (int32_t)(game_random() % 3000) - 1500,
                                  (int32_t)(game_random() % 1600) - 1100,
                                  spot->vz + (int32_t)(game_random() % 3000) - 1500, (int32_t)game_random()};
            s->vel = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                              (int32_t)game_random()};
            s->lateral_x = (int32_t)game_random(); s->lateral_y = (int32_t)game_random();
            s->lateral_z = (int32_t)game_random();
            for (unsigned a = 0; a < 3; ++a) {
                s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
                s->angle[a] = (int16_t)game_random();
            }
            const uint8_t *racer_kind = kinds[game_random() % 6];
            game->racers[i].control_type = racer_kind[0]; game->racers[i].participant_enabled = racer_kind[1];
        }
        geometry_begin(); emit(39); emit(n);
        CallbackRecord record_before = *record;
        SceneNodeEntry entries_before[92]; memcpy(entries_before, game->entries, sizeof entries_before);
        Ship before[15]; Section ring_before[8]; TrackFace faces_before[64]; TrackPoint points_before[32];
        Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(ring_before, ring, sizeof ring_before);
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        memcpy(racers_before, game->racers, sizeof racers_before);
        static void (*const launchers[3])(CallbackRecord *, const ShipWeapons *) = {
            ship_missile_launch, ship_missile_launch_minus, ship_missile_launch_plus};
        const ShipDamage damage = {.thrust_control = mode};
        const ShipMissile missile = {.damage = &damage, .circuit = &game->circuit, .gte = geometry_gte,
                                     .physics_shift = physics_shift};
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = INT32_MIN + (int32_t)k;
        durations[11] = reflect;
        record->callback = launchers[kind]; record->notify = NULL;
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .entries = game->entries,
                                     .speed_scale = speed_scale, .durations = durations,
                                     .speed_flag = speed_flag, .missile = &missile};
        launchers[kind](record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        assert(!memcmp(game->ships, before, sizeof before) && !memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        emit(callback); emit(notify);
        emit(record->section ? (uint32_t)(record->section - ring) : 0xffffffffu);
        emit((uint16_t)record->active); emit((uint16_t)record->floor_distance_or_wave_steps); emit((uint16_t)record->scene_slot);
        for (unsigned k = 0; k < 3; ++k) emit((uint32_t)record->dir[k]);
        emit((uint32_t)record->vel_x); emit((uint32_t)record->vel_y); emit((uint32_t)record->vel_z);
        for (unsigned k = 0; k < 3; ++k) emit((uint32_t)record->launch_heading[k]);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z);
        emit((uint16_t)record->angle_x | (uint32_t)(uint16_t)record->angle_y << 16);
        emit((uint16_t)record->angle_z);
        for (unsigned i = 17; i < 32; ++i) emit(game->entries[i].reserved);
        for (unsigned i = 0; i < 92; ++i) {
            SceneNodeEntry e = game->entries[i];
            if (i >= 17 && i < 32) e.reserved = entries_before[i].reserved;
            assert(!memcmp(&e, &entries_before[i], sizeof e));
        }
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        a.section = record_before.section; a.active = record_before.active; a.floor_distance_or_wave_steps = record_before.floor_distance_or_wave_steps;
        a.scene_slot = record_before.scene_slot;
        for (unsigned k = 0; k < 3; ++k) {
            a.dir[k] = record_before.dir[k]; a.launch_heading[k] = record_before.launch_heading[k];
        }
        a.vel_x = record_before.vel_x; a.vel_y = record_before.vel_y;
        a.vel_z = record_before.vel_z;
        a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        a.angle_x = record_before.angle_x; a.angle_y = record_before.angle_y; a.angle_z = record_before.angle_z;
        assert(callback_records_equal(&a, &record_before));
        if (callback == 0x80158fa4) {
            ++missile_launches[kind];
            missile_launch_full[kind] += occupancy == 0;
            missile_launch_type_zero += record->launch_heading[0] != 0 || record->launch_heading[1] != 0 ||
                                        record->launch_heading[2] != 0;
        } else {
            assert(callback == addresses[kind] && notify == 0);
        }
        geometry_snapshot(); ++missile_launch_calls;
    }
}
/* Targeted-missile launcher 80159aec, appended after the missile launchers:
 * lives around its threshold 5 with wrapping speed scales, durations[12]
 * wrapping as halfwords, scene entries 32..44 free, partly taken or all
 * taken, owner targets -1, 0..14 or other bytes in either position, side
 * modes 0, 1 and others, every thrust control with and without the speed
 * flag, wrapping physics shifts, every racer kind (type zero plays effect
 * 10), on the missile launchers' grid, ring and ships. */
static unsigned targeted_launch_calls, targeted_launches, targeted_launch_full, targeted_launch_consumed[2],
    targeted_launch_untargeted, targeted_launch_sides[3];
static void targeted_launcher_cases(void)
{
    static const int32_t scales[] = {1,2,3,4,-1,0x10001,0xffff,0};
    static const int32_t shifts[] = {0,1,2,12,26,31,-6,INT32_MAX};
    static const int16_t lives[] = {4,5,6,3,0,-1,INT16_MAX,INT16_MIN,1,7};
    static const int32_t reflects[] = {30,0,-1,0x3333,0x7fffffff,13107};
    static const uint16_t not_one[] = {0,2,0xffff};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365}};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static const int8_t targets[] = {-1,-1,-1,0,7,14,15,-2,0x7f,-128};
    for (unsigned n = 0; n < 1500; ++n) {
        geometry_prepare(); memset(game, 0x4d, sizeof *game);
        for (unsigned p = 0; p < 32; ++p)
            game->points[p] = (TrackPoint){(int32_t)(p % 8) * 3000 - 10500 + (int32_t)(game_random() % 1000) - 500,
                                           (int32_t)(game_random() % 800) - 400,
                                           (int32_t)(p / 8) * 3000 - 4500 + (int32_t)(game_random() % 1000) - 500};
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            face->point[0] = (int16_t)(f % 32);
            face->point[1] = (int16_t)(game_random() % 32);
            const int16_t *normal = normals[game_random() % 8];
            face->normal = (Normal){normal[0], normal[1], normal[2]};
            face->flags = (uint8_t)((face->flags & ~1u) | (game_random() % 3 == 0));
        }
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *s = &ring[k];
            s->next = &ring[(k + 1) % 8]; s->prev = &ring[(k + 7) % 8]; s->branch = NULL;
            s->face = (int16_t)(k * 6);
            game->faces[k * 6 + game_random() % 3].flags |= 1;
            const TrackPoint *base = &game->points[k * 6 % 32];
            for (unsigned a = 0; a < 3; ++a)
                s->pos[a] = (int32_t)((uint32_t)(&base->vx)[a] + game_random() % 2000 - 1000);
        }
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        const int32_t speed_scale = game_random() % 3 ? (int32_t)(1 + game_random() % 4) : scales[game_random() % 8];
        const int32_t physics_shift = game_random() % 3 ? 2 : shifts[game_random() % 8];
        const int8_t mode = (int8_t)(game_random() % 4);
        const uint8_t speed_flag = (uint8_t[]){0,1,0x80,0}[game_random() % 4];
        const int32_t reflect = game_random() % 2 ? 30 : reflects[game_random() % 6];
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
        }
        const unsigned occupancy = game_random() % 8;
        for (unsigned i = 32; i < 45; ++i)
            game->entries[i].reserved = occupancy == 0 || (occupancy < 6 && game_random() % 2)
                                          ? 1 : not_one[game_random() % 3];
        CallbackRecord *record = &game->projectile;
        record->active = game_random() % 4 ? lives[game_random() % 10] : (int16_t)game_random();
        record->ship_index = (uint8_t)(game_random() % 15);
        record->floor_distance_or_wave_steps = (int16_t)game_random();
        record->kind_data[0] = game_random() % 4 ? (uint8_t)(game_random() % 3) : (uint8_t)game_random(); record->kind_data[1] = (uint8_t)game_random();
        record->scene_slot = (int16_t)game_random(); record->section = NULL;
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        for (unsigned i = 0; i < 15; ++i) {
            Ship *s = &game->ships[i];
            s->section = &ring[game_random() % 8];
            const TrackPoint *spot = &game->points[game_random() % 32];
            if (game_random() % 9 == 0)
                s->pos = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                                  (int32_t)game_random()};
            else
                s->pos = (VECTOR){spot->vx + (int32_t)(game_random() % 3000) - 1500,
                                  (int32_t)(game_random() % 1600) - 1100,
                                  spot->vz + (int32_t)(game_random() % 3000) - 1500, (int32_t)game_random()};
            s->vel = (VECTOR){(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                              (int32_t)game_random()};
            s->lateral_x = (int32_t)game_random(); s->lateral_y = (int32_t)game_random();
            s->lateral_z = (int32_t)game_random();
            for (unsigned a = 0; a < 3; ++a) {
                s->dir[a] = (int32_t)(game_random() % 8192) - 4096;
                s->angle[a] = (int16_t)game_random();
            }
            s->target[0] = targets[game_random() % 10]; s->target[1] = targets[game_random() % 10];
            const uint8_t *racer_kind = kinds[game_random() % 6];
            game->racers[i].control_type = racer_kind[0]; game->racers[i].participant_enabled = racer_kind[1];
        }
        geometry_begin(); emit(40); emit(n);
        CallbackRecord record_before = *record;
        SceneNodeEntry entries_before[92]; memcpy(entries_before, game->entries, sizeof entries_before);
        Ship before[15]; Section ring_before[8]; TrackFace faces_before[64]; TrackPoint points_before[32];
        Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(ring_before, ring, sizeof ring_before);
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        memcpy(racers_before, game->racers, sizeof racers_before);
        const ShipDamage damage = {.thrust_control = mode};
        const ShipMissile missile = {.damage = &damage, .circuit = &game->circuit, .gte = geometry_gte,
                                     .physics_shift = physics_shift};
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = INT32_MIN + (int32_t)k;
        durations[12] = reflect;
        record->callback = ship_targeted_missile_launch; record->notify = NULL;
        const ShipWeapons weapons = {.ships = game->ships, .racers = game->racers, .entries = game->entries,
                                     .speed_scale = speed_scale, .durations = durations,
                                     .speed_flag = speed_flag, .sound = sound, .spatial = spatial,
                                     .missile = &missile};
        ship_targeted_missile_launch(record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        for (unsigned j = 0; j < 15; ++j) {
            Ship s = game->ships[j]; s.target[0] = before[j].target[0]; s.target[1] = before[j].target[1];
            assert(!memcmp(&s, &before[j], sizeof s));
        }
        assert(!memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        emit(callback); emit(notify);
        emit(record->section ? (uint32_t)(record->section - ring) : 0xffffffffu);
        emit((uint16_t)record->active); emit((uint16_t)record->floor_distance_or_wave_steps); emit((uint16_t)record->scene_slot);
        for (unsigned k = 0; k < 3; ++k) emit((uint32_t)record->dir[k]);
        emit((uint32_t)record->vel_x); emit((uint32_t)record->vel_y); emit((uint32_t)record->vel_z);
        for (unsigned k = 0; k < 3; ++k) emit((uint32_t)record->launch_heading[k]);
        emit((uint32_t)record->x); emit((uint32_t)record->y); emit((uint32_t)record->z);
        emit((uint16_t)record->angle_x | (uint32_t)(uint16_t)record->angle_y << 16);
        emit((uint16_t)record->angle_z);
        for (unsigned i = 32; i < 45; ++i) emit(game->entries[i].reserved);
        emit(record->target_ship);
        for (unsigned j = 0; j < 15; ++j) emit((uint8_t)game->ships[j].target[0] | (uint32_t)(uint8_t)game->ships[j].target[1] << 8);
        for (unsigned i = 0; i < 92; ++i) {
            SceneNodeEntry e = game->entries[i];
            if (i >= 32 && i < 45) e.reserved = entries_before[i].reserved;
            assert(!memcmp(&e, &entries_before[i], sizeof e));
        }
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        a.section = record_before.section; a.active = record_before.active; a.floor_distance_or_wave_steps = record_before.floor_distance_or_wave_steps;
        a.scene_slot = record_before.scene_slot;
        for (unsigned k = 0; k < 3; ++k) {
            a.dir[k] = record_before.dir[k]; a.launch_heading[k] = record_before.launch_heading[k];
        }
        a.vel_x = record_before.vel_x; a.vel_y = record_before.vel_y;
        a.vel_z = record_before.vel_z;
        a.x = record_before.x; a.y = record_before.y; a.z = record_before.z;
        a.angle_x = record_before.angle_x; a.angle_y = record_before.angle_y; a.angle_z = record_before.angle_z;
        a.target_ship = record_before.target_ship;
        assert(callback_records_equal(&a, &record_before));
        if (callback == 0x8015a45c) {
            const Ship *owner = &before[record_before.ship_index];
            ++targeted_launches;
            targeted_launch_full += occupancy == 0;
            ++targeted_launch_sides[record->kind_data[0] < 2 ? record->kind_data[0] : 2];
            if (owner->target[0] != -1) ++targeted_launch_consumed[0];
            else if (owner->target[1] != -1) ++targeted_launch_consumed[1];
            else ++targeted_launch_untargeted;
        } else {
            assert(callback == 0x80159aec && notify == 0);
        }
        geometry_snapshot(); ++targeted_launch_calls;
    }
}
/* The gate hazard launcher 8014d964 on scene entry 1's transform. The
 * reference also builds its unread FT4 packets (Position.retail_quad_scratch) from
 * the texture records it indexes by the two texture indices; those bytes stay
 * out of the capture. Faces whose basis would divide by zero are redrawn:
 * the zero-length abort has its own smoke. */
enum { GATE_TRANSFORM = 0x80076000, GATE_TEXTURES = 0x80076100 };
static unsigned gate_launch_calls, gate_launch_flag2, gate_launch_wide, gate_launch_negative,
    gate_launch_wrapped;
static bool gate_face_degenerate(const TrackPoint *points, const TrackFace *face)
{
    if (face->point[1] == face->point[2] || face->point[1] == face->point[3] ||
        face->point[2] == face->point[3])
        return true;
    const TrackPoint *one = &points[face->point[1]], *two = &points[face->point[2]],
                     *three = &points[face->point[3]];
    const uint32_t d[3] = {(uint32_t)one->vx - (uint32_t)two->vx, (uint32_t)one->vy - (uint32_t)two->vy,
                           (uint32_t)one->vz - (uint32_t)two->vz};
    if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] == 0) return true;
    /* 8014d4b4's two normals shift the differences right by 5 first. */
    const int32_t a[3] = {(int32_t)d[0] >> 5, (int32_t)d[1] >> 5, (int32_t)d[2] >> 5};
    const int32_t b[3] = {(int32_t)((uint32_t)three->vx - (uint32_t)two->vx) >> 5,
                          (int32_t)((uint32_t)three->vy - (uint32_t)two->vy) >> 5,
                          (int32_t)((uint32_t)three->vz - (uint32_t)two->vz) >> 5};
    const uint32_t x = (uint32_t)a[1] * (uint32_t)b[2] - (uint32_t)a[2] * (uint32_t)b[1];
    const uint32_t y = (uint32_t)a[2] * (uint32_t)b[0] - (uint32_t)a[0] * (uint32_t)b[2];
    const uint32_t z = (uint32_t)a[0] * (uint32_t)b[1] - (uint32_t)a[1] * (uint32_t)b[0];
    const uint32_t sum = x * x + y * y + z * z;
    return sum == 0 || sum == 0xffffffffu || (!a[0] && !a[1] && !a[2]);
}
static void gate_launcher_cases(void)
{
    for (unsigned n = 0; n < 1200; ++n) {
        geometry_prepare(); memset(game, 0x4f, sizeof *game);
        const unsigned kind = n % 8;
        const int32_t spread = kind == 5 ? 40000 : 6000;
        for (unsigned p = 0; p < 32; ++p)
            game->points[p] = (TrackPoint){hazard_coordinate(kind == 3, spread), hazard_coordinate(kind == 3, spread),
                                           hazard_coordinate(kind == 3, spread)};
        for (unsigned f = 0; f < 64; ++f) {
            TrackFace *face = &game->faces[f];
            for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
            for (unsigned k = 0; k < 4; ++k) face->point[k] = (int16_t)(game_random() % 32);
            face->flags = (uint8_t)((face->flags & ~1u) | (f >= 56 || game_random() % 3 == 0));
        }
        Section *sections = game->hazard_sections;
        for (unsigned k = 0; k < 4; ++k) {
            sections[k].next = &sections[(k + 1) % 4];
            sections[k].face = (int16_t)(game_random() % 51);
            for (unsigned a = 0; a < 3; ++a) sections[k].pos[a] = hazard_coordinate(false, 20000);
        }
        game->circuit = (Circuit){32, 64, 4, game->points, game->faces, sections, 0, 0, {0}};
        CallbackRecord *record = &game->projectile;
        record->active = (int16_t)game_random(); record->ship_index = (uint8_t)game_random();
        record->floor_distance_or_wave_steps = (int16_t)game_random(); record->scene_slot = (int16_t)game_random();
        record->kind_data[0] = n % 4 ? (uint8_t)game_random() : (uint8_t)(game_random() & ~2u);
        record->kind_data[1] = (uint8_t)game_random();
        record->section = &sections[game_random() % 4];
        (void)seed_heading_words(record, true);
        record->vel_x = (int32_t)game_random(); record->vel_y = (int32_t)game_random();
        record->vel_z = (int32_t)game_random(); record->pos_pad = (int32_t)game_random();
        record->x = (int32_t)game_random(); record->y = (int32_t)game_random(); record->z = (int32_t)game_random();
        record->angle_x = (int16_t)game_random(); record->angle_y = (int16_t)game_random();
        record->angle_z = (int16_t)game_random(); record->target_ship = (uint8_t)game_random();
        record->kind = (uint8_t)game_random();
        skip_retail_callback_draws();
        unsigned lead = (unsigned)record->section->face;
        while (!(game->faces[lead].flags & 1)) ++lead;
        if (record->kind_data[0] & 2) ++lead;
        TrackFace *face = &game->faces[lead];
        if (kind == 6) {
            /* Near the wrap: a 65536 + k difference squares to a small sum.
             * The y/z offsets keep (p1 - p2) >> 5 off a single axis, where
             * 8014d4b4's third column would square 2^18 to a wrapped 0. */
            const TrackPoint *base = &game->points[face->point[2] = (int16_t)(game_random() % 16)];
            face->point[1] = (int16_t)(16 + game_random() % 16);
            const uint32_t step = 65536u + game_random() % 40u + 1u;
            const int32_t rise = (int32_t)(64 + game_random() % 1937);
            const int32_t side = (int32_t)(64 + game_random() % 1937);
            game->points[face->point[1]] = (TrackPoint){(int32_t)((uint32_t)base->vx + step), base->vy + rise,
                                                        base->vz + side};
        }
        unsigned tries = 0;
        while (gate_face_degenerate(game->points, face)) {
            assert(++tries < 100);
            face->point[3] = (int16_t)(game_random() % 32);
            if (kind != 6) { face->point[1] = (int16_t)(game_random() % 32); face->point[2] = (int16_t)(game_random() % 32); }
        }
        Position *gate = &game->gate;
        for (unsigned b = 0; b < sizeof *gate; ++b) ((uint8_t *)gate)[b] = (uint8_t)game_random();
        for (unsigned k = 0; k < 2; ++k) {
            const int16_t index = (int16_t)(game_random() % 8);
            memcpy(gate->texture_indices_or_position_base + 2 * k, &index, 2);
        }
        uint8_t textures[8][0x28];
        for (unsigned t = 0; t < 8; ++t)
            for (unsigned b = 0; b < sizeof textures[t]; ++b) textures[t][b] = (uint8_t)game_random();
        TransformObject *transform = &game->gate_transform;
        int16_t *const halfwords[9] = {&transform->local_m00, &transform->local_m01, &transform->local_m02,
                                       &transform->local_m10, &transform->local_m11, &transform->local_m12,
                                       &transform->local_m20, &transform->local_m21, &transform->local_m22};
        for (unsigned k = 0; k < 9; ++k) *halfwords[k] = (int16_t)game_random();
        for (unsigned k = 0; k < 2; ++k) transform->local_basis_pad[k] = (uint8_t)game_random();
        transform->local_tx = (int32_t)game_random(); transform->local_ty = (int32_t)game_random();
        transform->local_tz = (int32_t)game_random();
        for (unsigned k = 0; k < sizeof transform->cached_transform; ++k) transform->cached_transform[k] = (uint8_t)game_random();
        transform->transform_dirty = (int16_t)game_random();
        for (unsigned k = 0; k < 2; ++k) transform->dirty_pad[k] = (uint8_t)game_random();
        transform->parent = NULL;
        transform->unknown_48 = (int32_t)game_random(); transform->unknown_4c = (int32_t)game_random();
        for (unsigned i = 0; i < 92; ++i) {
            game->entries[i].reserved = (uint16_t)game_random();
            game->entries[i].unknown_06 = (int16_t)game_random();
            game->entries[i].node = &game->nodes[i];
        }
        game->nodes[1].transform = transform;

        const TrackPoint *one = &game->points[face->point[1]], *two = &game->points[face->point[2]];
        const uint32_t d[3] = {(uint32_t)one->vx - (uint32_t)two->vx, (uint32_t)one->vy - (uint32_t)two->vy,
                               (uint32_t)one->vz - (uint32_t)two->vz};
        gate_launch_negative += (int32_t)(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) < 0;
        gate_launch_wrapped += kind == 6; gate_launch_wide += kind == 3;
        gate_launch_flag2 += (record->kind_data[0] & 2) != 0;

        geometry_begin(); emit(41); emit(n);
        CallbackRecord record_before = *record;
        TransformObject transform_before = *transform;
        Position gate_before = *gate;
        SceneNodeEntry entries_before[92]; memcpy(entries_before, game->entries, sizeof entries_before);
        Section sections_before[4]; memcpy(sections_before, sections, sizeof sections_before);
        TrackFace faces_before[64]; TrackPoint points_before[32];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        (void)textures;
        const ShipGateHazard hazard = {.gate = gate, .circuit = &game->circuit, .gte = geometry_gte};
        const ShipWeapons weapons = {.entries = game->entries, .gate_hazard = &hazard};
        record->callback = ship_gate_hazard_launch; record->notify = NULL;
        ship_gate_hazard_launch(record, &weapons);
        const uint32_t callback = hook_address(record->callback), notify = hook_address(record->notify);
        assert(!memcmp(gate->retail_quad_scratch, gate_before.retail_quad_scratch, sizeof gate->retail_quad_scratch));
        assert(!memcmp(sections, sections_before, sizeof sections_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        emit(callback); emit(notify);
        /* As for 8014df60: the grid pass's padding halfword before target
         * stays out of the capture. */
        uint8_t gate_bytes[sizeof *gate];
        memcpy(gate_bytes, gate, sizeof gate_bytes);
        memset(gate_bytes + 0x4fa, 0, 2);
        for (size_t b = offsetof(Position, normal); b + 4 <= sizeof gate_bytes; b += 4) {
            uint32_t word; memcpy(&word, gate_bytes + b, 4); emit(word);
        }
        for (unsigned k = 0; k < 9; ++k) emit((uint16_t)*halfwords[k]);
        const TransformObject *t = transform, *tb = &transform_before;
        assert(!memcmp(t->local_basis_pad, tb->local_basis_pad, sizeof t->local_basis_pad) && t->local_tx == tb->local_tx &&
               t->local_ty == tb->local_ty && t->local_tz == tb->local_tz &&
               !memcmp(t->cached_transform, tb->cached_transform, sizeof t->cached_transform) && t->transform_dirty == tb->transform_dirty &&
               !memcmp(t->dirty_pad, tb->dirty_pad, sizeof t->dirty_pad) && t->parent == NULL &&
               t->unknown_48 == tb->unknown_48 && t->unknown_4c == tb->unknown_4c);
        for (unsigned i = 0; i < 92; ++i) assert(!memcmp(&game->entries[i], &entries_before[i], sizeof entries_before[i]));
        CallbackRecord a = *record;
        a.callback = record_before.callback = NULL; a.notify = record_before.notify = NULL;
        assert(callback_records_equal(&a, &record_before));
        assert(callback == 0x8014df60 && notify == 0x8015b9d0);
        geometry_snapshot(); ++gate_launch_calls;
    }
}
static unsigned install_calls, install_direct, install_records, install_full, install_runout, install_type8_kept,
                install_autopilot;
static void install_autopilot_hook(void) { abort(); }
static void pickup_install_cases(void)
{
    static const int16_t occupied[] = {1, -1, 600, INT16_MIN, INT16_MAX, 6, 0x100};
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static const int32_t fixed[] = {10, 25, 6, 30, 0, -1, 0x3333, 0x7fffffff, 13107, 0x10000};
    static const uint8_t type8s[] = {0, 0, 1, 0x80};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare(); memset(game, 0x4b, sizeof *game);
        const unsigned free_mode = game_random() % 6;
        const unsigned free_count = 1 + game_random() % 5;
        for (unsigned i = 0; i < 31; ++i) {
            CallbackRecord *r = &game->weapons[i];
            r->section = NULL; r->callback = NULL; r->notify = NULL;
            bool free_slot = true;
            if (free_mode == 1 || free_mode == 3) free_slot = false;
            else if (free_mode == 2) free_slot = game_random() % 10 == 0;
            else if (free_mode >= 4) free_slot = game_random() % 2 == 0;
            r->active = free_slot ? 0 : occupied[game_random() % 7];
            r->ship_index = (uint8_t)game_random(); r->kind = (uint8_t)game_random();
            r->kind_data[0] = (uint8_t)game_random(); r->kind_data[1] = (uint8_t)game_random();
        }
        if (free_mode == 3)
            for (unsigned k = 0; k < free_count; ++k) game->weapons[game_random() % 30].active = 0;
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j];
            s->handler = NULL; s->section = NULL; s->last_section = NULL;
            s->update_displacement = (int16_t)game_random(); s->speed_cap = (uint16_t)game_random();
            s->speed = (uint16_t)game_random(); s->boost = (int16_t)game_random();
            s->yaw_bias = (int16_t)game_random(); s->autopilot_time_left = (int16_t)game_random();
            s->pickup = (uint8_t)game_random();
            const uint8_t *racer_kind = kinds[game_random() % 6];
            game->racers[j].control_type = racer_kind[0]; game->racers[j].participant_enabled = racer_kind[1];
        }
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) {
            const bool small = game_random() % 2;
            const uint32_t draw = game_random();
            durations[k] = small ? (int32_t)(1 + draw % 40) : game_random() % 3 ? fixed[draw % 10] : (int32_t)draw;
        }
        const uint8_t type8 = type8s[game_random() % 4];
        const int32_t index = (int32_t)(game_random() % 15);
        const unsigned ship_slot = game_random() % 4 ? (unsigned)index : game_random() % 15;
        const bool direct = n % 8 == 7;
        const uint8_t pickup = game_random() % 8 ? (uint8_t)(game_random() % 17) : (uint8_t)game_random();
        const uint32_t upper = game_random() % 4 ? 0 : game_random() << 8;
        Ship *ship = &game->ships[ship_slot];
        unsigned free_before = 0;
        for (unsigned i = 0; i < 30; ++i) free_before += game->weapons[i].active == 0;

        geometry_begin(); emit(42); emit(n);
        Ship before[15]; Racer racers_before[15]; CallbackRecord weapons_before[31];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(weapons_before, game->weapons, sizeof weapons_before);
        uint32_t callbacks[31], notifies[31], handlers[15];
        (void)upper;
        const ShipWeapons weapons = {.records = game->weapons, .ships = game->ships, .racers = game->racers,
                                     .durations = durations, .sound = sound, .spatial = spatial};
        const ShipPickupInstall in = {.weapons = &weapons, .type8_taken = &type8,
                                      .autopilot = install_autopilot_hook};
        if (direct) ship_pickup_install(ship, index, pickup, &in);
        else ship_pickup_fire(ship, index, pickup, &in);
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        for (unsigned i = 0; i < 31; ++i) {
            callbacks[i] = hook_address(game->weapons[i].callback);
            notifies[i] = hook_address(game->weapons[i].notify);
            game->weapons[i].callback = NULL; game->weapons[i].notify = NULL;
        }
        for (unsigned j = 0; j < 15; ++j) {
            assert(game->ships[j].handler == NULL || game->ships[j].handler == install_autopilot_hook);
            handlers[j] = game->ships[j].handler ? 0x800e2d00u : 0;
            game->ships[j].handler = NULL;
        }
        unsigned written = 0;
        for (unsigned i = 0; i < 31; ++i) {
            CallbackRecord *r = &game->weapons[i];
            emit(callbacks[i]); emit(notifies[i]);
            emit((uint16_t)r->active | (uint32_t)r->ship_index << 16 | (uint32_t)r->kind << 24);
            emit(r->kind_data[0]);
            written += callbacks[i] != 0;
            CallbackRecord a = *r;
            a.active = weapons_before[i].active; a.ship_index = weapons_before[i].ship_index;
            a.kind = weapons_before[i].kind; a.kind_data[0] = weapons_before[i].kind_data[0];
            assert(callback_records_equal(&a, &weapons_before[i]));
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j];
            emit(handlers[j]);
            emit(s->speed | (uint32_t)(uint16_t)s->boost << 16);
            emit((uint16_t)s->yaw_bias | (uint32_t)(uint16_t)s->autopilot_time_left << 16);
            emit(s->pickup);
            Ship a = *s;
            a.speed = before[j].speed; a.boost = before[j].boost; a.yaw_bias = before[j].yaw_bias;
            a.autopilot_time_left = before[j].autopilot_time_left; a.pickup = before[j].pickup;
            assert(!memcmp(&a, &before[j], sizeof a));
        }
        ++install_calls; install_direct += direct; install_records += written;
        install_full += free_before == 0;
        install_type8_kept += pickup == 8 && type8 && free_before > 0;
        install_runout += (pickup == 6 || pickup == 7) && written > 0 && ship->pickup == before[ship_slot].pickup;
        install_autopilot += handlers[ship_slot] != 0;
        geometry_snapshot();
    }
    assert(install_direct && install_records && install_full && install_runout && install_type8_kept &&
           install_autopilot);
}
/* Pickup buttons, tag 43: 8014bddc directly, 8011c3a4, 8011c4a8, or 8011c3a4
 * then 8011c4a8 as 80119d50 calls them, by n % 4. */
static unsigned button_calls, button_cancels, button_installs, button_blocked, button_drops, button_redraws,
                button_cancel_found;
static void pickup_button_cases(void)
{
    static const uint8_t kinds[][2] = {{0,1},{0,1},{0,0},{0,2},{1,1},{0x41,1}};
    static const uint8_t record_kinds[] = {2, 3, 5, 9, 11, 2, 3, 5, 9, 11, 1, 4, 13, 0};
    static const int16_t lives[] = {0, 0, 1, -1, 600, INT16_MIN, INT16_MAX, 6};
    static const uint32_t ec_bits[] = {0, 0, 0x10000, 0x20000, 0x30000, 0x8000, 0x40000, 0x80000, 0xc0000};
    static const uint8_t pickups[] = {0, 0, 15, 15, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 16};
    static const uint8_t reserved_values[] = {0, 0, 1, 255};
    static const uint8_t redraws[] = {0, 1, 1, 0x80};
    static const int32_t viewed_values[] = {0, 14, -1, 15};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare(); memset(game, 0x5a, sizeof *game);
        const unsigned mode = n % 4;
        const int32_t index = (int32_t)(game_random() % 15);
        const unsigned ship_slot = game_random() % 4 ? (unsigned)index : game_random() % 15;
        const bool owned = game_random() % 3 != 0;
        for (unsigned i = 0; i < 31; ++i) {
            CallbackRecord *r = &game->weapons[i];
            r->section = NULL; r->callback = NULL; r->notify = NULL;
            r->active = lives[game_random() % 8];
            const bool own = owned && game_random() % 3 != 0;
            r->ship_index = own ? (uint8_t)index : (uint8_t)(index + 1 + (int32_t)(game_random() % 200));
            r->kind = record_kinds[game_random() % 14];
            r->kind_data[0] = (uint8_t)(game_random() % 15); r->kind_data[1] = (uint8_t)game_random();
        }
        /* The scan's end: only record 29 (half the time) and the 31st record,
         * which no scan reaches, are owned and cancellable. */
        if (owned && game_random() % 5 == 0) {
            static const uint8_t cancellable[] = {2, 3, 5, 9, 11};
            for (unsigned i = 0; i < 29; ++i)
                if (game->weapons[i].ship_index == (uint8_t)index) game->weapons[i].ship_index = (uint8_t)(index + 1);
            for (unsigned i = 29; i < 31; ++i) {
                CallbackRecord *r = &game->weapons[i];
                r->active = (int16_t)(1 + game_random() % 100);
                r->ship_index = i == 30 || game_random() % 2 ? (uint8_t)index : (uint8_t)(index + 1);
                r->kind = cancellable[game_random() % 5];
            }
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j];
            s->handler = NULL; s->section = NULL; s->last_section = NULL;
            s->flags = game_random() & ~0x4000u;
            if (game_random() % 3 == 0) s->flags |= 0x4000;
            s->flags_ec = game_random() & ~0xf8000u;
            s->flags_ec |= ec_bits[game_random() % 9];
            if (game_random() % 4 == 0) s->flags_ec |= 0x8000;
            s->speed = (uint16_t)game_random(); s->boost = (int16_t)game_random();
            s->yaw_bias = (int16_t)game_random(); s->autopilot_time_left = (int16_t)game_random();
            s->pickup = pickups[game_random() % 19];
            s->last_rolled_pickup = (uint8_t)(game_random() % 17);
            s->pickup_trigger_down_held = (uint8_t)game_random();
            s->ship_index = game_random() % 4 ? (uint8_t)j : (uint8_t)(game_random() % 15);
            const uint8_t *racer_kind = kinds[game_random() % 6];
            game->racers[j].control_type = racer_kind[0]; game->racers[j].participant_enabled = racer_kind[1];
            game->targeted[j] = (uint8_t)game_random();
        }
        uint32_t held = game_random() & ~0x2040u;
        if (game_random() % 2) held |= 0x2000;
        if (game_random() % 2) held |= 0x40;
        uint32_t pressed = game_random() & ~0xa000u;
        if (game_random() % 2) pressed |= 0x2000;
        if (game_random() % 2) pressed |= 0x8000;
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = (int32_t)(1 + game_random() % 40);
        const uint32_t random_low = game_random();
        const uint32_t random_high = game_random();
        int32_t rng = (int32_t)(random_low ^ random_high << 17);
        if (rng == 0) rng = 1;
        uint8_t reserved = reserved_values[game_random() % 4];
        const int32_t four_blocked = game_random() % 3 ? 0 : 0x10000;
        const uint8_t type8 = (uint8_t)(game_random() % 2);
        const uint8_t redraw = redraws[game_random() % 4];
        const int32_t viewed = game_random() % 2 ? index : viewed_values[game_random() % 4];
        const uint8_t countdown_low = (uint8_t)(game_random() % 3), countdown_high = (uint8_t)(game_random() % 3);
        static const unsigned rows[] = {5, 8, 9, 11};
        for (unsigned k = 0; k < 4; ++k)
            for (unsigned col = 0; col < 2; ++col) {
                spatial->slot[rows[k]][col] = game_random() % 3 ? (int32_t)(game_random() % 24) : -1;
                spatial->target[rows[k]][col] = (int16_t)game_random();
                spatial->current[rows[k]][col] = (int16_t)game_random();
            }

        geometry_begin(); emit(43); emit(n);
        Ship before[15]; Racer racers_before[15]; CallbackRecord weapons_before[31];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(weapons_before, game->weapons, sizeof weapons_before);
        uint32_t callbacks[31], notifies[31], handlers[15], found = 0;
        const ShipDrain drain = {.targeted = game->targeted};
        const ShipWeapons weapons = {.records = game->weapons, .ships = game->ships, .racers = game->racers,
                                     .durations = durations, .sound = sound, .spatial = spatial,
                                     .viewed = viewed, .drain = &drain,
                                     .countdown = ship_countdown(countdown_high, countdown_low)};
        const ShipPickupButtons in = {.install = {.weapons = &weapons, .type8_taken = &type8,
                                                  .autopilot = install_autopilot_hook},
                                      .random = &rng, .four_reserved = &reserved,
                                      .four_blocked = four_blocked, .redraw = redraw};
        const ControlState control = {.flags = held, .pressed_flags = pressed};
        Ship *ship = &game->ships[ship_slot];
        if (mode == 0) found = (uint32_t)ship_pickup_cancel(index, &weapons);
        if (mode & 1) ship_pickup_trigger(ship, index, &control, &in);
        if (mode >= 2) ship_pickup_discard(ship, index, &control, &in);
        assert(!memcmp(game->racers, racers_before, sizeof racers_before));
        for (unsigned i = 0; i < 31; ++i) {
            callbacks[i] = hook_address(game->weapons[i].callback);
            notifies[i] = hook_address(game->weapons[i].notify);
            game->weapons[i].callback = NULL; game->weapons[i].notify = NULL;
        }
        for (unsigned j = 0; j < 15; ++j) {
            assert(game->ships[j].handler == NULL || game->ships[j].handler == install_autopilot_hook);
            handlers[j] = game->ships[j].handler ? 0x800e2d00u : 0;
            game->ships[j].handler = NULL;
        }
        emit(found); emit((uint32_t)rng); emit(reserved);
        unsigned cancels = 0, installs = 0;
        for (unsigned i = 0; i < 31; ++i) {
            CallbackRecord *r = &game->weapons[i];
            emit(callbacks[i]); emit(notifies[i]);
            emit((uint16_t)r->active | (uint32_t)r->ship_index << 16 | (uint32_t)r->kind << 24);
            emit(r->kind_data[0]);
            cancels += weapons_before[i].active > 0 && r->active == 0;
            installs += callbacks[i] != 0;
            CallbackRecord a = *r;
            a.active = weapons_before[i].active; a.ship_index = weapons_before[i].ship_index;
            a.kind = weapons_before[i].kind; a.kind_data[0] = weapons_before[i].kind_data[0];
            assert(callback_records_equal(&a, &weapons_before[i]));
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j];
            emit(handlers[j]); emit(s->flags); emit(s->flags_ec);
            emit(s->pickup | (uint32_t)s->last_rolled_pickup << 8 | (uint32_t)s->pickup_trigger_down_held << 16);
            emit(s->speed | (uint32_t)(uint16_t)s->boost << 16);
            emit((uint16_t)s->yaw_bias | (uint32_t)(uint16_t)s->autopilot_time_left << 16);
            emit(game->targeted[j]);
            Ship a = *s;
            a.flags = before[j].flags; a.flags_ec = before[j].flags_ec; a.pickup = before[j].pickup;
            a.last_rolled_pickup = before[j].last_rolled_pickup;
            a.pickup_trigger_down_held = before[j].pickup_trigger_down_held;
            a.speed = before[j].speed; a.boost = before[j].boost; a.yaw_bias = before[j].yaw_bias;
            a.autopilot_time_left = before[j].autopilot_time_left;
            assert(!memcmp(&a, &before[j], sizeof a));
        }
        const Ship *b = &before[ship_slot];
        const bool fires = (mode & 1) && (((pressed & 0x2000) && b->pickup != 0) ||
                                          ((held & 0x2000) && b->pickup == 15));
        ++button_calls; button_cancels += cancels; button_installs += installs;
        button_cancel_found += found;
        button_blocked += fires && ((b->flags & 0x4000) || (b->flags_ec & 0x30000));
        button_drops += mode == 2 && (pressed & 0x8000) && cancels == 0 && b->pickup != 0;
        button_redraws += redraw && (mode >= 2 ? (pressed & 0x8000) != 0 : fires && !(b->flags & 0x4000) &&
                                                                         !(b->flags_ec & 0x30000));
        geometry_snapshot();
    }
    assert(button_cancels && button_installs && button_blocked && button_drops && button_redraws &&
           button_cancel_found);
}
/* Surface contact 800ec654, appended after the pickup buttons: contacts
 * around 0, 1, 30 and 31 and wrapping extremes; unit and full-range face
 * normals, plus a zero normal that leaves y near the -0x3e80 clamp; wreck
 * counters around 0; both DAT_8018ae94 states; and the gate hazard's speed
 * scales and physics shifts plus 12 and 20 (shift counts 16..31). */
static unsigned contact_calls, contact_ignored, contact_pushes, contact_wrecked, contact_hits, contact_second,
                contact_clamped, contact_raised, contact_near_clamp;
static void surface_contact_cases(void)
{
    static const int32_t contacts[] = {INT32_MIN, -0x10000, -4096, -300, -31, -2, -1, 0, 0, 1, 1, 2, 15, 29,
                                       30, 30, 31, 31, 32, 4096, INT32_MAX};
    static const int32_t speed_scales[] = {1,2,3,4,1,2,-1,0x7fffffff,-2,-300};
    static const int32_t shifts[] = {0,1,2,3,4,5,12,20,26,31,32,-1,INT32_MAX};
    static const int32_t wreck_values[] = {-1, -1, 0, 1, 2, INT32_MIN, INT32_MAX};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365},{0,0,0}};
    static const uint32_t seconds[] = {1, 0x10000, 0x80000000u};
    static const int32_t vertical[] = {0, 1, 3, 4, -1, -0x3e81, -0x3e80, -0x3e7f, 0x7fffffff, INT32_MIN};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare(); memset(game, 0x6c, sizeof *game);
        const bool two = n & 1, wide = n % 16 == 5;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        const uint32_t second = two ? seconds[game_random() % 3] : 0;
        const int32_t speed_scale = speed_scales[game_random() % 10];
        const int32_t physics_shift = shifts[game_random() % 13];
        const int32_t contact = n % 11 == 0 ? (int32_t)game_random() : contacts[game_random() % 21];
        int32_t wrecks[15];
        for (unsigned j = 0; j < 15; ++j)
            wrecks[j] = n % 13 == 0 ? (int32_t)game_random() : wreck_values[game_random() % 7];
        const unsigned slot = n % 15, f = game_random() % 64;
        TrackFace *face = &game->faces[f];
        for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
        if (n % 5) {
            const int16_t *normal = normals[game_random() % 9];
            const int16_t sign = game_random() % 2 ? -1 : 1;
            face->normal = (Normal){(int16_t)(sign * normal[0]), (int16_t)(sign * normal[1]),
                                    (int16_t)(sign * normal[2])};
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *ship = &game->ships[j];
            ship->handler = NULL; ship->section = NULL; ship->last_section = NULL;
            ship->pos = (VECTOR){hazard_coordinate(wide, 20000), hazard_coordinate(wide, 2000),
                                 hazard_coordinate(wide, 20000), (int32_t)game_random()};
            ship->vel = (VECTOR){hazard_coordinate(wide, 100000), hazard_coordinate(wide, 100000),
                                 hazard_coordinate(wide, 100000), (int32_t)game_random()};
            if (game_random() % 4 == 0) ship->vel.vy = vertical[game_random() % 10];
            ship->ship_index = game_random() % 4 ? (uint8_t)j : (uint8_t)(game_random() % 15);
            ShipRacerFeedback *feedback = &game->racers[j].feedback;
            feedback->enabled = (int32_t)(game_random() & 1);
            feedback->request_value = (int32_t)game_random(); feedback->request_priority = (int32_t)game_random();
            feedback->effect_value = game_random() % 3 ? (int32_t)(0x7ffe + game_random() % 4) : (int32_t)game_random();
            feedback->effect_priority = (int32_t)(game_random() % 4) - 1;
            feedback->effect_payload = (int32_t)game_random();
        }

        geometry_begin(); emit(44); emit(n);
        Ship before[15]; Racer racers_before[15]; TrackFace faces_before[64];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(faces_before, game->faces, sizeof faces_before);
        const ShipSurfaceContact in = {game->racers, wrecks, sound, spatial,
                                       &input->cameras[input->geometry.selected[0]],
                                       second ? &input->cameras[input->geometry.selected[1]] : NULL,
                                       speed_scale, physics_shift};
        ship_surface_contact(&game->ships[slot], face, contact, &in);
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        for (unsigned j = 0; j < 15; ++j) {
            Ship a = game->ships[j];
            emit((uint32_t)a.vel.vx); emit((uint32_t)a.vel.vy); emit((uint32_t)a.vel.vz);
            a.vel.vx = before[j].vel.vx; a.vel.vy = before[j].vel.vy; a.vel.vz = before[j].vel.vz;
            assert(!memcmp(&a, &before[j], sizeof a));
            const ShipRacerFeedback *fb = &game->racers[j].feedback;
            const int32_t lanes[] = {fb->enabled, fb->request_value, fb->request_priority,
                                     fb->effect_value, fb->effect_priority, fb->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            Racer ra = game->racers[j], rb = racers_before[j];
            ra.feedback = rb.feedback;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        const Ship *ship = &game->ships[slot], *was = &before[slot];
        ++contact_calls;
        contact_ignored += contact >= 31;
        contact_pushes += contact > 0 && contact < 31;
        contact_wrecked += contact > 0 && contact < 31 && wrecks[was->ship_index] > 0;
        contact_hits += contact <= 0; contact_second += contact <= 0 && two;
        contact_clamped += contact <= 0 && ship->vel.vy == -0x3e80;
        contact_raised += contact <= 0 && was->vel.vy > 0;
        contact_near_clamp += contact <= 0 && was->vel.vy == -0x3e81 && !face->normal.vy;
        geometry_snapshot();
    }
    assert(contact_ignored && contact_pushes && contact_wrecked && contact_hits && contact_second &&
           contact_clamped && contact_raised && contact_near_clamp);
}
/* Wall hit 800eac7c and wall scrape 800eb158, appended after the surface
 * contact, alternating: response modes 2, 0, 1 and others; distances around
 * the -50 and -150 clamps, zero and wrapping extremes; spins around zero;
 * speeds around the scrape's 900 turn cap (5600..5607 reach it exactly);
 * unit, full-range and zero normals; flags_ec bit 1 both ways; full-range
 * and moderate positions, velocities and directions; damage inputs as for
 * the mine update; debris rings with masks 127, 15, 0 and 31 at any index;
 * and one or two cameras. */
static unsigned wall_calls, wall_responses, wall_clamped, wall_capped, wall_quiet, wall_wrecks;
/* The world shared by the wall tests: the racers and ships, the damage
 * inputs (as for the mine update), the debris ring and the response mode. */
typedef struct {
    bool two;
    int32_t mode, walk_mode, challenge, phase, target;
    uint16_t count;
    int8_t control;
    RaceFlags flags;
    DebrisRing debris;
    uint32_t random;
    /* fractions, levels, wrecks and the 5, 11 and last timers */
    int32_t arrays[6][15];
    Ship before[15];
    Racer racers_before[15];
    DebrisRecord debris_before[128];
    int32_t debris_index_before, wrecks_before[15];
} WallWorld;
static void wall_damage_draw(WallWorld *w, unsigned n)
{
    w->count = (uint16_t)(n % 29 == 0 ? 0 : n % 13 == 0 ? 1 + game_random() % 14 : 15);
    w->walk_mode = n % 11 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
    memset(&w->flags, 0xc4, sizeof w->flags);
    w->flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
    w->flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
    w->challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
    w->phase = (int32_t[]){1,6,7,8}[game_random() % 4];
    w->target = (int32_t)(game_random() % 16) - 1;
    w->control = (int8_t)((int32_t)(game_random() % 7) - 1);
}
static void wall_debris_draw(WallWorld *w, unsigned n, const int32_t masks[4])
{
    for (unsigned b = 0; b < sizeof game->missile_debris; ++b) ((uint8_t *)game->missile_debris)[b] = (uint8_t)game_random();
    w->debris = (DebrisRing){.mask = masks[game_random() % 4], .records = game->missile_debris};
    w->debris.index = n % 19 == 0 ? (int32_t)game_random() : (int32_t)(game_random() % 128);
    (void)game_random(); /* Retired retail +0x08's draw keeps the sequence. */
    w->random = game_random();
}
static void wall_racers_draw(WallWorld *w, unsigned n, bool wide)
{
    static const uint16_t speeds[] = {5599,5600,5607,5608,5615,0,0xffff,63,64};
    static const int32_t energies[] = {0,10,0x4b,0x4c,80,99,100,101};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    for (unsigned i = 0; i < 15; ++i) {
        Racer *r = &game->racers[i];
        uint32_t bits = game_random();
        r->control_type = (uint8_t)(bits % 3 == 2 ? 0x41 : bits % 3);
        r->participant_enabled = (uint8_t)(bits >> 4 & 1 ? 1 : bits >> 5 & 3);
        r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
        r->f34c = game_random(); r->f39c = damage_other;
        r->feedback = (ShipRacerFeedback){(int32_t)(game_random() & 1), (int32_t)game_random(),
            (int32_t)game_random(), (int32_t)(game_random() % 0x20000), (int32_t)(game_random() % 4) - 1,
            (int32_t)game_random()};
        Ship *s = &game->ships[i];
        s->handler = NULL; s->section = NULL; s->last_section = NULL;
        s->pos = (VECTOR){hazard_coordinate(wide, 20000), hazard_coordinate(wide, 2000),
                          hazard_coordinate(wide, 20000), (int32_t)game_random()};
        s->vel = (VECTOR){hazard_coordinate(wide, 100000), hazard_coordinate(wide, 100000),
                          hazard_coordinate(wide, 100000), (int32_t)game_random()};
        for (unsigned a = 0; a < 3; ++a) {
            s->dir[a] = wide ? (int32_t)game_random() : (int32_t)(game_random() % 8192) - 4096;
            s->rate[a] = (int16_t)game_random();
        }
        s->speed = n % 3 ? speeds[game_random() % 9] : (uint16_t)game_random();
        s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
        s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
        s->cls = (uint8_t)(game_random() % 8);
        s->flags = game_random() & ~0x4000u;
        if (game_random() % 4 == 0) s->flags |= 0x4000;
        s->flags_ec = game_random() & ~(1u | 0x8000u | 0x10000u);
        if (game_random() % 2) s->flags_ec |= 1;
        if (game_random() % 6 == 0) s->flags_ec |= 0x8000;
        if (game_random() % 4 == 0) s->flags_ec |= 0x10000;
        s->ship_index = game_random() % 4 ? (uint8_t)i : (uint8_t)(game_random() % 15);
        bits = game_random();
        const int32_t level = energies[bits % 8];
        w->arrays[0][i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
        w->arrays[1][i] = energies[game_random() % 8]; w->arrays[2][i] = wreck_values[game_random() % 8];
        w->arrays[3][i] = (int32_t)game_random(); w->arrays[4][i] = (int32_t)game_random();
        w->arrays[5][i] = (int32_t)(game_random() % 120);
    }
}
static void wall_begin(WallWorld *w, uint32_t tag, unsigned n)
{
    geometry_begin(); emit(tag); emit(n);
    memcpy(w->before, game->ships, sizeof w->before);
    memcpy(w->racers_before, game->racers, sizeof w->racers_before);
    memcpy(w->debris_before, game->missile_debris, sizeof w->debris_before);
    w->debris_index_before = w->debris.index;
    memcpy(w->wrecks_before, w->arrays[2], sizeof w->wrecks_before);
}
static ShipDamage wall_damage(WallWorld *w)
{
    return (ShipDamage){game->racers, game->ships, w->count, w->walk_mode, &w->flags, w->challenge, w->phase,
                        w->target, w->control, w->arrays[0], w->arrays[1], w->arrays[2], w->arrays[3],
                        w->arrays[4], w->arrays[5], damage_chase, sound, spatial, 0, 0};
}
static void wall_capture(const WallWorld *w)
{
    emit(w->random); emit((uint32_t)w->debris.index);
    for (unsigned i = 0; i < 128; ++i) {
        if (i > (uint32_t)w->debris.mask) {
            assert(!memcmp(&game->missile_debris[i], &w->debris_before[i], sizeof w->debris_before[i]));
            continue;
        }
        uint32_t words[12]; memcpy(words, &game->missile_debris[i], sizeof words);
        for (unsigned k = 0; k < 12; ++k) emit(words[k]);
    }
    for (unsigned k = 0; k < 6; ++k)
        for (unsigned i = 0; i < 15; ++i) emit((uint32_t)w->arrays[k][i]);
    for (unsigned j = 0; j < 15; ++j) {
        Ship sa = game->ships[j], sb = w->before[j];
        const uint32_t ship_words[] = {(uint32_t)sa.pos.vx, (uint32_t)sa.pos.vy, (uint32_t)sa.pos.vz,
            (uint32_t)sa.vel.vx, (uint32_t)sa.vel.vy, (uint32_t)sa.vel.vz, (uint16_t)sa.rate[0],
            sa.speed, (uint16_t)sa.thrust_scalar, sa.flags, sa.flags_ec};
        for (unsigned k = 0; k < 11; ++k) emit(ship_words[k]);
        sa.pos = sb.pos; sa.vel = sb.vel; sa.rate[0] = sb.rate[0]; sa.speed = sb.speed;
        sa.thrust_scalar = sb.thrust_scalar; sa.flags = sb.flags; sa.flags_ec = sb.flags_ec;
        assert(!memcmp(&sa, &sb, sizeof sa));
        Racer ra = game->racers[j], rb = w->racers_before[j];
        const ShipRacerFeedback *fb = &ra.feedback;
        const int32_t lanes[] = {fb->enabled, fb->request_value, fb->request_priority,
                                 fb->effect_value, fb->effect_priority, fb->effect_payload};
        for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
        assert(ra.f39c == damage_chase || ra.f39c == damage_other);
        emit(ra.f34c); emit(ra.f39c == damage_chase);
        ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
        assert(!memcmp(&ra, &rb, sizeof ra));
    }
}
static void wall_cameras_draw(WallWorld *w, unsigned n)
{
    w->two = n >> 1 & 1;
    input->geometry.selected[0] = (int32_t)(n >> 2 & 1); input->geometry.selected[1] = (int32_t)(n >> 3 & 1);
    for (unsigned i = 0; i < 2; ++i) {
        input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
        input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
        input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
        input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
    }
}
static const int32_t wall_modes[] = {2,2,2,0,1,3,-1,2};
static void wall_response_cases(void)
{
    static const int32_t distances[] = {-151,-150,-149,-51,-50,-49,-100,0,1,-1,49,300,-300,-0x10000,
                                        INT32_MIN,INT32_MAX,-0x4000001,0x4000000};
    static const int32_t spins[] = {1,0,-1,INT32_MIN,INT32_MAX,2};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365},{0,0,0}};
    static const int32_t masks[] = {127,15,0,31};
    static WallWorld w;
    for (unsigned n = 0; n < 2400; ++n) {
        const bool scrape = n & 1;
        geometry_prepare(); memset(game, 0x3b, sizeof *game);
        const bool wide = n % 16 == 7;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        const int32_t distance = n % 9 == 4 ? (int32_t)game_random() : distances[game_random() % 18];
        const int32_t spin = spins[game_random() % 6];
        wall_damage_draw(&w, n);
        const unsigned slot = n / 2 % 15, f = game_random() % 64;
        TrackFace *face = &game->faces[f];
        for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
        if (n % 5) {
            const int16_t *normal = normals[game_random() % 9];
            const int16_t sign = game_random() % 2 ? -1 : 1;
            face->normal = (Normal){(int16_t)(sign * normal[0]), (int16_t)(sign * normal[1]),
                                    (int16_t)(sign * normal[2])};
        }
        const VECTOR position = {(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                                 (int32_t)game_random()};
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);

        wall_begin(&w, 45, n);
        TrackFace faces_before[64];
        memcpy(faces_before, game->faces, sizeof faces_before);
        const ShipDamage damage = wall_damage(&w);
        const ShipWallResponse in = {&damage, &input->cameras[input->geometry.selected[0]],
                                     w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                     w.mode, &w.debris, &w.random, false};
        if (scrape)
            ship_wall_scrape(&game->ships[slot], face, NULL, spin, distance, &in);
        else
            ship_wall_hit(&game->ships[slot], face, spin, distance, position, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        wall_capture(&w);
        assert(w.debris.index == (scrape ? (int32_t)(((uint32_t)w.debris_index_before + 8u) & (uint32_t)w.debris.mask)
                                         : w.debris_index_before));
        const Ship *was = &w.before[slot];
        const int32_t strength = (int32_t)(0u - (uint32_t)distance);
        ++wall_calls;
        wall_responses += w.mode == 2;
        wall_clamped += w.mode == 2 && (strength < 50 || strength > 150);
        wall_capped += scrape && w.mode == 2 && (was->speed >> 3) + 200 > 900;
        wall_quiet += (was->flags_ec & 1) != 0;
        wall_wrecks += w.arrays[2][was->ship_index] != w.wrecks_before[was->ship_index];
        geometry_snapshot();
    }
    assert(wall_responses && wall_clamped && wall_capped && wall_quiet && wall_wrecks);
}
/* Wall contact pass 800ecb6c over a planar strip: 16 columns of two
 * points make 15 quads, face i using quad i % 15 with point[0..1] its top
 * edge and point[2..3] its bottom edge, so 800eaa04's corner order goes
 * round the quad (every ninth case scrambles the corners and may keep random
 * normals). Faces 0..59 take random flag bits and 60..63 none, and a flag-1
 * face is forced within 8 faces of the section's first, so every walk ends
 * inside the 64 faces. The side and nose probes sit near the plane, inside or
 * just outside a quad. */
enum { WALL_PROBES = 0x80077000 };
static const int16_t strip_normals[][3] = {{4096,0,0},{0,0,4096},{2896,0,2896},{-2896,0,2896},{0,4096,0}};
static const int8_t strip_along[][3] = {{0,0,1},{1,0,0},{1,0,-1},{1,0,1},{1,0,0}};
static const int8_t strip_up[][3] = {{0,1,0},{0,1,0},{0,1,0},{0,1,0},{0,0,1}};
typedef struct {
    unsigned orientation;
    int32_t sign, width, height, base[3];
} WallStrip;
static void wall_strip_points(const WallStrip *strip)
{
    const int8_t *along = strip_along[strip->orientation], *up = strip_up[strip->orientation];
    for (int32_t k = 0; k < 16; ++k)
        for (int32_t row = 0; row < 2; ++row)
            game->points[2 * k + row] = (TrackPoint){
                strip->base[0] + along[0] * strip->width * k + up[0] * strip->height * (1 - row),
                strip->base[1] + along[1] * strip->width * k + up[1] * strip->height * (1 - row),
                strip->base[2] + along[2] * strip->width * k + up[2] * strip->height * (1 - row)};
}
static void wall_strip_faces(const WallStrip *strip, bool scrambled)
{
    const int16_t *normal = strip_normals[strip->orientation];
    for (unsigned f = 0; f < 64; ++f) {
        TrackFace *face = &game->faces[f];
        for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
        const int16_t q = (int16_t)(f % 15);
        const int16_t corners[4] = {(int16_t)(2 * q), (int16_t)(2 * q + 2), (int16_t)(2 * q + 1),
                                    (int16_t)(2 * q + 3)};
        for (unsigned k = 0; k < 4; ++k)
            face->point[k] = scrambled ? (int16_t)(game_random() % 32) : corners[k];
        if (!scrambled || game_random() % 2)
            face->normal = (Normal){(int16_t)(strip->sign * normal[0]), (int16_t)(strip->sign * normal[1]),
                                    (int16_t)(strip->sign * normal[2])};
        face->flags = (uint8_t)((face->flags & ~1u) | (f < 60 && game_random() % 3 == 0));
    }
}
/* A point at quad q's (u, v), depth along the face normal. */
static VECTOR wall_strip_at(const WallStrip *strip, int32_t q, int32_t u, int32_t v, int32_t depth, int32_t pad)
{
    const int8_t *along = strip_along[strip->orientation], *up = strip_up[strip->orientation];
    const int16_t *normal = strip_normals[strip->orientation];
    int32_t c[3];
    for (unsigned a = 0; a < 3; ++a)
        c[a] = strip->base[a] + along[a] * (strip->width * q + u) + up[a] * v + strip->sign * normal[a] * depth / 4096;
    return (VECTOR){c[0], c[1], c[2], pad};
}
static void wall_substep_cases(void)
{
    geometry_prepare();
    memset(game, 0, sizeof *game);
    const WallStrip strip = {.sign = 1, .width = 1000, .height = 1000};
    wall_strip_points(&strip);
    wall_strip_faces(&strip, false);
    game->faces[0].flags = 0;
    game->faces[1].flags = 1;
    const Circuit circuit = {32, 64, 1, game->points, game->faces, game->sections, 0, 0, {0}};
    const Section section = {.face_count = 3, .pos = {0, 0, -1000}};
    const VECTOR probe[] = {{100,500,500,0}, {200,500,500,0}, {-5,500,500,0}, {100,500,500,0}};
    WallWorld w = {0};
    const ShipDamage damage = wall_damage(&w);
    ShipWallImpact impacts[2] = {0};
    int16_t levels[2] = {0};
    ShipWallContact in = {.response = {.damage = &damage, .substepped = true}, .circuit = &circuit,
                          .levels = levels, .gte = geometry_gte, .impacts = impacts};
    Ship *ship = game->ships;
    for (unsigned n = 2; n <= 8; ++n) {
        /* Separate on the last substep, but pay the side kick only at
         * the PAL boundary. The other ship has no accumulated travel. */
        memset(impacts, 0, sizeof impacts);
        const ShipMotionStep end = {n, n - 1};
        in.now = ship_motion_time(10 * n, end);
        ship->vel = (VECTOR){-800,0,3200,0};
        ship->pos = probe[0];
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        assert(ship->pos.vx == 106 && ship->vel.vx == -800 && ship->vel.vz == 3200);
        in.now = ship_motion_time(10 * n + 1, (ShipMotionStep){n, 0});
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        assert(ship->vel.vx == 3296 && ship->vel.vz == 3200);
        ship->vel.vx = -800;
        for (unsigned step = 1; step < n; ++step) {
            in.now = ship_motion_time(10 * n + 1, (ShipMotionStep){n, step});
            ship->pos = probe[0];
            assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
            assert(ship->pos.vx > probe[0].vx + 5 && ship->pos.vz == probe[0].vz);
            assert(ship->vel.vx == -800);
        }
        ship->ship_index = 1;
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        assert(ship->vel.vx == -800);
        ship->ship_index = 0;
        ship->vel.vx = -800;
        in.now = ship_motion_time(10 * n + 2, (ShipMotionStep){n, 0});
        ship->pos = probe[0];
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        const int depth = 5 + 6 * (n + 1);
        assert(ship->vel.vx == -800 + (depth > 40 ? 4096 * depth / 120 : 4096));
        assert(ship->pos.vx == 106 && ship->pos.vz == 500);
    }

    /* Crossing a seam must not rearm the first face. */
    const Section other = {.face = 15, .face_count = 3, .pos = {0, 0, -1000}};
    game->faces[15].flags = 0;
    game->faces[16].flags = 1;
    memset(impacts, 0, sizeof impacts);
    ship->vel.vx = -9000;
    assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1 && ship->vel.vx == 0);
    in.now += SHIP_MOTION_UNITS / 8;
    ship->vel.vx = -9000;
    assert(ship_wall_contact(ship, probe, &other, 1, &in) == 1 && ship->vel.vx == 0);
    in.now += SHIP_MOTION_UNITS / 8;
    ship->vel.vx = -9000;
    assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1 && ship->vel.vx == -9000);

    const VECTOR nose[] = {{100,500,500,0}, {-10,500,500,0}, {15,500,500,0}, {25,500,500,0}};
    w.debris = (DebrisRing){.mask = 127, .records = game->missile_debris};
    in.response.first = &input->cameras[0];
    in.response.debris = &w.debris;
    in.response.random = &w.random;
    in.response.mode = 2;
    /* Projected nose crossing during a slide: the side still touches,
     * but the nose is clear and the normal kick can arrest the drift. */
    const VECTOR grazing[] = {{100,500,500,0}, {3,500,500,0}, {-5,500,500,0}, {100,500,500,0}};
    memset(impacts, 0, sizeof impacts);
    in.now = 90 * SHIP_MOTION_UNITS;
    ship->vel.vx = -800;
    assert(ship_wall_contact(ship, grazing, &section, 1, &in) == 1);
    in.now += SHIP_MOTION_UNITS;
    ship->vel.vx = -4096;
    assert(ship_wall_contact(ship, grazing, &section, 1, &in) == 1);
    assert(ship->vel.vx == 0 && w.debris.index == 0);
    const VECTOR clear[] = {{110,500,500,0}, {13,500,500,0}, {5,500,500,0}, {110,500,500,0}};
    in.now += SHIP_MOTION_UNITS;
    ship->vel.vx = -5000;
    assert(ship_wall_contact(ship, clear, &section, 1, &in) == 0);
    assert(ship->vel.vx == -5000 && w.debris.index == 0);
    in.now += SHIP_MOTION_UNITS;
    assert(ship_wall_contact(ship, grazing, &section, 1, &in) == 1);
    assert(ship->vel.vx == -904 && w.debris.index == 0);
    memset(impacts, 0, sizeof impacts);
    /* Eight real 10-unit contacts during the next 40 ms give the same
     * second kick as one 80-unit scrape, without an 80-unit correction.
     * One velocity unit above the 128-unit boundary uses immediate hits. */
    for (unsigned step = 0; step <= 8; ++step) {
        in.now = ship_motion_time(100 + step / 8, (ShipMotionStep){8, step % 8});
        ship->pos = nose[0];
        ship->vel = (VECTOR){-8193,0,0,0};
        assert(ship_wall_contact(ship, nose, &section, 1, &in) == 1);
        assert(ship->pos.vx == 111);
        assert(ship->vel.vx == (step == 0 ? -2112 : step == 8 ? 0 : -8193));
        assert(w.debris.index == (step == 8 ? 16 : 8));
    }

    /* Match one PAL step of longitudinal recovery, including an 8x to
     * 4x transition halfway through the response. */
    Section track = section;
    track.prev = track.next = &track;
    const Ship launch = {.section = &track, .pos = {502,500,500,0}, .dir = {-4096,0,0},
                         .vel = {-16384,0,0,0}, .flags = 0x20, .skip_ground_angles = 1,
                         .mass = 140, .base_drag_divisor = 500, .ground_response_divisor = 10};
    ShipPhysics physics = {.wall = in, .surface = {.racers = game->racers, .wrecks = w.arrays[2],
                           .speed_scale = 1, .physics_shift = 0}};
    physics.wall.response.substepped = false;
    *ship = launch;
    ship_physics_step(ship, (ShipDrive){0}, &physics);
    const int32_t pal = ship->vel.vx;
    for (unsigned n = 2; n <= 8; ++n) {
        memset(impacts, 0, sizeof impacts);
        *ship = launch;
        for (unsigned i = 0; i < n; ++i) {
            physics.surface.step = (ShipMotionStep){n, i};
            physics.wall.now = ship_motion_time(110, physics.surface.step);
            ship_physics_step(ship, (ShipDrive){0}, &physics);
        }
        assert(abs(ship->vel.vx - pal) <= 8);
    }
    memset(impacts, 0, sizeof impacts);
    *ship = launch;
    for (unsigned i = 0; i < 6; ++i) {
        physics.surface.step = i < 4 ? (ShipMotionStep){8, i + 4} : (ShipMotionStep){4, i - 4};
        physics.wall.now = ship_motion_time(i < 4 ? 117 : 118, physics.surface.step);
        ship_physics_step(ship, (ShipDrive){0}, &physics);
    }
    assert(abs(ship->vel.vx - pal) <= 8);

    /* Break nose contact just before the next response. The next shallow
     * hit must not inherit the travel blocked by the previous scrape. */
    physics.surface.step = (ShipMotionStep){8, 3};
    physics.wall.now = ship_motion_time(118, physics.surface.step);
    ship->pos.vx = 1000;
    ship_physics_step(ship, (ShipDrive){0}, &physics);
    in.now = ship_motion_time(118, (ShipMotionStep){4, 2});
    ship->vel.vx = -8193;
    assert(ship_wall_contact(ship, nose, &track, 1, &in) == 1);
    assert(ship->vel.vx == -2112);
}

static void track_substep_cases(void)
{
    geometry_prepare();
    memset(game, 0, sizeof *game);
    WallWorld world = {0};
    const ShipDamage damage = wall_damage(&world);
    const Circuit circuit = {32, 64, 3, game->points, game->faces, game->sections, 0, 0, {0}};
    game->points[0].vz = 1024;
    Section *track = game->sections + 1;
    track->prev = track - 1;
    track->next = track + 1;
    track->next->pos[2] = 2048;
    track->face_count = 2;
    ShipTrackMotion motion = {0};
    ShipPhysics physics = {
        .wall = {.response = {.damage = &damage}, .circuit = &circuit, .gte = geometry_gte},
        .surface = {.racers = game->racers, .wrecks = world.arrays[2], .sound = sound, .spatial = spatial,
                    .first = input->cameras, .speed_scale = 2, .physics_shift = 1},
        .track_motion = &motion,
    };
    const Ship flying = {.section = track, .last_section = track, .pos = {0,-260,0,0},
                         .dir = {0,0,4096}, .vel = {0,0,20480,0}, .flags = 0x20,
                         .mass = 140, .base_drag_divisor = 500, .ground_response_divisor = 10};
    enum { FLOOR, PAD, STRONG_PAD, REVERSE_EXIT };
    for (int event = FLOOR; event <= REVERSE_EXIT; ++event) {
        Ship start = flying;
        const bool pad = event == PAD || event == STRONG_PAD;
        physics.strong_pads = event == STRONG_PAD;
        track->prev->flags = event == REVERSE_EXIT ? 2 : 0;
        if (event == REVERSE_EXIT) start.dir[2] = -4096;
        if (event == FLOOR) {
            start.pos.vy = 4;
            start.vel.vy = 2880;
            start.hover_force_coefficient = 30;
        }
        game->faces[0] = game->faces[1] = (TrackFace){
            .point = {0,1,1,0}, .normal = {0,-4096,0}, .flags = pad ? 0x21 : 1,
        };
        Ship pal = start;
        physics.surface.step = (ShipMotionStep){0};
        ship_physics_step(&pal, (ShipDrive){0}, &physics);
        for (unsigned n = 2; n <= 8; ++n) {
            /* Enter on the last substep: the response must start now, not
             * one tick later or twice on opposite sides of phase zero. */
            Ship ship = start;
            motion = (ShipTrackMotion){0};
            for (unsigned i = 0; i < n; ++i) {
                const unsigned step = n - 1 + i;
                physics.surface.step = (ShipMotionStep){n, step % n};
                physics.wall.now = ship_motion_time(10 + step / n, physics.surface.step);
                const int32_t z = ship.pos.vz;
                ship_physics_step(&ship, (ShipDrive){0}, &physics);
                assert(ship.pos.vz > z);
                if (!i && pad) {
                    assert(ship.vel.vz == pal.vel.vz && ship.vel.vy == pal.vel.vy);
                    game->faces[0].flags = game->faces[1].flags = 1;
                }
                if (!i && event == FLOOR) assert(ship.vel.vy < 0 && ship.vel.vz < start.vel.vz);
            }
            if (pad) game->faces[0].flags = game->faces[1].flags = 0x21;
            assert(ship.pos.vz == pal.pos.vz && ship.vel.vz == pal.vel.vz);
            assert(ship.pos.vy == pal.pos.vy && ship.vel.vy == pal.vel.vy);
            if (pad) {
                /* Returning to a pad after exactly 40 ms earns a second
                 * full pulse, even when the first began just before phase zero. */
                Ship next = pal;
                physics.surface.step = (ShipMotionStep){0};
                ship_physics_step(&next, (ShipDrive){0}, &physics);
                physics.surface.step = (ShipMotionStep){n, n - 1};
                physics.wall.now = ship_motion_time(11, physics.surface.step);
                ship_physics_step(&ship, (ShipDrive){0}, &physics);
                assert(ship.vel.vz == next.vel.vz && ship.vel.vy == next.vel.vy);
            }
        }
    }
    track->prev->flags = 0;
    for (int height = 1; height <= 30; ++height) {
        game->faces[0].flags = game->faces[1].flags = 0x21;
        Ship pal = flying;
        pal.pos.vy = -height;
        Ship ship = pal;
        physics.surface.step = (ShipMotionStep){0};
        ship_physics_step(&pal, (ShipDrive){0}, &physics);
        motion = (ShipTrackMotion){0};
        for (unsigned phase = 0; phase < 8; ++phase) {
            physics.surface.step = (ShipMotionStep){8, phase};
            physics.wall.now = ship_motion_time(20, physics.surface.step);
            ship_physics_step(&ship, (ShipDrive){0}, &physics);
            assert(ship.vel.vy == pal.vel.vy);
        }
    }

    /* Start a pad, floor hit or jump at 8x. Change rate at the frame
     * boundary and hit a different surface before the first timer expires. */
    for (int event = FLOOR; event <= REVERSE_EXIT; ++event) {
        Ship ship = flying;
        motion = (ShipTrackMotion){0};
        track->prev->flags = event == REVERSE_EXIT ? 2 : 0;
        game->faces[0].flags = game->faces[1].flags = event == PAD || event == STRONG_PAD ? 0x21 : 1;
        if (event == REVERSE_EXIT) ship.dir[2] = -4096;
        physics.strong_pads = event == STRONG_PAD;
        if (event == FLOOR) ship.pos.vy = 4;
        physics.surface.step = (ShipMotionStep){8, 4};
        physics.wall.now = ship_motion_time(21, physics.surface.step);
        ship_physics_step(&ship, (ShipDrive){0}, &physics);
        const int32_t speed = ship.vel.vz;
        if (event == REVERSE_EXIT) {
            assert(speed == 32768);
            ship.dir[2] = 4096;
        }
        physics.surface.step = (ShipMotionStep){4, 0};
        physics.wall.now = ship_motion_time(22, physics.surface.step);
        Ship throttle = ship, braking = ship;
        ship_physics_step(&throttle, (ShipDrive){.thrust = 1024}, &physics);
        ship_physics_step(&braking, (ShipDrive){.brakes = {256, 256}}, &physics);
        assert(throttle.vel.vz > speed && braking.vel.vz < speed);

        game->faces[0].flags = game->faces[1].flags = 0x21;
        ship.pos.vy = 4;
        ship.vel.vy = 2880;
        ship_physics_step(&ship, (ShipDrive){0}, &physics);
        /* The jump hasn't consumed either event. The other starts have
         * consumed exactly one. A landing removes 1/8 after the pad kick. */
        const int32_t boosted = speed + (event == FLOOR || event == REVERSE_EXIT ? 2048 * 77 / 64 : 0);
        if (event == FLOOR) {
            assert(ship.vel.vy == 2880 && ship.vel.vz == boosted);
        } else {
            assert(ship.vel.vy < 0 && ship.vel.vz == boosted - (boosted >> 3));
        }
        const VECTOR after = ship.vel;
        physics.surface.step.phase = 1;
        physics.wall.now = ship_motion_time(22, physics.surface.step);
        ship.pos.vy = 4;
        ship_physics_step(&ship, (ShipDrive){0}, &physics);
        assert(ship.vel.vy == after.vy && ship.vel.vz == after.vz);
    }
    for (unsigned n = 2; n <= 8; ++n) {
        Ship ship = flying;
        ship.right_airbrake = 256;
        uint32_t buttons = 0x800;
        int left = 0, right = 0;
        for (unsigned phase = 0; phase < n; ++phase) {
            const ShipBrakePressure p = ship_airbrakes_step(&ship, &buttons, 0, (ShipMotionStep){n, phase});
            left += p.left;
            right += p.right;
        }
        assert(ship.left_airbrake == 38 && ship.right_airbrake == 218);
        assert(abs(left - 38 * (int)n) <= (int)n && abs(right - 218 * (int)n) <= (int)n);
        buttons = 0;
        const ShipBrakePressure p = ship_airbrakes_step(&ship, &buttons, 40, (ShipMotionStep){n, 0});
        assert(p.left == 40 && ship.left_airbrake == 40);
    }
}

static unsigned pass_calls, pass_results[3], pass_gated, pass_near_gate, pass_alternate, pass_all, pass_scrapes,
    pass_softs;
static void wall_contact_cases(void)
{
    /* -0x7ff7 is the lowest count that the start (at most 9) cannot wrap
     * into a scan past the 64 faces. */
    static const int16_t face_counts[] = {-0x7ff7,-1,0,1,2,3,4,5,6,7,8,12,20,24};
    static const uint8_t tracks[] = {16,19,22,0,15,17,21,23};
    static const int16_t level_values[] = {0,99,100,101,150,199,200,201,-1,INT16_MAX,INT16_MIN};
    static const int32_t masks[] = {127,15,31,63};
    static WallWorld w;
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x5d, sizeof *game);
        const bool wide = n % 16 == 9;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        wall_damage_draw(&w, n);
        w.flags.height_gate = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);
        WallStrip strip;
        strip.orientation = game_random() % 5;
        const unsigned slot = game_random() % 15;
        strip.sign = game_random() % 2 ? -1 : 1;
        strip.width = (int32_t[]){400,1000,3000}[game_random() % 3];
        strip.height = (int32_t[]){300,1500}[game_random() % 2];
        const int32_t mode = (int32_t[]){1,0,1,2,-1}[game_random() % 5];
        const uint8_t track = tracks[game_random() % 8];
        int16_t levels[2];
        for (unsigned i = 0; i < 2; ++i) levels[i] = level_values[game_random() % 11];
        for (unsigned a = 0; a < 3; ++a) strip.base[a] = (int32_t)(game_random() % 20001) - 10000;
        wall_strip_points(&strip);
        wall_strip_faces(&strip, n % 9 == 0);
        Section *section = &game->sections[0];
        section->branch = section->prev = section->next = NULL; section->objects = NULL;
        for (unsigned k = 0; k < 3; ++k) section->visibility_lists[k] = NULL;
        section->face = (int16_t)(game_random() % 16);
        section->face_count = face_counts[game_random() % 14];
        section->flags = (uint8_t)game_random();
        if (game_random() % 2) section->flags &= (uint8_t)~0xcu;
        for (unsigned a = 0; a < 3; ++a)
            section->pos[a] = (int32_t)((uint32_t)strip.base[a] + (uint32_t)hazard_coordinate(wide, 4000));
        game->faces[section->face + (int16_t)(game_random() % 8)].flags |= 1;
        game->circuit = (Circuit){32, 64, 1, game->points, game->faces, game->sections, 0, 0, {0}};
        VECTOR probe[4];
        for (unsigned i = 0; i < 4; ++i) {
            const int32_t q = (int32_t)(game_random() % 15);
            const int32_t u = (int32_t)(game_random() % (uint32_t)(strip.width * 3 / 2)) - strip.width / 4;
            const int32_t v = (int32_t)(game_random() % (uint32_t)(strip.height * 3 / 2)) - strip.height / 4;
            const int32_t depth = i == 0 ? (int32_t)(game_random() % 8001) - 4000
                                : n % 7 == 3 ? (int32_t)(game_random() % 41) - 20
                                : (int32_t)(game_random() % 601) - 450;
            probe[i] = wall_strip_at(&strip, q, u, v, depth, (int32_t)game_random());
        }
        const TrackFace *first = &game->faces[section->face];
        while (!(first->flags & 1)) ++first;
        const int32_t top = game->points[first->point[0]].vy;
        if (n % 4 == 1)
            probe[0].vy = (int32_t)((uint32_t)top - 0x5dcu - game_random() % 3);
        else if (n % 23 == 0)
            probe[0].vy = (int32_t)game_random();
        const bool near_gate = (uint32_t)((uint32_t)top - (uint32_t)probe[0].vy) - 0x5dcu < 3u;
        const bool gated = w.flags.height_gate && (int32_t)((uint32_t)top - (uint32_t)probe[0].vy) >= 0x5dd;

        wall_begin(&w, 46, n);
        TrackFace faces_before[64]; TrackPoint points_before[32];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        const Section section_before = *section;
        const int16_t levels_before[2] = {levels[0], levels[1]};
        int32_t result;
        const ShipDamage damage = wall_damage(&w);
        const ShipWallContact in = {{&damage, &input->cameras[input->geometry.selected[0]],
                                     w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                     w.mode, &w.debris, &w.random, false},
                                    &game->circuit, track, input->geometry.selected[0], levels, geometry_gte, NULL, 0};
        result = ship_wall_contact(&game->ships[slot], probe, section, mode, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(section, &section_before, sizeof section_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        assert(result >= -1 && result <= 1 && (!gated || result == -1));
        wall_capture(&w);
        emit((uint32_t)result); emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        ++pass_calls; ++pass_results[result + 1];
        pass_gated += gated; pass_near_gate += near_gate && w.flags.height_gate;
        pass_alternate += (track == 16 || track == 19 || track == 22) && section->face_count >= 5;
        pass_all += section->face_count >= 7;
        pass_scrapes += w.debris.index != w.debris_index_before;
        pass_softs += levels[0] != levels_before[0] || levels[1] != levels_before[1];
        geometry_snapshot();
    }
    assert(pass_results[0] > pass_gated && pass_gated && pass_results[1] && pass_results[2] && pass_near_gate &&
           pass_alternate && pass_all && pass_scrapes && pass_softs);
}
/* Wall collision 800ed48c over the contact pass's strip and an eight-section
 * ring. Sections branch to ring sections (retail -1 for none, native NULL);
 * at least one never does, so every walk ends. Each section's face range
 * meets a flag-1 face within 8 faces. The ship sits near the strip with
 * moderate side vectors, so its probes reach the faces; every fourth case
 * puts it at the height gate's edge for the first section tested. */
static unsigned collision_calls, collision_paths[5], collision_branching, collision_ahead, collision_scrapes,
    collision_softs, collision_near_gate;
static void wall_collision_cases(void)
{
    static const int16_t face_counts[] = {-0x7ff7,-1,0,1,2,4,5,6,7,8,12,20,24};
    static const uint8_t tracks[] = {16,19,22,0,15,17,21,23};
    static const int16_t level_values[] = {0,99,100,101,150,199,200,201,-1,INT16_MAX,INT16_MIN};
    static const int32_t masks[] = {127,15,31,63};
    static const uint8_t flag_bits[] = {0,0,4,8,0xc,0};
    static WallWorld w;
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x6e, sizeof *game);
        const bool wide = n % 16 == 11;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        wall_damage_draw(&w, n);
        w.flags.height_gate = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);
        WallStrip strip;
        strip.orientation = game_random() % 5;
        strip.sign = game_random() % 2 ? -1 : 1;
        strip.width = (int32_t[]){400,1000,3000}[game_random() % 3];
        strip.height = (int32_t[]){300,1500}[game_random() % 2];
        for (unsigned a = 0; a < 3; ++a) strip.base[a] = (int32_t)(game_random() % 20001) - 10000;
        wall_strip_points(&strip);
        wall_strip_faces(&strip, n % 9 == 0);
        const unsigned slot = game_random() % 15;
        const uint8_t track = tracks[game_random() % 8];
        int16_t levels[2];
        for (unsigned i = 0; i < 2; ++i) levels[i] = level_values[game_random() % 11];
        const int16_t point[2] = {(int16_t)(game_random() % 32), (int16_t)(game_random() % 32)};
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *section = &ring[k];
            section->prev = &ring[(k + 7) % 8]; section->next = &ring[(k + 1) % 8];
            section->objects = NULL;
            for (unsigned i = 0; i < 3; ++i) section->visibility_lists[i] = NULL;
            section->branch = game_random() % 2 ? &ring[game_random() % 8] : NULL;
            section->face = (int16_t)(game_random() % 16);
            section->face_count = face_counts[game_random() % 13];
            section->flags = (uint8_t)((game_random() & ~0xcu) | flag_bits[game_random() % 6]);
            for (unsigned a = 0; a < 3; ++a)
                section->pos[a] = (int32_t)((uint32_t)strip.base[a] + (uint32_t)hazard_coordinate(wide, 4000));
            game->faces[section->face + (int16_t)(game_random() % 8)].flags |= 1;
        }
        ring[game_random() % 8].branch = NULL;
        const unsigned at = game_random() % 8;
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        Ship *ship = &game->ships[slot];
        ship->section = &ring[at];
        {
            const int32_t q = (int32_t)(game_random() % 15);
            const int32_t u = (int32_t)(game_random() % (uint32_t)(strip.width * 3 / 2)) - strip.width / 4;
            const int32_t v = (int32_t)(game_random() % (uint32_t)(strip.height * 3 / 2)) - strip.height / 4;
            const int32_t depth = (int32_t)(game_random() % 801) - 500;
            ship->pos = wall_strip_at(&strip, q, u, v, depth, (int32_t)game_random());
        }
        ship->lateral_x = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_y = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_z = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        const Section *own = ship->section;
        const unsigned path = own->flags & 8 ? 0 : own->flags & 4 ? 1 : own->next->branch ? 2
                            : own->prev->branch ? 3 : 4;
        if (n % 4 == 1) {
            const Section *first = path == 0 || path == 3 ? own->next : path == 4 ? own : own->prev;
            const TrackFace *face = &game->faces[first->face];
            while (!(face->flags & 1)) ++face;
            ship->pos.vy = game->points[face->point[0]].vy - 0x5dc - (int32_t)(game_random() % 3);
            ++collision_near_gate;
        }

        wall_begin(&w, 47, n);
        TrackFace faces_before[64]; TrackPoint points_before[32]; Section ring_before[8];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        memcpy(ring_before, ring, sizeof ring_before);
        const int16_t levels_before[2] = {levels[0], levels[1]};
        const ShipDamage damage = wall_damage(&w);
        const ShipWallContact in = {{&damage, &input->cameras[input->geometry.selected[0]],
                                     w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                     w.mode, &w.debris, &w.random, false},
                                    &game->circuit, track, input->geometry.selected[0], levels, geometry_gte, NULL, 0};
        ship_wall_collision(ship, point, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        wall_capture(&w);
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        ++collision_calls; ++collision_paths[path];
        collision_branching += own->branch != NULL;
        collision_ahead += (game->ships[slot].flags & 8) != 0;
        collision_scrapes += w.debris.index != w.debris_index_before;
        collision_softs += levels[0] != levels_before[0] || levels[1] != levels_before[1];
        geometry_snapshot();
    }
    for (unsigned k = 0; k < 5; ++k) assert(collision_paths[k]);
    assert(collision_branching && collision_ahead && collision_ahead < collision_calls && collision_scrapes &&
           collision_softs);
}
/* Off-track projection 800f2278. Every |pos - next| and |at - next| is at
 * least 520, so first * second >= 262209 keeps the inverse cosine inside its
 * table (the lazy aborts are outside this capture). Every sixth case keeps
 * both near 520, the cosine's table edge. Every sixth (from the fourth)
 * takes every axis in 18919..26754, so the squared lengths lie in
 * [2^30, 2^31) and 2 * first * second wraps negative. Every eighth case uses
 * random-word centres. */
static unsigned projection_calls, projection_short, projection_long, projection_wide;
static VECTOR projection_offset(bool short_span, bool long_span)
{
    int32_t words[3];
    for (unsigned a = 0; a < 3; ++a) {
        const int32_t sign = game_random() % 2 ? -1 : 1;
        words[a] = short_span ? (int32_t)(game_random() % 41) - 20
                 : long_span ? sign * (18919 + (int32_t)(game_random() % 7836))
                 : (int32_t)(game_random() % 36001) - 18000;
    }
    if (!long_span) {
        const unsigned axis = game_random() % 3;
        const int32_t sign = game_random() % 2 ? -1 : 1;
        words[axis] = sign * (short_span ? 520 + (int32_t)(game_random() % 41)
                                         : 520 + (int32_t)(game_random() % 17481));
    }
    return (VECTOR){words[0], words[1], words[2], 0};
}
static void projection_cases(void)
{
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare();
        const bool short_span = n % 6 == 1, long_span = n % 6 == 4, wide = n % 8 == 5;
        int32_t next[3], at[3];
        for (unsigned a = 0; a < 3; ++a)
            next[a] = wide ? (int32_t)game_random() : (int32_t)(game_random() % 2000001) - 1000000;
        const VECTOR span = projection_offset(short_span, long_span);
        const VECTOR reach = projection_offset(short_span, long_span);
        const int32_t span_words[3] = {span.vx, span.vy, span.vz}, reach_words[3] = {reach.vx, reach.vy, reach.vz};
        int32_t position[3];
        for (unsigned a = 0; a < 3; ++a) {
            at[a] = (int32_t)((uint32_t)next[a] + (uint32_t)span_words[a]);
            position[a] = (int32_t)((uint32_t)next[a] + (uint32_t)reach_words[a]);
        }
        const VECTOR pos = {position[0], position[1], position[2], (int32_t)game_random()};
        VECTOR out;
        out.vx = (int32_t)game_random(); out.vy = (int32_t)game_random();
        out.vz = (int32_t)game_random(); out.pad = (int32_t)game_random();
        const int32_t pad = out.pad;
        geometry_begin(); emit(48); emit(n);
        ship_section_projection(&out, pos, next, at, geometry_gte);
        assert(out.pad == pad);
        emit((uint32_t)out.vx); emit((uint32_t)out.vy); emit((uint32_t)out.vz);
        ++projection_calls; projection_short += short_span; projection_long += long_span;
        projection_wide += wide;
        geometry_snapshot();
    }
}
/* Physics step 800f04e8 over the wall collision's strip and ring (widths
 * 400 and 1000 keep every coordinate difference below 26754, so no squared
 * length wraps). The next section's centre is moved, when needed, to lie at
 * least 600 from the ship and from the ship's section on some axis, which
 * keeps 800f2278 inside its table off the track. Flags 0x10 and section
 * flag 2 are random, so both branches and the jump test run; every fifth
 * case puts the ship 990..1010 above its section for the backwards rescue.
 * Tracks 0x10, 0x15 and 0x16 take lap slots at every lift ramp edge, and
 * angle[1] sits at -500/-499, -300/-299, 0/-1 and the -700 clamp. Speed
 * scales and physics shifts include 0 and wrapping extremes. The divisors
 * (response, mass, drag) are redrawn away from 0 and -1. Exact cases
 * (n % 4 == 3 without scrambled faces) use an axis-normal strip, where the
 * ship's plane distance is exactly its depth, at the exact_dists edges;
 * half of them use speed scale 0 with a zero heading, so nothing moves and
 * the probe and final distances equal the start; half of the rest also zero
 * the heading. Still cases (n % 3 == 0, neither ramp nor backwards) take
 * an x or z normal at a still_dists depth with a list speed scale and zero
 * heading, velocity and contact strength (hover_force_coefficient), so only y forces
 * act and the probe distance stays exact while the scale shows its effect.
 * Distances 599..601 favour wreck count -1 (the probe's 600
 * test) and 29..31 favour 33 (the activation's 30 test). Ramp cases (n % 8
 * == 7) put tracks 0x10/0x16 mid-ramp (lap slots 0xd0, 0x105, 0xa0) at a
 * yaw edge and a ramp_dists depth with a drawn nonzero-list speed scale.
 * Exact cases clear unknown_13a, draw
 * the wreck count from its -1/32 edges for a type-0 racer, and either hold
 * the ship on a non-jump section or put it off the track exactly 999..1001
 * above the centre of a jump section that follows a non-jump one, heading
 * zero or straight back toward the previous section. Every fiftieth case
 * takes a fixed physics_falls geometry. The reference
 * enters with 80119d50's leftover s2 (0x80170000) and random a1/a2, which
 * the step reads only for a negative boost countdown (never drawn). */
static unsigned physics_calls, physics_off, physics_jump_off, physics_rescues, physics_backwards, physics_replays,
    physics_active, physics_leftover, physics_damped, physics_lifts, physics_settled, physics_rolled, physics_still,
    physics_exact, physics_fixed;
/* Plane distances at the ramp, probe, settle and activation edges. */
static const int32_t exact_dists[] = {29,30,31,75,500,501,525,526,527,599,600,601,700};
static const int32_t wreck_edges[] = {-1,-2,INT32_MIN,31,32,33,33,-1};
static const int32_t ramp_dists[] = {500,501,525,526,527,700};
static const int32_t still_dists[] = {29,30,31,599,600,601};
/* Section spans and ship offsets whose fall magnitude (SquareRoot0, which
 * never returns 32000) is 31988 or 32056, the nearest plain results around
 * the 32000 rescue bound, or 31992 or 32008, reached by a wrapped sum. The
 * last has a level fall (dy 0): shifted it rescues (34992), unshifted it
 * would not. */
typedef struct { int32_t next[3], pos[3]; } PhysicsFall;
static const PhysicsFall physics_falls[] = {
    {{1565,-3542,2903},{3262,572,2583}},      /* 31988 */
    {{2337,1690,1642},{-3758,1795,-2572}},    /* 32056 */
    {{-1080,3535,-310},{7015,-5882,-7881}},   /* 31992 */
    {{-2071,1418,-473},{5567,6236,-2384}},    /* 32008 */
    {{680,0,-3876},{-2210,0,-4623}},          /* 34992, level */
};
static void physics_rescue(void) { abort(); }
static bool physics_far(const int32_t a[3], const int32_t b[3])
{
    for (unsigned k = 0; k < 3; ++k)
        if (a[k] - b[k] >= 600 || b[k] - a[k] >= 600) return true;
    return false;
}
static int16_t physics_lap_slot(uint8_t track)
{
    static const int16_t slots16[] = {0xc3,0xc4,0xca,0xcb,0xd0,0xf4,0xf5,0xfb,0xfc,0xfe,0xff,0x105,0x10b,0x10c};
    static const int16_t slots22[] = {0x88,0x89,0x91,0x92,0xa0,0xaa,0xab,0xb3,0xb4};
    static const int16_t slots21[] = {0x38,0x39,0x3f,0x40,0x45,0x48,0x49,0x4f,0x50,0xd0,0xd1,0xd7,0xd8,0xe0,0xe4,
                                      0xe5,0xeb,0xec};
    if (game_random() % 8 == 0) return (int16_t)game_random();
    return track == 0x10 ? slots16[game_random() % 14] : track == 0x16 ? slots22[game_random() % 9]
         : slots21[game_random() % 18];
}
static void physics_cases(void)
{
    static const int16_t face_counts[] = {-0x7ff7,-1,0,1,2,4,5,6,7,8,12,20,24};
    static const uint8_t tracks[] = {0x10,0x15,0x16,0x10,0x15,0x16,19,0};
    static const int16_t level_values[] = {0,99,100,101,150,199,200,201,-1,INT16_MAX,INT16_MIN};
    static const int32_t masks[] = {127,15,31,63};
    static const uint8_t flag_bits[] = {0,0,4,8,0xc,0};
    static const int32_t speed_scales[] = {1,1,2,2,3,4,1,2,-1,300};
    static const int32_t shifts[] = {0,0,1,1,2,0,1,3,26,31,32,-1};
    static const int16_t yaw_edges[] = {-500,-499,-300,-299,-1,0,-700,-701,-699};
    static WallWorld w;
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x7b, sizeof *game);
        const bool wide = n % 16 == 13;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        wall_damage_draw(&w, n);
        w.flags.height_gate = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);
        const bool exact = n % 4 == 3 && n % 9 != 0, ramp = exact && n % 8 == 7;
        const bool backward = exact && n % 5 == 2, still = exact && !ramp && !backward && n % 3 == 0;
        WallStrip strip;
        strip.orientation = still ? (unsigned[]){0,1}[game_random() % 2]
                          : exact ? (unsigned[]){0,1,4}[game_random() % 3] : game_random() % 5;
        strip.sign = game_random() % 2 ? -1 : 1;
        strip.width = (int32_t[]){400,1000}[game_random() % 2];
        strip.height = (int32_t[]){300,1500}[game_random() % 2];
        for (unsigned a = 0; a < 3; ++a) strip.base[a] = (int32_t)(game_random() % 20001) - 10000;
        wall_strip_points(&strip);
        wall_strip_faces(&strip, n % 9 == 0);
        const unsigned slot = game_random() % 15;
        const uint8_t track = ramp ? (game_random() % 2 ? 0x10 : 0x16) : tracks[game_random() % 8];
        int16_t levels[2];
        for (unsigned i = 0; i < 2; ++i) levels[i] = level_values[game_random() % 11];
        const int32_t speed_scale = exact && !ramp && !still && game_random() % 2 ? 0
                                                                                 : speed_scales[game_random() % 10];
        const int32_t physics_shift = shifts[game_random() % 12];
        const uint8_t strong = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *section = &ring[k];
            section->prev = &ring[(k + 7) % 8]; section->next = &ring[(k + 1) % 8];
            section->objects = NULL;
            for (unsigned i = 0; i < 3; ++i) section->visibility_lists[i] = NULL;
            section->branch = game_random() % 2 ? &ring[game_random() % 8] : NULL;
            section->face = (int16_t)(game_random() % 16);
            section->face_count = face_counts[game_random() % 13];
            section->flags = (uint8_t)((game_random() & ~0xcu) | flag_bits[game_random() % 6]);
            for (unsigned a = 0; a < 3; ++a)
                section->pos[a] = (int32_t)((uint32_t)strip.base[a] + (uint32_t)hazard_coordinate(false, 4000));
            game->faces[section->face + (int16_t)(game_random() % 8)].flags |= 1;
        }
        ring[game_random() % 8].branch = NULL;
        const unsigned at = game_random() % 8;
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        Ship *ship = &game->ships[slot];
        ship->section = &ring[at];
        const int32_t q = (int32_t)(game_random() % 15);
        const int32_t u = (int32_t)(game_random() % (uint32_t)(strip.width * 3 / 2)) - strip.width / 4;
        const int32_t v = (int32_t)(game_random() % (uint32_t)(strip.height * 3 / 2)) - strip.height / 4;
        const int32_t depth = ramp ? ramp_dists[game_random() % 6]
                            : still ? still_dists[game_random() % 6]
                            : exact ? exact_dists[game_random() % 13]
                            : game_random() % 4 ? (int32_t)(game_random() % 801) - 500
                                                : (int32_t)(game_random() % 2001) - 500;
        ship->pos = wall_strip_at(&strip, q, u, v, depth, (int32_t)game_random());
        Section *own = ship->section, *next = own->next;
        const bool dir_zero = exact && (still || (backward ? game_random() % 2
                                                           : speed_scale == 0 || game_random() % 2));
        if (dir_zero) memset(ship->dir, 0, sizeof ship->dir);
        if (still) memset(&ship->vel, 0, sizeof ship->vel);
        if (exact) {
            w.arrays[2][ship->ship_index] = wreck_edges[game_random() % 8];
            if (depth >= 599 && depth <= 601 && game_random() % 2) w.arrays[2][ship->ship_index] = -1;
            if (depth <= 31 && game_random() % 2) w.arrays[2][ship->ship_index] = 33;
            if (game_random() % 4) game->racers[ship->ship_index].control_type = 0;
            if (backward) {
                ship->flags |= 0x10; own->flags |= 2; own->prev->flags &= (uint8_t)~2u;
                ship->pos = (VECTOR){own->pos[0], own->pos[1] + 999 + (int32_t)(game_random() % 3), own->pos[2],
                                     ship->pos.pad};
            } else {
                ship->flags &= ~0x10u; own->flags &= (uint8_t)~2u;
            }
        } else if (n % 5 == 2) {
            ship->pos.vy = own->pos[1] + 990 + (int32_t)(game_random() % 21);
        }
        if (n % 50 == 21) {
            const PhysicsFall *fall = &physics_falls[game_random() % 5];
            for (unsigned a = 0; a < 3; ++a) {
                own->pos[a] = strip.base[a]; next->pos[a] = strip.base[a] + fall->next[a];
            }
            ship->pos = (VECTOR){strip.base[0] + fall->pos[0], strip.base[1] + fall->pos[1],
                                 strip.base[2] + fall->pos[2], ship->pos.pad};
            ship->flags |= 0x10; own->flags &= (uint8_t)~2u;
            ++physics_fixed;
        }
        physics_exact += exact;
        const int32_t position[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
        if (!physics_far(position, next->pos)) next->pos[0] = position[0] + 700;
        if (!physics_far(own->pos, next->pos)) next->pos[1] = own->pos[1] + 700;
        assert(physics_far(position, next->pos) && physics_far(own->pos, next->pos));
        if (backward && !dir_zero)
            for (unsigned a = 0; a < 3; ++a) ship->dir[a] = own->pos[a] - next->pos[a];
        ship->lateral_x = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_y = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_z = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->ship_class = (int16_t)(game_random() % 3 ? game_random() % 4 : game_random() % 10);
        ship->autopilot_time_left = (int16_t)(game_random() % 3 ? 0 : game_random());
        ship->skip_ground_angles = (int16_t)(exact || game_random() % 4 ? 0 : game_random());
        ship->hover_force_coefficient = (int8_t)(still ? 0 : game_random());
        ship->lap_slot = ramp ? (int16_t)(track == 0x16 ? 0xa0 : game_random() % 2 ? 0xd0 : 0x105)
                              : physics_lap_slot(track);
        for (unsigned a = 0; a < 3; ++a) ship->angle[a] = (int16_t)game_random();
        if (game_random() % 2) ship->angle[1] = yaw_edges[game_random() % 9];
        if (ramp) ship->angle[1] = yaw_edges[game_random() % 6];
        for (;;) {
            const bool loose = n % 6 == 5;
            ship->left_airbrake = (int16_t)(loose ? game_random() : game_random() % 0x101);
            ship->right_airbrake = (int16_t)(loose ? game_random() : game_random() % 0x101);
            ship->ground_response_divisor = (int16_t)(loose ? game_random() : 20 + game_random() % 300);
            ship->base_drag_divisor = (int16_t)(loose ? game_random() : 100 + game_random() % 1000);
            ship->mass = (int16_t)(n % 7 == 3 ? game_random() : 140);
            const int16_t brakes = (int16_t)(ship->left_airbrake + ship->right_airbrake);
            const int32_t response = ship->ground_response_divisor + (brakes >> 2), airborne = brakes * 4 + 20;
            const int32_t drag = (int32_t)((uint32_t)ship->base_drag_divisor * (uint32_t)(0x4a - (brakes >> 3))) >> 7;
            if (response != 0 && response != -1 && airborne != 0 && drag != 0 && drag != -1 && ship->mass != 0 &&
                ship->mass != -1)
                break;
        }
        const uint32_t ignored[2] = {game_random(), game_random()};

        wall_begin(&w, 49, n);
        TrackFace faces_before[64]; TrackPoint points_before[32]; Section ring_before[8];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        memcpy(ring_before, ring, sizeof ring_before);
        (void)ignored;
        const ShipDamage damage = wall_damage(&w);
        const ShipPhysics in = {
            {{&damage, &input->cameras[input->geometry.selected[0]],
              w.two ? &input->cameras[input->geometry.selected[1]] : NULL, w.mode, &w.debris, &w.random},
             &game->circuit, track, input->geometry.selected[0], levels, geometry_gte, NULL, 0},
            {game->racers, w.arrays[2], sound, spatial, &input->cameras[input->geometry.selected[0]],
             w.two ? &input->cameras[input->geometry.selected[1]] : NULL, speed_scale, physics_shift, {0}},
            .strong_pads = strong, .rescue = physics_rescue};
        const ShipDrive drive = {ship->thrust_scalar, {ship->left_airbrake, ship->right_airbrake}};
        ship_physics_step(ship, drive, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        Ship *after = &game->ships[slot];
        const Ship *was = &w.before[slot];
        assert(after->handler == NULL || after->handler == physics_rescue);
        const uint32_t words[] = {(uint32_t)after->thrust[0], (uint32_t)after->thrust[1], (uint32_t)after->thrust[2],
            (uint32_t)after->acc[0], (uint32_t)after->acc[1], (uint32_t)after->acc[2],
            (uint16_t)after->angle[0] | (uint32_t)(uint16_t)after->angle[1] << 16, (uint16_t)after->angle[2],
            (uint16_t)after->rate[1] | (uint32_t)(uint16_t)after->rate[2] << 16, (uint32_t)after->timer,
            after->handler == physics_rescue, after->active | (uint32_t)(uint8_t)after->hover_force_coefficient << 8};
        for (unsigned k = 0; k < sizeof words / sizeof *words; ++k) emit(words[k]);
        const bool off = (after->flags & 0x10) != 0, rescued = after->handler == physics_rescue;
        const uint8_t index = was->ship_index;
        const bool watched = game->racers[index].control_type == 0 && w.arrays[2][index] > 32;
        int32_t heading = 0;
        for (unsigned a = 0; a < 3; ++a)
            heading = (int32_t)((uint32_t)heading + (uint32_t)(own->next->pos[a] - own->pos[a]) * (uint32_t)after->dir[a]);
        physics_off += off; physics_jump_off += off && !(was->flags & 0x10);
        physics_rescues += rescued;
        physics_backwards += heading < 0 && after->pos.vy >= own->pos[1] + 1000 && off && (own->flags & 2) &&
                             !(own->prev->flags & 2);
        physics_replays += !(after->flags & 8) && !(own->flags & 2) && (own->prev->flags & 2);
        physics_active += watched && after->active == 1;
        physics_leftover += watched && off && !(own->flags & 2);
        assert(!(watched && off && !(own->flags & 2)) || after->active == 1);
        physics_damped += watched && after->active == 0;
        physics_lifts += !off && (track == 0x10 || track == 0x15 || track == 0x16);
        physics_settled += !off && was->skip_ground_angles != 0;
        physics_rolled += !off && !was->skip_ground_angles && w.arrays[2][index] == -1;
        physics_still += !off && !was->skip_ground_angles && w.arrays[2][index] == -1 && (physics_shift & 31) == 0;
        for (unsigned j = 0; j < 15; ++j) {
            Racer *r = &game->racers[j];
            emit(r->droid.height | (uint32_t)r->droid.state << 16);
            r->droid.height = w.racers_before[j].droid.height; r->droid.state = w.racers_before[j].droid.state;
        }
        memcpy(after->thrust, was->thrust, sizeof after->thrust); memcpy(after->acc, was->acc, sizeof after->acc);
        memcpy(after->angle, was->angle, sizeof after->angle);
        after->rate[1] = was->rate[1]; after->rate[2] = was->rate[2];
        after->timer = was->timer; after->handler = was->handler; after->active = was->active;
        after->hover_force_coefficient = was->hover_force_coefficient;
        wall_capture(&w);
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        ++physics_calls;
        geometry_snapshot();
    }
    assert(physics_off && physics_off < physics_calls && physics_jump_off && physics_rescues && physics_backwards &&
           physics_replays && physics_active && physics_leftover && physics_damped && physics_lifts &&
           physics_settled && physics_rolled && physics_still && physics_exact && physics_fixed);
}
/* Full player-handler calls, with real physics, damage, camera selection
 * and pickup callees. Appended after the standalone physics capture. */
static void player_alternate(ViewCamera *c, Racer *r) { (void)c; (void)r; abort(); }
static void player_chase(ViewCamera *c, Racer *r) { (void)c; (void)r; abort(); }
static unsigned player_calls, player_live, player_skipped, player_boosts, player_stalls, player_views,
    player_pickups, player_analog, player_speed_feedback;
static void player_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4] = {127,15,31,63};
    static const uint32_t steering[] = {0,4,0x80,0x20,0xa0,0x84};
    static const uint32_t pitch[] = {0,0x100,0x40,0x10,0x150};
    static const uint32_t throttle[] = {0,2,0x4000,0x4002};
    static const uint16_t speeds[] = {0,299,300,301,8874,8875,8876,65535};
    static const int16_t rates[] = {-32768,-401,-400,-1,0,1,399,400,401,32767};
    static const uint8_t analog[] = {0,1,127,128,129,199,200,201,254,255};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare();
        *game = (GameInput){0};
        wall_cameras_draw(&w, n); wall_damage_draw(&w, n);
        w.control = (int8_t)((int32_t)(n % 6) - 2); w.mode = 2;
        w.flags.height_gate = 0;
        wall_debris_draw(&w, n, masks); wall_racers_draw(&w, n, false);
        WallStrip strip = {4,1,1000,1500,{0,0,0}};
        wall_strip_points(&strip); wall_strip_faces(&strip, false);
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            ring[k] = (Section){0};
            ring[k].prev = &ring[(k + 7) % 8]; ring[k].next = &ring[(k + 1) % 8];
            ring[k].pos[0] = (int32_t)k * 2000 - 10000;
            ring[k].face = 0; ring[k].face_count = 2;
        }
        game->faces[0].flags |= 1;
        game->circuit = (Circuit){32,64,8,game->points,game->faces,ring,0,0,{0}};
        const unsigned slot = game_random() % 15;
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j];
            s->section = &ring[0]; s->last_section = &ring[7];
            s->ship_class = (int16_t)(game_random() % 10);
            s->left_airbrake = (int16_t)(game_random() % 257); s->right_airbrake = (int16_t)(game_random() % 257);
            s->mass = 140; s->base_drag_divisor = 900; s->ground_response_divisor = 100;
            s->steering_response = (int16_t)(1 + game_random() % 150); s->yaw_rate_limit = 400;
            s->skip_ground_angles = 0; s->autopilot_time_left = 0; s->hover_force_coefficient = 0;
            s->dir[0] = 0; s->dir[1] = 0; s->dir[2] = 4096;
            s->pos = (VECTOR){500,100,500,0};
            s->vel = (VECTOR){(int32_t)(game_random() % 1001) - 500,
                              (int32_t)(game_random() % 1001) - 500,
                              (int32_t)(game_random() % 1001) - 500,0};
            for (unsigned a = 0; a < 3; ++a) s->acc[a] = (int32_t)(game_random() % 4001) - 2000;
            s->flags = 0x40 | (game_random() & 0x1003du);
            s->flags_ec = game_random() & (0x30000u | 8u | 1u);
            s->handler = NULL; s->active = (uint8_t)(game_random() % 2);
            s->timer = (int32_t[]){-1,0,1,74,75,76,100}[game_random() % 7];
            s->ship_index = (uint8_t)j; s->pickup = (uint8_t)(game_random() % 16);
            game->racers[j].ship_index = (uint8_t)(game_random() % 15);
            game->racers[j].camera = NULL;
        }
        Ship *ship = &game->ships[slot];
        w.arrays[2][slot] = n % 8 ? -1 : (int32_t[]){0,32,33,100}[game_random() % 4];
        if (n % 17 == 0) ship->flags_ec |= 0x8000;
        if (n % 7 == 0) ship->flags &= ~0x40u;
        ship->speed = speeds[game_random() % 8];
        ship->rate[0] = rates[game_random() % 10];
        ship->base_max_thrust = (int16_t)(n % 9 == 0 ? game_random() : 400);
        ship->thrust_scalar = (int16_t)(n % 11 == 0 ? game_random() : game_random() % 500);
        if (n % 10 == 3) {
            ship->flags |= 0x40; ship->flags_ec &= ~0x8008u;
            w.arrays[2][slot] = -1; ship->timer = 75; ship->base_max_thrust = 400;
            ship->thrust_scalar = (int16_t)(249 + game_random() % 53);
            game->racers[slot].control_type = 0; game->racers[slot].participant_enabled = 1;
        }
        if (n % 10 == 4) {
            ship->flags |= 0x40; ship->flags_ec = 8;
            w.arrays[2][slot] = -1; ship->thrust_scalar = 0;
            ship->speed = (uint16_t)(299 + game_random() % 3);
        }
        int32_t scale = (int32_t[]){1,1,2,3,-1}[game_random() % 5];
        int32_t shift = (int32_t[]){0,1,2,3,31,32,-1}[game_random() % 7];
        const int32_t multiplier = (int32_t[]){1,3,6,-1,INT32_MIN}[game_random() % 5];
        uint8_t divisor = (uint8_t[]){0,1,2,196,255}[game_random() % 5];
        ControlState control = {0};
        control.flags = steering[game_random() % 6] | pitch[game_random() % 5] | throttle[game_random() % 4];
        if (game_random() % 2) control.flags |= 0x200;
        if (game_random() % 2) control.flags |= 0x800;
        if (game_random() % 2) control.flags |= 0x400;
        if (game_random() % 2) control.flags |= 0x40;
        control.pressed_flags = game_random() & 0xb000u;
        control.throttle_axis = analog[game_random() % 10]; control.steer_axis = analog[game_random() % 10];
        control.pitch_axis = analog[game_random() % 10];
        /* Exact speed-feedback edges for every setup row; analog snap and
         * return-to-centre edges stay visible before the final physics. */
        if (n % 12 >= 5 && n % 12 <= 7) {
            ship->flags |= 0x40; ship->flags_ec &= ~0x8008u;
            w.arrays[2][slot] = -1; ship->timer = 74;
            scale = 1; shift = 0;
            if (n % 12 == 5) {
                static const uint16_t cutoffs[] = {8875,11022,12749,14000};
                w.control = (int8_t)(n / 12 % 4);
                control.flags &= ~0x200u;
                game->racers[slot].feedback.enabled = 1;
                game->racers[slot].feedback.effect_value = 0;
                game->racers[slot].feedback.effect_priority = 0;
                ship->speed = (uint16_t)(cutoffs[(unsigned)w.control] + (int32_t)(n / 48 % 3) - 1);
            } else {
                ship->steering_response = 10; divisor = 120;
                if (n % 12 == 6) {
                    control.flags = (control.flags & ~0xa0u) | 4;
                    const bool descending = n / 12 % 2 != 0;
                    ship->rate[0] = descending ? 20 : -10;
                    control.steer_axis = descending ? 127 : 128;
                } else {
                    control.flags &= ~0xa4u;
                    ship->rate[0] = 20;
                }
            }
        }
        const ControlState control_before = control;
        int32_t random = (int32_t)(game_random() | 1u);
        uint8_t reserved = (uint8_t)(game_random() % 2), type8 = (uint8_t)(game_random() % 2);
        const uint8_t redraw = (uint8_t)(game_random() % 2);
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = (int32_t)(1 + game_random() % 40);
        for (unsigned k = 0; k < 31; ++k) {
            game->weapons[k] = (CallbackRecord){0};
            game->weapons[k].active = (int16_t)(game_random() % 2);
            game->weapons[k].ship_index = (uint8_t)(game_random() % 15);
            game->weapons[k].kind = (uint8_t)(game_random() % 16);
            game->weapons[k].kind_data[0] = game_random() % 15;
        }
        const int32_t blend = (int32_t)(game_random() % 2);
        const unsigned hook = game_random() % 3;
        game->racers[slot].f39c = hook == 0 ? damage_other : hook == 1 ? handler0 : handler1;
        const int32_t viewed = (int32_t)slot;
        int16_t levels[2] = {0,0};
        const uint8_t strong = (uint8_t)(game_random() % 2);
        const uint32_t weapon_pool = GAME_WEAPONS;
        const bool live = w.arrays[2][slot] == -1 && !(ship->flags_ec & 0x8000);
        wall_begin(&w, 50, n);
        (void)weapon_pool;
        const ShipDamage damage = wall_damage(&w);
        const ShipPhysics physics = {
            {{&damage, &input->cameras[input->geometry.selected[0]], w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
              w.mode, &w.debris, &w.random}, &game->circuit, 0, viewed, levels, geometry_gte, NULL, 0},
            {game->racers,w.arrays[2],sound,spatial,&input->cameras[input->geometry.selected[0]],
             w.two ? &input->cameras[input->geometry.selected[1]] : NULL,scale,shift,{0}},
            .strong_pads = strong, .rescue = physics_rescue};
        const ShipDrain drain = {.targeted = game->targeted};
        const ShipWeapons weapons = {.records=game->weapons,.ships=game->ships,.racers=game->racers,.durations=durations,
                                     .sound=sound,.spatial=spatial,.viewed=viewed,.drain=&drain};
        const ShipPickupButtons pickups = {{&weapons,&type8,install_autopilot_hook},&random,&reserved,w.two,redraw};
        const ShipPlayerControl in = {
            .physics = &physics, .damage = &damage,
            .view = {game->racers,game->ships,blend,w.two,handler0,player_chase,handler1,player_alternate},
            .pickups = &pickups, .steering_divisor = &divisor,
            .thrust_multiplier = multiplier, .control = w.control,
        };
        ship_player_control(game->ships, (int32_t)slot, &control, &in);
        assert(!memcmp(&control, &control_before, sizeof control));
        emit(divisor); emit((uint32_t)random); emit(reserved);
        for (unsigned k = 0; k < 31; ++k) {
            CallbackRecord *record = &game->weapons[k];
            emit(hook_address(record->callback)); emit(hook_address(record->notify));
            emit((uint16_t)record->active | (uint32_t)record->ship_index << 16 | (uint32_t)record->kind << 24);
            emit(record->kind_data[0]);
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j]; const Ship *was = &w.before[j];
            const uint32_t fields[] = {(uint32_t)s->acc[0],(uint32_t)s->acc[1],(uint32_t)s->acc[2],
                (uint32_t)s->thrust[0],(uint32_t)s->thrust[1],(uint32_t)s->thrust[2],
                (uint16_t)s->angle[0],(uint16_t)s->angle[1],(uint16_t)s->angle[2],(uint16_t)s->rate[1],(uint16_t)s->rate[2],
                (uint32_t)s->timer,(uint16_t)s->ship_class,(uint16_t)s->left_airbrake,(uint16_t)s->right_airbrake,
                (uint16_t)s->autopilot_time_left,(uint16_t)s->boost,(uint16_t)s->yaw_bias,
                s->pickup | (uint32_t)s->last_rolled_pickup << 8 | (uint32_t)s->pickup_trigger_down_held << 16,
                s->active | (uint32_t)(uint8_t)s->hover_force_coefficient << 8,
                s->handler == physics_rescue ? 0x800ef810u : s->handler == install_autopilot_hook ? 0x800e2d00u : 0};
            assert(s->handler == NULL || s->handler == physics_rescue || s->handler == install_autopilot_hook);
            for (unsigned k = 0; k < sizeof fields / sizeof *fields; ++k) emit(fields[k]);
            if (j == slot) {
                player_boosts += s->ship_class == 8 && was->timer == 75;
                player_stalls += w.arrays[2][j] == 100 && w.wrecks_before[j] == -1;
                player_pickups += s->pickup != was->pickup;
                player_speed_feedback += game->racers[j].feedback.effect_payload == 0xcc;
            }
            memcpy(s->acc,was->acc,sizeof s->acc); memcpy(s->thrust,was->thrust,sizeof s->thrust);
            memcpy(s->angle,was->angle,sizeof s->angle); s->rate[1]=was->rate[1]; s->rate[2]=was->rate[2];
            s->timer=was->timer; s->ship_class=was->ship_class; s->left_airbrake=was->left_airbrake;
            s->right_airbrake=was->right_airbrake; s->autopilot_time_left=was->autopilot_time_left; s->boost=was->boost;
            s->yaw_bias=was->yaw_bias; s->pickup=was->pickup;
            s->last_rolled_pickup = was->last_rolled_pickup;
            s->pickup_trigger_down_held = was->pickup_trigger_down_held;
            s->active=was->active; s->hover_force_coefficient=was->hover_force_coefficient; s->handler=was->handler;
            Racer *r = &game->racers[j];
            const uint32_t camera_hook = r->f39c == damage_other ? 0 : r->f39c == handler0 ? 0x800e9510u : r->f39c == handler1 ? 0x800ea760u
                : r->f39c == player_chase ? 0x800e8e14u : r->f39c == player_alternate ? 0x800e913cu
                : r->f39c == damage_chase ? 0x800ea0c8u : (uint32_t)(uintptr_t)r->f39c;
            emit(camera_hook); emit(r->droid.height | (uint32_t)r->droid.state << 16); emit(game->targeted[j]);
            player_views += camera_hook == 0x800e8e14u || camera_hook == 0x800e913cu;
            r->f39c=damage_other; w.racers_before[j].f39c=damage_other;
            r->droid.height=w.racers_before[j].droid.height; r->droid.state=w.racers_before[j].droid.state;
        }
        wall_capture(&w);
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        player_calls++; player_live += live; player_skipped += !live;
        player_analog += live && (control.flags & 4) != 0;
        geometry_snapshot();
    }
    printf("player handler: %u calls (%u live, %u other/skipped, %u boosts, %u stalls, %u camera selections, %u pickup changes, %u analog steering, %u speed feedback)\n",
           player_calls,player_live,player_skipped,player_boosts,player_stalls,player_views,player_pickups,player_analog,player_speed_feedback);
    assert(player_live && player_skipped && player_boosts && player_stalls && player_views && player_pickups && player_analog && player_speed_feedback);
}

static void ai_player_hook(void) { abort(); } /* Stored/compared only. */
static unsigned ai_calls, ai_airborne, ai_fires, ai_views, ai_expiries, ai_branches;
static void ai_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4] = {127,15,31,63};
    static const int16_t distances[] = {-81,-80,-79,-41,-40,-21,-20,-9,-8,0,12,13,20,21,40,41,80,81,83,84};
    static const int16_t timers[] = {0,0,0,1,2,99,100,101,102,250,-1,32767};
    static const int16_t rates[] = {-32768,-2049,-2048,-401,-1,0,1,400,2048,2049,32767};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare(); *game = (GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n);
        w.control = (int8_t)(n % 4); w.mode = 2;
        wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        WallStrip strip = {4,1,1000,1500,{0,0,0}};
        wall_strip_points(&strip); wall_strip_faces(&strip,false);
        game->faces[0].flags = 1 | (game_random() & 0x20u);
        game->faces[1].flags = game_random() & 0x20u;
        Section *ring = game->ring;
        SpeedClass speed_class = {0};
        speed_class.route = (uint16_t)(game_random() % 2);
        for (unsigned k = 0; k < 4; ++k) {
            speed_class.cap[k] = (uint8_t)game_random(); speed_class.grip[k] = (uint8_t)game_random();
        }
        for (unsigned k = 0; k < 8; ++k) {
            ring[k] = (Section){0};
            ring[k].prev = &ring[(k+7)%8]; ring[k].next = &ring[(k+1)%8];
            ring[k].pos[0] = (int32_t)k * 2000 - 10000;
            ring[k].face_count = 2; ring[k].flags = (uint16_t)(game_random() & 0x22u);
            ring[k].route = (uint16_t)(game_random() % 2);
        }
        if (n % 3 != 2) {
            /* Keep the extended lookahead away from its own section. A
             * self-return makes the original take break 7 (zero direction). */
            ring[n % 3 == 0 ? 3 : 2].branch = &ring[5]; ring[5].flags |= 8;
        }
        game->circuit = (Circuit){32,64,8,game->points,game->faces,ring,0,0,{0}};
        const unsigned slot = game_random() % 15;
        int16_t entrants[15];
        uint8_t entrant_count = (uint8_t)(1 + game_random() % 15);
        for (unsigned j = 0; j < 15; ++j) {
            entrants[j] = (int16_t)((j + n) % 15);
            game->order[j].ship_index = (int16_t)((j + n / 15) % 15);
            game->laps[j].pos = (int16_t)(game_random() % 200);
            Ship *s = &game->ships[j];
            s->section = &ring[0]; s->last_section = n % 2 ? &ring[7] : &ring[0];
            s->lap_slot = (int16_t)j; s->ship_index = (uint8_t)j;
            s->flags = 0x40 | (game_random() & 0x1601cu);
            s->flags_ec = game_random() & 0x3a060u;
            s->pos = (VECTOR){500+(int32_t)(game_random()%1001)-500,(int32_t)(game_random()%701)-350,500+(int32_t)(game_random()%501),0};
            s->vel = (VECTOR){(int32_t)(game_random()%1001)-500,(int32_t)(game_random()%1001)-500,(int32_t)(game_random()%1001)-500,0};
            for (unsigned a = 0; a < 3; ++a) {
                s->acc[a] = (int32_t)game_random(); s->angle[a] = (int16_t)game_random();
                s->rate[a] = rates[game_random()%11]; s->dir[a] = (int32_t)(game_random()%8193)-4096;
            }
            s->speed = (uint16_t)game_random(); s->speed_cap = (uint16_t)game_random();
            s->speed_add = (uint16_t)(game_random()%500); s->boost = (int16_t)(game_random()%5-1);
            s->timer = (int32_t)game_random(); s->yaw_bias = (int16_t)game_random();
            s->yaw_rate_limit = (int16_t)(1+game_random()%32767);
            s->track_lateral_offset_bytes[0] = (uint8_t)game_random(); s->track_lateral_offset_bytes[1] = (uint8_t)game_random();
            s->update_displacement = (int16_t)(game_random()%1000); s->autopilot_time_left = timers[game_random()%12];
            s->ai_jump_timer = (int16_t)(game_random()%40-2); s->hover_force_coefficient = (int8_t)game_random();
            s->pickup = (uint8_t[]){0,5,6,7,11,13}[game_random()%6];
            s->target[0] = (int8_t)game_random(); s->target[1] = (int8_t)game_random();
            s->lap_number = (int8_t)(game_random()%8-1);
            game->racers[j].place = (uint8_t)(game_random()%16);
            game->racers[j].ship_index = (uint8_t)(game_random()%15); game->racers[j].camera = NULL;
        }
        if (n%8 == 2) { entrants[0] = (int16_t)((slot+1)%15); entrant_count = 1; }
        game->racers[(unsigned)entrants[0]].control_type = 0;
        int32_t lead = 99;
        for (unsigned k = 0; k < entrant_count; ++k) {
            const int32_t e = entrants[k];
            if (game->racers[e].control_type == 0 && game->racers[e].place < lead) lead = e;
        }
        assert(lead >= 0 && lead < 15);
        game->laps[lead].pos = 100;
        if (slot != (unsigned)lead) game->laps[slot].pos = (int16_t)(100 + distances[n%20]);
        Ship *ship = &game->ships[slot];
        const int32_t scale = (int32_t[]){0,1,1,2,3,-1,65536}[game_random()%7];
        const int32_t shift = (int32_t[]){0,1,2,3,31,32,-1,INT32_MAX,INT32_MIN}[game_random()%9];
        const uint16_t speed = (uint16_t)(n%4);
        const uint8_t triple = (uint8_t)(game_random()%2), strong = (uint8_t)(game_random()%2);
        const uint8_t finish_lap = (uint8_t)(game_random()%8);
        const int32_t split_disabled = (int32_t)(game_random()%2);
        const int16_t section_count = 200, order_count = (int16_t)(1+game_random()%15);
        int32_t wander[15];
        for (unsigned j = 0; j < 15; ++j) wander[j] = (int32_t)(game_random()%257)-128;
        const int32_t random_a = (int32_t)game_random(), random_b = (int32_t)game_random();
        ControlState control = {0}; control.flags = game_random() & 0x8000u;
        control.pressed_flags = game_random() & 0x9000u;
        if (n%8 == 0) { ship->autopilot_time_left = 1; ship->rate[0] = 0; }
        if (n%8 == 1) { ship->autopilot_time_left = 101; game->racers[slot].control_type = 0; game->racers[slot].participant_enabled = 1; }
        if (n%8 == 2) {
            static const int16_t fire_distance[8] = {-60,-60,-30,15,15,15,30,60};
            static const uint8_t pickup[8] = {13,7,13,6,6,5,11,5};
            static const uint32_t profile[8] = {0x20,0x40,0x40,0x20,0x40,0,0,0};
            const unsigned choice = (n/8)%8;
            ship->autopilot_time_left = 0; ship->boost = 0; ship->flags &= ~0x4010u;
            ship->flags_ec = (ship->flags_ec & ~0x20060u) | profile[choice];
            ship->pickup = pickup[choice]; game->ships[lead].flags_ec &= ~0x18000u;
            game->laps[slot].pos = (int16_t)(100+fire_distance[choice]);
        }
        if (n%8 == 3) {
            ship->autopilot_time_left = 250; control.flags = 0; control.pressed_flags = 0x1000;
            ship->flags = (ship->flags & ~0x10000u) | 4;
            game->racers[slot].ship_index = (uint8_t)slot;
            game->racers[slot].control_type = 0; game->racers[slot].participant_enabled = 1;
        }
        const ControlState control_before = control;
        const int32_t viewed = n%2 ? (int32_t)slot : (int32_t)((slot+1)%15);
        const int32_t blend = n%8 == 3 ? 0 : (int32_t)(game_random()%2);
        const unsigned hook = n%8 == 3 ? 2 : game_random()%3;
        game->racers[slot].f39c = hook == 0 ? damage_other : hook == 1 ? handler0 : handler1;
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = (int32_t)(1+game_random()%40);
        const uint8_t type8 = (uint8_t)(game_random()%2);
        for (unsigned k = 0; k < 31; ++k) {
            game->weapons[k] = (CallbackRecord){0};
            game->weapons[k].active = (int16_t)(game_random()%2);
            game->weapons[k].ship_index = (uint8_t)(game_random()%15);
            game->weapons[k].kind = (uint8_t)(game_random()%16);
        }
        wall_begin(&w,51,n);
        const ShipWeapons weapons = {.records=game->weapons,.ships=game->ships,.racers=game->racers,.durations=durations,
                                     .sound=sound,.spatial=spatial,.viewed=viewed};
        const ShipPickupInstall pickups = {&weapons,&type8,install_autopilot_hook};
        const ShipAvoidance avoidance = {&game->circuit,game->racers,wander,random_a,random_b};
        const ShipAiControl in = {&avoidance,&pickups,
            {game->racers,game->ships,blend,w.two,handler0,player_chase,handler1,player_alternate},
            game->laps,game->order,entrants,w.arrays[1],&speed_class,geometry_gte,ai_player_hook,
            scale,shift,split_disabled,viewed,section_count,order_count,speed,entrant_count,triple,strong,finish_lap};
        ship_ai_control(game->ships,(int32_t)slot,&control,&in);
        assert(!memcmp(&control,&control_before,sizeof control));
        for (unsigned j = 0; j < 15; ++j) emit((uint32_t)wander[j]);
        for (unsigned k = 0; k < 31; ++k) {
            CallbackRecord *record = &game->weapons[k];
            emit(hook_address(record->callback)); emit(hook_address(record->notify));
            emit((uint16_t)record->active | (uint32_t)record->ship_index << 16 | (uint32_t)record->kind << 24);
            emit(record->kind_data[0]);
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j]; const Ship *was = &w.before[j];
            const uint32_t fields[] = {(uint32_t)s->acc[0],(uint32_t)s->acc[1],(uint32_t)s->acc[2],
                (uint32_t)s->thrust[0],(uint32_t)s->thrust[1],(uint32_t)s->thrust[2],
                (uint16_t)s->angle[0],(uint16_t)s->angle[1],(uint16_t)s->angle[2],(uint16_t)s->rate[1],(uint16_t)s->rate[2],
                (uint32_t)s->timer,(uint16_t)s->ship_class,(uint16_t)s->left_airbrake,(uint16_t)s->right_airbrake,
                (uint16_t)s->autopilot_time_left,(uint16_t)s->boost,(uint16_t)s->yaw_bias,
                s->pickup | (uint32_t)s->last_rolled_pickup << 8 | (uint32_t)s->pickup_trigger_down_held << 16,
                s->active | (uint32_t)(uint8_t)s->hover_force_coefficient << 8,
                s->handler == ai_player_hook ? 0x80119d50u : 0};
            assert(s->handler == NULL || s->handler == ai_player_hook);
            for (unsigned k = 0; k < sizeof fields / sizeof *fields; ++k) emit(fields[k]);
            int16_t lateral; memcpy(&lateral,s->track_lateral_offset_bytes,sizeof lateral);
            emit((uint16_t)lateral); emit((uint16_t)s->ai_jump_timer);
            emit((uint8_t)s->target[0] | (uint32_t)(uint8_t)s->target[1] << 8);
            if (j == slot) {
                ai_fires += s->pickup != was->pickup;
                ai_expiries += s->handler == ai_player_hook;
                ai_branches += ((s->flags ^ was->flags) & 0x2000) != 0;
            }
            memcpy(s->track_lateral_offset_bytes,was->track_lateral_offset_bytes,sizeof s->track_lateral_offset_bytes);
            s->ai_jump_timer=was->ai_jump_timer; memcpy(s->target,was->target,sizeof s->target);
            memcpy(s->acc,was->acc,sizeof s->acc); memcpy(s->thrust,was->thrust,sizeof s->thrust);
            memcpy(s->angle,was->angle,sizeof s->angle); s->rate[1]=was->rate[1]; s->rate[2]=was->rate[2];
            s->timer=was->timer; s->ship_class=was->ship_class; s->left_airbrake=was->left_airbrake;
            s->right_airbrake=was->right_airbrake; s->autopilot_time_left=was->autopilot_time_left; s->boost=was->boost;
            s->yaw_bias=was->yaw_bias; s->pickup=was->pickup;
            s->last_rolled_pickup = was->last_rolled_pickup;
            s->pickup_trigger_down_held = was->pickup_trigger_down_held;
            s->active=was->active; s->hover_force_coefficient=was->hover_force_coefficient; s->handler=was->handler;
            Racer *r = &game->racers[j];
            const uint32_t camera_hook = r->f39c == damage_other ? 0 : r->f39c == handler0 ? 0x800e9510u : r->f39c == handler1 ? 0x800ea760u
                : r->f39c == player_chase ? 0x800e8e14u : r->f39c == player_alternate ? 0x800e913cu
                : r->f39c == damage_chase ? 0x800ea0c8u : (uint32_t)(uintptr_t)r->f39c;
            emit(camera_hook); emit(r->droid.height | (uint32_t)r->droid.state << 16); emit(game->targeted[j]);
            ai_views += camera_hook == 0x800e8e14u || camera_hook == 0x800e913cu;
            r->f39c=damage_other; w.racers_before[j].f39c=damage_other;
            r->droid.height=w.racers_before[j].droid.height; r->droid.state=w.racers_before[j].droid.state;
        }
        wall_capture(&w);
        ai_calls++; ai_airborne += (w.before[slot].flags & 0x10) != 0;
        geometry_snapshot();
    }
    printf("AI handler: %u calls (%u airborne, %u pickup changes, %u camera selections, %u player returns, %u branch changes)\n",
           ai_calls,ai_airborne,ai_fires,ai_views,ai_expiries,ai_branches);
    assert(ai_airborne && ai_fires && ai_views && ai_expiries && ai_branches);
}

static unsigned pair_calls, pair_hits, pair_models, pair_sounds, pair_debris, pair_scans;
static void pair_collision_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4] = {127,15,31,63};
    static const int32_t distances[] = {0,1,7,8,639,640,641,959,960,961,-639,-640,-959,-960,1200};
    enum { COL_MODELS=0x800b0000, COL_TRANSFORMS=0x800b0100,
           COL_VERTICES=0x800b0200, COL_PRIMITIVES=0x800b0300 };
    for (unsigned n=0;n<3000;++n) {
        geometry_prepare(); *game=(GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n); w.control=(int8_t)(n%4);
        wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        const bool scan=n>=2400;
        const int32_t first=(int32_t)(n%15), second=n%16==0 ? first : (int32_t)((n/15)%15);
        const int16_t order_count=(int16_t)(1+game_random()%15);
        for (unsigned j=0;j<15;++j) {
            Ship *s=&game->ships[j];
            s->mass=n%11==0 ? -1 : (int16_t[]){1,2,80,100,32767}[game_random()%5];
            s->grid_slot=(int16_t)(j%2);
            for (unsigned a=0;a<3;++a) s->angle[a]=n%9==0 ? (int16_t)(game_random()&4095) : 0;
            if (n%4==0) {
                s->vel.vx=(int32_t)game_random(); s->vel.vy=(int32_t)game_random(); s->vel.vz=(int32_t)game_random();
            }
            s->view_mask=(uint8_t)game_random();
            if (n%8==2) s->view_mask=0xff;
            if (scan && n%5==0) { s->pos.vx=0; s->pos.vy=0; s->pos.vz=0; }
            game->racers[j].control_type=n%4==0 ? 0 : n%4==1 ? 1 : (uint8_t)(j%2);
            game->racers[j].local_view_slot=(uint8_t)(game_random()%4);
            game->order[j].ship_index=(int16_t)((j+n/15)%15);
        }
        if (!scan) {
            game->ships[second].pos=(VECTOR){1000,-100,500,game->ships[second].pos.pad};
            if (first!=second) game->ships[first].pos=(VECTOR){1000+distances[n%15],-100,500,game->ships[first].pos.pad};
        }
        ObjectHeader models[2]={0}, *table[2]={&models[0],&models[1]};
        TransformObject transforms[2]; memset(transforms,0x5b,sizeof transforms);
        VariableRecordTableEntry vertices[8]={
            {-128,-128,0},{128,-128,0},{0,128,0},{0,0,0},
            {-64,-64,-64},{64,-64,64},{0,64,64},{0,0,-64}};
        uint8_t primitives[56]; memset(primitives,0xa7,sizeof primitives);
        static const uint8_t kinds[4]={1,5,2,6}, index_offset[4]={4,4,16,12};
        for (unsigned m=0;m<2;++m) {
            transforms[m].parent=NULL;
            models[m].transform=&transforms[m]; models[m].list.table=&vertices[m*4];
            models[m].list.records=(VariableRecord *)(primitives+m*28);
            models[m].list.count=n%7==0 ? 0 : 1; models[m].list.vertex_count=4;
            const unsigned kind=(n+m)%4; uint8_t *p=primitives+m*28;
            p[0]=kinds[kind]; p[index_offset[kind]]=0; p[index_offset[kind]+1]=1; p[index_offset[kind]+2]=2;
        }
        if (n%17==0) models[1].transform=&transforms[0];
        const ObjectHeader models_before[2]={models[0],models[1]};
        const int32_t probes_before=(int32_t[]){0,1,2,-1,INT32_MIN,INT32_MAX}[game_random()%6];
        int32_t probes=probes_before;
        wall_begin(&w,52,n); emit(scan); emit((uint32_t)first); emit((uint32_t)second);
        ShipSoundChannel channels_before[24]; ShipSoundSlot slots_before[24];
        memcpy(channels_before,sound->channels,sizeof channels_before);
        memcpy(slots_before,sound->slots,sizeof slots_before);
        const ShipDamage damage=wall_damage(&w);
        const ShipWallResponse response={&damage,&input->cameras[input->geometry.selected[0]],
            w.two ? &input->cameras[input->geometry.selected[1]] : NULL,w.mode,&w.debris,&w.random,false};
        const ShipCollision in={.response=&response, .models=table, .probes=&probes, .gte=geometry_gte,
            .viewed=input->geometry.selected[0], .other_viewed=input->geometry.selected[1]};
        Gte other; memset(&other,0x99,sizeof other); const Gte other_before=other;
        ship_psyz_gte_bind(&other);
        if (scan) ship_collision_scan(game->ships,second,game->order,order_count,&in);
        else ship_pair_collision(game->ships,first,second,&in);
        assert(ship_psyz_gte_bind(geometry_gte)==&other && !memcmp(&other,&other_before,sizeof other));
        assert(!memcmp(models,models_before,sizeof models));
        emit((uint32_t)probes);
        for (unsigned m=0;m<2;++m) {
            uint32_t prefix[17]; memcpy(prefix,&transforms[m],sizeof prefix);
            for (unsigned k=0;k<17;++k) emit(prefix[k]);
            assert(transforms[m].parent==NULL);
            emit((uint32_t)transforms[m].unknown_48); emit((uint32_t)transforms[m].unknown_4c);
        }
        pair_calls++; pair_scans+=scan; pair_hits+=(game->ships[second].flags&0x80)!=0;
        pair_models+=probes_before==0 && probes==1;
        pair_sounds+=memcmp(sound->channels,channels_before,sizeof channels_before)!=0 ||
                     memcmp(sound->slots,slots_before,sizeof slots_before)!=0;
        pair_debris+=w.debris.index!=w.debris_index_before;
        wall_capture(&w); geometry_snapshot();
    }
    printf("inter-ship collision: %u calls (%u scans, %u contacts, %u precise tests, %u sound-state changes, %u debris changes)\n",
           pair_calls,pair_scans,pair_hits,pair_models,pair_sounds,pair_debris);
    assert(pair_hits && pair_models && pair_sounds && pair_debris);
}

/* Reuse a close contact with the precise probe already spent. Set the
 * contact flags to keep sound, damage and debris out of this motion test. */
static void pair_substep_cases(void)
{
    Racer racers[3] = {0};
    racers[1].control_type = racers[2].control_type = 1;
    const Ship initial[3] = {
        {.mass=90, .flags=0x80, .pos={-200,30,10,0}, .vel={16381,-75,447,0}},
        {.mass=80, .flags=0x80, .pos={180,20,90,0}, .vel={-7397,195,-300,0}},
        {.mass=70, .flags=0x80, .pos={100,15,40,0}}
    };
    Ship ships[3], pal[3];
    ShipDamage damage = {.racers=racers, .ships=ships};
    ShipWallResponse response = {.damage=&damage};
    Gte gte = {0};
    int32_t probes = 1;
    ShipCollision in = {.response=&response, .gte=&gte, .probes=&probes};
    memcpy(pal,initial,sizeof pal);
    ship_pair_collision(pal,0,1,&in);
    for (unsigned n=2; n<=8; ++n) {
        ShipContactTimes contacts = {0};
        in.contacts = &contacts;
        in.substepped = 7;
        in.frame = 0;
        in.step = (ShipMotionStep){n,n-1};
        memcpy(ships,initial,sizeof ships);
        ship_pair_collision(ships,0,1,&in);
        for (unsigned i=0; i<2; ++i) {
            assert(!memcmp(&ships[i].pos,&initial[i].pos,sizeof(VECTOR)));
            assert(!memcmp(&ships[i].vel,&pal[i].vel,sizeof(VECTOR)));
        }
        /* The same ship can still hit a different rival immediately. */
        ship_pair_collision(ships,0,2,&in);
        assert(ships[2].vel.vx != 0);
        ship_pair_collision(ships,1,2,&in);
        in.frame++;
        in.step.phase = 0;
        memcpy(ships,initial,sizeof ships);
        ship_pair_collision(ships,1,2,&in);
        assert(ships[2].vel.vx != 0); /* AI/AI still resets at the frame edge. */
        /* Change multiplier mid-cooldown. Compare fractions directly so
         * the expected boundary is independent of the simulation clock. */
        for (unsigned rate=2; rate<=8; ++rate) {
            ShipContactTimes pending = contacts;
            in.contacts = &pending;
            memcpy(ships,initial,sizeof ships);
            for (unsigned tick=0; tick<=rate; ++tick) {
                in.frame = 1 + tick/rate;
                in.step = (ShipMotionStep){rate,tick%rate};
                ship_pair_collision(ships,1,0,&in);
                if (tick*n >= (n-1)*rate) {
                    assert(ships[0].vel.vx == pal[0].vel.vx);
                    break;
                }
                assert(ships[0].vel.vx == initial[0].vel.vx);
            }
        }
    }
    puts("ship contacts: PAL impulses and pair cooldowns at 2x-8x, including rate changes");
}

static unsigned start_calls, start_skips, start_seeds, start_player, start_ai, start_views, start_feedback;
static void start_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4]={127,15,31,63};
    static const int32_t timers[]={INT32_MIN,-1,0,1,75,331,332,333,INT32_MAX};
    static const int32_t scales[]={0,1,2,3,-1,INT32_MIN,INT32_MAX,65536};
    static const int16_t angles[]={INT16_MIN,-64,-63,-62,-1,0,1,INT16_MAX};
    for (unsigned n=0;n<3000;++n) {
        geometry_prepare(); *game=(GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n); wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        const unsigned slot=game_random()%15, viewed=game_random()%15;
        const int32_t scale=scales[game_random()%8], shift=(int32_t[]){0,1,2,3,31,32,-1}[game_random()%7];
        const int32_t blend=(int32_t)(game_random()%3);
        int32_t wander[15],countdown=(int32_t)game_random(),launch=(int32_t)game_random();
        int8_t started=(int8_t)game_random();
        for (unsigned j=0;j<15;++j) wander[j]=(int32_t)game_random();
        for (unsigned j=0;j<15;++j) {
            game->ships[j].ship_index=(uint8_t)(game_random()%15);
            game->racers[j].ship_index=(uint8_t)(game_random()%15);
            game->ships[j].flags_ec &= ~0x8000u;
        }
        Ship *ship=&game->ships[slot];
        ship->timer=timers[game_random()%9]; ship->phase0=(int32_t)game_random();
        ship->pos.vy=(int32_t)game_random(); ship->angle[1]=angles[game_random()%8];
        ship->left_airbrake=(int16_t)game_random(); ship->right_airbrake=(int16_t)game_random();
        ship->thrust_scalar=(int16_t)game_random(); ship->base_max_thrust=(int16_t)game_random();
        if (n%10==0) game->ships[viewed].flags_ec |= 0x8000;
        ControlState control={0}; control.flags=game_random() & 0x4c02u;
        control.pressed_flags=game_random() & 0x1000u; control.throttle_axis=(uint8_t)game_random();
        if (n%16==0) {
            game->ships[viewed].flags_ec &= ~0x8000u;
            ship->base_max_thrust=400; ship->thrust_scalar=250;
            control.flags=2; control.throttle_axis=131;
            game->racers[slot].control_type=0; game->racers[slot].participant_enabled=1;
        }
        if (n%16==1) {
            game->ships[viewed].flags_ec &= ~0x8000u;
            ship->base_max_thrust=-200; ship->thrust_scalar=-255;
            control.flags=2; control.throttle_axis=205;
        }
        const ControlState control_before=control;
        wall_begin(&w,53,n); emit(slot); emit(viewed);
        const bool skipped=(w.before[viewed].flags_ec & 0x8000)!=0;
        const ShipStartControl in = {
            .view = {game->racers,game->ships,blend,w.two,handler0,player_chase,handler1,player_alternate},
            .wander = wander, .countdown = &countdown, .launch = &launch, .started = &started,
            .viewed = (int32_t)viewed, .speed_scale = scale, .physics_shift = shift,
        };
        ship_start_control(game->ships,(int32_t)slot,&control,&in);
        assert(!memcmp(&control,&control_before,sizeof control));
        for (unsigned j=0;j<15;++j) emit((uint32_t)wander[j]);
        emit((uint32_t)countdown); emit((uint32_t)launch); emit((uint8_t)started);
        for (unsigned j=0;j<15;++j) {
            Ship *s=&game->ships[j]; const Ship *was=&w.before[j];
            assert(s->handler==NULL || s->handler==ship_player_control || s->handler==ship_ai_control);
            const uint32_t handler=s->handler==NULL ? 0 : s->handler==ship_player_control ? 0x80119d50u : 0x800e2d00u;
            assert(!handler || handler==0x80119d50u || handler==0x800e2d00u);
            emit(handler); emit((uint32_t)s->timer); emit((uint32_t)s->phase0);
            emit((uint16_t)s->angle[1]); emit((uint16_t)s->left_airbrake); emit((uint16_t)s->right_airbrake);
            start_player+=handler==0x80119d50u; start_ai+=handler==0x800e2d00u;
            s->handler=was->handler; s->timer=was->timer; s->phase0=was->phase0;
            s->angle[1]=was->angle[1]; s->left_airbrake=was->left_airbrake; s->right_airbrake=was->right_airbrake;
            Racer *r=&game->racers[j];
            const uint32_t camera=r->f39c==damage_other ? 0 : r->f39c==handler0 ? 0x800e9510u : r->f39c==handler1 ? 0x800ea760u
                : r->f39c==player_chase ? 0x800e8e14u : r->f39c==player_alternate ? 0x800e913cu : 0x800ea0c8u;
            emit(camera); start_views+=camera==0x800e8e14u || camera==0x800e913cu || camera==0x800ea760u;
            start_feedback+=r->feedback.effect_payload==0xcc && w.racers_before[j].feedback.effect_payload!=0xcc;
            r->f39c=damage_other; w.racers_before[j].f39c=damage_other;
        }
        start_calls++; start_skips+=skipped; start_seeds+=!skipped && w.before[slot].timer==332;
        wall_capture(&w); geometry_snapshot();
    }
    printf("race-start handler: %u calls (%u skipped, %u phase seeds, %u player handoffs, %u AI handoffs, %u camera selections, %u feedback requests)\n",
           start_calls,start_skips,start_seeds,start_player,start_ai,start_views,start_feedback);
    assert(start_skips && start_seeds && start_player && start_ai && start_views && start_feedback);
}

static uint32_t frame_section_id(const Section *section)
{
    if (!section) return 0;
    for (unsigned i=0;i<8;++i) if (section==&game->ring[i]) return i+1;
    abort();
}
static uint32_t frame_handler_id(void (*handler)())
{
    if (!handler) return 0;
    if (handler==ship_start_control) return 0x801196cc;
    if (handler==ship_ai_hover) return 0x800e5088;
    if (handler==ship_player_control) return 0x80119d50;
    if (handler==ship_ai_control) return 0x800e2d00;
    if (handler==ship_track_return) return 0x800ef810;
    abort();
}
static uint32_t frame_camera_id(void (*handler)(ViewCamera *,Racer *))
{
    if (handler==damage_other) return 0;
    if (handler==damage_chase) return 0x800ea0c8;
    if (handler==handler0) return 0x800e9510;
    if (handler==handler1) return 0x800ea760;
    if (handler==player_chase) return 0x800e8e14;
    if (handler==player_alternate) return 0x800e913c;
    abort();
}
static unsigned frame_calls,frame_handlers[5],frame_inactive,frame_compactions,frame_contacts,frame_resets;
static void frame_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4]={127,15,31,63};
    static void (*const handlers[5])()={ship_start_control,ship_ai_hover,ship_player_control,ship_ai_control,ship_track_return};
    enum { FRAME_MODELS=0x800b0000,FRAME_TRANSFORMS=0x800b0100,
           FRAME_VERTICES=0x800b0200,FRAME_PRIMITIVES=0x800b0300,FRAME_RESETS=0x800b1000 };
    for (unsigned n=0;n<300;++n) {
        geometry_prepare(); *game=(GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n); wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        w.control=0; w.mode=2; w.phase=n%3==0 ? 1 : 6; w.flags.height_gate=0;
        WallStrip strip={4,1,1000,1500,{0,0,0}};
        wall_strip_points(&strip); wall_strip_faces(&strip,false); game->faces[0].flags|=1;
        Section *ring=game->ring;
        for (unsigned k=0;k<8;++k) {
            ring[k]=(Section){0}; ring[k].prev=&ring[(k+7)%8]; ring[k].next=&ring[(k+1)%8];
            ring[k].pos[0]=(int32_t)k*2000-10000; ring[k].face_count=2; ring[k].route=(uint16_t)k;
            ring[k].flags=k==3 ? 2 : 0;
        }
        game->circuit=(Circuit){32,64,8,game->points,game->faces,ring,0,0,{0}};
        int16_t count=(int16_t[]){0,1,2,3,7,15}[n%6], count_before=count;
        int16_t entrants[15]; int32_t wander[15],countdown=(int32_t)game_random(),launch=(int32_t)game_random();
        int8_t started=(int8_t)game_random(); int32_t probes=(int32_t)(1+game_random()%100);
        int32_t random=(int32_t)(game_random()|1u), durations[13];
        const int32_t random_a=(int32_t)game_random(),random_b=(int32_t)game_random();
        const int32_t scale=1+(int32_t)(n%3), shift=(int32_t)(n%3);
        const int32_t viewed=input->geometry.selected[0], selected=(int32_t)(n%15);
        uint8_t divisor=1,reserved=0,type8=0; int16_t levels[2]={0,0};
        RacerResetBlock resets[2]; memset(resets,0x6b,sizeof resets);
        const RacerResetBlock resets_before[2]={resets[0],resets[1]};
        SpeedClass speed_class={0}; speed_class.route=0;
        for (unsigned k=0;k<13;++k) durations[k]=20+(int32_t)k;
        for (unsigned k=0;k<15;++k) wander[k]=(int32_t)(game_random()%257)-128;
        for (unsigned j=0;j<15;++j) {
            entrants[j]=(int16_t)j;
            game->order[j]=(ShipListEntry){(int16_t)game_random(),(int16_t)((j+n/6)%15)};
            game->laps[j].pos=(int16_t)(n%4==0 ? 10 : j*3);
            Ship *s=&game->ships[j]; Racer *r=&game->racers[j];
            s->section=&ring[0]; s->last_section=&ring[7]; s->ship_index=(uint8_t)j; s->grid_slot=(int16_t)(j%2);
            s->lap_slot=(int16_t)j; s->flags=0x40 | (n%2 ? 0x80u : 0u); s->flags_ec=0;
            if (n%11==0 || (j+n)%7==0) s->flags_ec=0x8000;
            s->pos=(VECTOR){500+(int32_t)j*5,100,500+(int32_t)j*7,0};
            s->vel=(VECTOR){(int32_t)j*2,0,100,0}; s->dir[0]=0;s->dir[1]=0;s->dir[2]=4096;
            for (unsigned axis=0;axis<3;++axis) { s->angle[axis]=0;s->rate[axis]=0;s->acc[axis]=0;s->thrust[axis]=0; }
            s->mass=140;s->base_drag_divisor=900;s->ground_response_divisor=100;s->steering_response=100;s->yaw_rate_limit=400;
            s->skip_ground_angles=0;s->base_max_thrust=400;s->thrust_scalar=250;s->left_airbrake=s->right_airbrake=0;
            s->speed=4000;s->speed_cap=9000;s->speed_add=20;s->boost=0;s->ship_class=0;
            s->autopilot_time_left=0;s->ai_jump_timer=0;s->hover_force_coefficient=0;s->lap_number=0;s->update_displacement=30;s->active=1;
            s->pickup=0;s->timer=(int32_t[]){332,1,0,75}[(j+n)%4];s->phase0=100;
            s->view_mask=0xff;
            r->control_type=j==0 ? 0 : 1;r->participant_enabled=1;r->local_view_slot=1;r->ship_index=(uint8_t)j;
            r->place=(uint8_t)j;r->flags_0c=(j+n)%3==0 ? 2u : (j+n)%3==1 ? 0x4000u : 0;
            r->pressed_control_flags=(j+n)%4==0 ? 0x1000u : 0;r->previous_control_flags=0;
            r->target_19=128;r->target_1a=128;r->pitch_axis=128;
            r->target[0]=1000;r->target[1]=-500;r->target[2]=0;r->target_section=&ring[0];
            r->wingtip_trail_0=&resets[0];r->wingtip_trail_1=&resets[j==14 || n%7==0 ? 0 : 1];
            w.arrays[2][j]=-1;
            const unsigned kind=(j+n)%5;
            if (kind==4) { s->timer=n%2 ? 500 : 450;s->flags|=1; }
            s->handler=handlers[kind];
        }
        if (n%9==0) { game->racers[14].control_type=0;game->ships[14].flags_ec|=0x8000; }
        for (int16_t k=0;k<count;++k) {
            const int32_t id=game->order[k].ship_index;
            if (!(game->ships[id].flags_ec&0x8000)) frame_handlers[(id+n)%5]++;
        }
        ObjectHeader models[2]={0},*model_table[2]={&models[0],&models[1]};
        TransformObject transforms[2];memset(transforms,0x5b,sizeof transforms);
        VariableRecordTableEntry vertices[8]={{-128,-128,0},{128,-128,0},{0,128,0},{0,0,0},
            {-64,-64,-64},{64,-64,64},{0,64,64},{0,0,-64}};
        uint8_t primitives[24]={0};
        for (unsigned k=0;k<2;++k) {
            transforms[k].parent=NULL;models[k].transform=&transforms[k];
            models[k].list.table=&vertices[k*4];models[k].list.vertex_count=4;models[k].list.count=1;
            models[k].list.records=(VariableRecord *)(primitives+k*12);primitives[k*12]=1;
            primitives[k*12+4]=0;primitives[k*12+5]=1;primitives[k*12+6]=2;
        }
        wall_begin(&w,54,n); emit((uint16_t)count_before);emit((uint32_t)selected);
        const ShipDamage damage=wall_damage(&w);
        const ShipPhysics physics={
            {{&damage,&input->cameras[input->geometry.selected[0]],w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
              w.mode,&w.debris,&w.random},&game->circuit,0,viewed,levels,geometry_gte,NULL,0},
            {game->racers,w.arrays[2],sound,spatial,&input->cameras[input->geometry.selected[0]],
             w.two ? &input->cameras[input->geometry.selected[1]] : NULL,scale,shift,{0}}, .rescue = ship_track_return};
        const ShipDrain drain={.targeted=game->targeted};
        const ShipWeapons weapons={.records=game->weapons,.ships=game->ships,.racers=game->racers,.durations=durations,
            .sound=sound,.spatial=spatial,.viewed=viewed,.drain=&drain};
        const ShipPickupButtons pickups={{&weapons,&type8,ship_ai_control},&random,&reserved,w.two,0};
        const ShipViewToggle view={game->racers,game->ships,0,w.two,handler0,player_chase,handler1,player_alternate};
        const ShipPlayerControl player = {
            .physics = &physics, .damage = &damage, .view = view,
            .pickups = &pickups, .steering_divisor = &divisor, .thrust_multiplier = 1,
        };
        const ShipAvoidance avoidance={&game->circuit,game->racers,wander,random_a,random_b};
        ShipAiControl ai={&avoidance,&pickups.install,view,game->laps,game->order,entrants,w.arrays[1],&speed_class,
            geometry_gte,ship_player_control,scale,shift,0,viewed,8,count,0,15,0,0,3};
        const ShipTrackReturn rescue={game->racers,geometry_gte,scale,shift,viewed,ship_player_control};
        const ShipStartControl start = {
            .view = view, .wander = wander, .countdown = &countdown, .launch = &launch, .started = &started,
            .viewed = viewed, .speed_scale = scale, .physics_shift = shift,
        };
        const ShipControllers controllers={&player,&ai,&rescue,&start};
        const ShipCollision collision={.response=&physics.wall.response, .models=model_table, .probes=&probes,
            .gte=geometry_gte, .viewed=viewed, .other_viewed=input->geometry.selected[1]};
        const ShipUpdate in={game->racers,game->laps,game->order,&count,&game->circuit,geometry_gte,&controllers,&collision,viewed,selected,w.phase};
        Gte alien;memset(&alien,0x9d,sizeof alien);const Gte alien_before=alien;
        ship_psyz_gte_bind(&alien);ship_update(game->ships,&in);
        assert(ship_psyz_gte_bind(geometry_gte)==&alien && !memcmp(&alien,&alien_before,sizeof alien));
        emit((uint16_t)count);emit((uint32_t)probes);emit(divisor);emit((uint32_t)random);emit(reserved);
        emit((uint32_t)countdown);emit((uint32_t)launch);emit((uint8_t)started);
        for (unsigned j=0;j<15;++j) emit((uint32_t)wander[j]);
        for (unsigned j=0;j<15;++j) {
            emit((uint16_t)game->order[j].lap_position | (uint32_t)(uint16_t)game->order[j].ship_index<<16);
            Ship *s=&game->ships[j];
            for (unsigned offset=0;offset<offsetof(Ship,handler);offset+=4) {uint32_t value;memcpy(&value,(const uint8_t *)s+offset,4);emit(value);}
            emit(frame_handler_id(s->handler));emit(frame_section_id(s->section));emit(frame_section_id(s->last_section));
            for (unsigned offset=offsetof(Ship,flags);offset<sizeof *s;offset+=4) {uint32_t value;memcpy(&value,(const uint8_t *)s+offset,4);emit(value);}
            frame_contacts+=(s->flags&0x80)!=0;
            *s=w.before[j];
            Racer *r=&game->racers[j];const Racer *was=&w.racers_before[j];
            emit(frame_camera_id(r->f39c));emit((uint16_t)r->droid.height | (uint32_t)r->droid.state<<16);
            for (unsigned a=0;a<3;++a) emit((uint32_t)r->target[a]);emit(frame_section_id(r->target_section));
            r->f39c=damage_other;w.racers_before[j].f39c=damage_other;r->droid.height=was->droid.height;r->droid.state=was->droid.state;
            memcpy(r->target,was->target,sizeof r->target);r->target_section=was->target_section;
        }
        for (unsigned k=0;k<sizeof resets/4;++k) {uint32_t value;memcpy(&value,(const uint8_t *)resets+k*4,4);emit(value);}
        for (unsigned k=0;k<2;++k) {
            uint32_t prefix[17];memcpy(prefix,&transforms[k],sizeof prefix);
            for (unsigned j=0;j<17;++j) emit(prefix[j]);
            assert(transforms[k].parent==NULL);emit((uint32_t)transforms[k].unknown_48);emit((uint32_t)transforms[k].unknown_4c);
        }
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1]<<16);
        frame_calls++;frame_inactive+=n%11==0;frame_compactions+=count!=count_before;
        frame_resets+=memcmp(resets,resets_before,sizeof resets)!=0;
        wall_capture(&w);geometry_snapshot();
    }
    printf("ship frame: %u calls (%u inactive, %u compacted, %u contact flags, %u reset frames; %u/%u/%u/%u/%u controllers)\n",
        frame_calls,frame_inactive,frame_compactions,frame_contacts,frame_resets,
        frame_handlers[0],frame_handlers[1],frame_handlers[2],frame_handlers[3],frame_handlers[4]);
    assert(frame_inactive && frame_compactions && frame_contacts && frame_resets);
    for (unsigned k=0;k<5;++k) assert(frame_handlers[k]);
}

/* Race rules ending in sound: pause request 8012b590, challenge checkpoint
 * 8010e71c and kill zones 80156b8c. Four hazard sections index runs of 16
 * faces, each with a flag-1 face, on the shared circuit. */
static unsigned rule_pauses, rule_opens, rule_checkpoints, rule_expiries, rule_bonuses, rule_zones, rule_bursts;
static void checkpoint_player(void) { abort(); }
static void rule_track(void)
{
    for (unsigned f = 0; f < 64; ++f) {
        TrackFace *face = &game->faces[f];
        for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
        face->flags = (uint8_t)(face->flags & ~1u);
        if (game_random() % 4 == 0) face->flags |= 1;
    }
    for (unsigned s = 0; s < 4; ++s) {
        Section *section = &game->hazard_sections[s];
        memset(section, 0, sizeof *section);
        section->face = (int16_t)(s * 16);
        section->route = (int16_t)(game_random() % 5);
        game->faces[s * 16 + game_random() % 16].flags |= 1;
    }
    game->circuit.faces = game->faces;
}
static void pause_request_cases(void)
{
    for (unsigned n = 0; n < 1200; ++n) {
        prepare(); memset(game, 0x4e, sizeof *game);
        const int32_t index = (int32_t)(n % 15), mode = (int32_t[]){0,1,2,2,3}[game_random() % 5];
        const int32_t clock = (int32_t[]){4,5,6,0,-1}[game_random() % 5];
        int32_t wrecks[15];
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            r->destroyed = (uint8_t)(game_random() % 3 ? 0 : 1 + game_random() % 3);
            r->pressed_pad_buttons = (uint16_t)(game_random() & ~(8u | 0x4000u));
            if (game_random() % 2) r->pressed_pad_buttons |= 8;
            if (game_random() % 2) r->pressed_pad_buttons |= 0x4000;
            wrecks[i] = (int32_t)(game_random() % 9) - 1;
        }
        CountdownState countdown;
        for (unsigned b = 0; b < sizeof countdown; ++b) ((uint8_t *)&countdown)[b] = (uint8_t)game_random();
        countdown.halt = (uint8_t)(game_random() % 3 ? 0 : 1);
        countdown.run_on = countdown.halt_changed = 0;
        begin(); emit(70); emit(n);
        const ShipPauseRequest in = {game->racers, wrecks, &countdown, sound, spatial, mode, clock};
        ship_pause_request(&in, index);
        rule_opens += countdown.halt_changed == 1 && countdown.run_on == 1 &&
                      game->racers[index].pressed_pad_buttons == 0;
        emit(game->racers[index].pressed_pad_buttons);
        for (unsigned b = 0; b < sizeof countdown; ++b) emit(((const uint8_t *)&countdown)[b]);
        snapshot(); ++rule_pauses;
    }
}
static void checkpoint_cases(void)
{
    static const int16_t times[] = {100,200,300,400,500,600,250,1,0,-1,-100,INT16_MIN,INT16_MAX};
    for (unsigned n = 0; n < 3000; ++n) {
        prepare(); memset(game, 0x5c, sizeof *game);
        rule_track();
        const int32_t index = (int32_t)(n % 15);
        const int32_t phase = (int32_t[]){0,0,8,7,1}[game_random() % 5];
        const uint8_t lap_select = (uint8_t)(game_random() % 4), route_option = (uint8_t)(game_random() % 4 != 0);
        uint8_t laps[4];
        for (unsigned k = 0; k < 4; ++k) laps[k] = (uint8_t)(1 + game_random() % 5);
        CountdownState countdown;
        for (unsigned b = 0; b < sizeof countdown; ++b) ((uint8_t *)&countdown)[b] = 0;
        if (game_random() % 6 == 0) countdown.countdown_phase = 1;
        if (game_random() % 5 == 0) countdown.halt = 1;
        if (game_random() % 2) countdown.run_on = 1;
        int32_t wrecks[15], flashes[15];
        FaceSlot bonuses[3];
        for (unsigned i = 0; i < 3; ++i)
            bonuses[i] = (FaceSlot){(int16_t)(game_random() % 5), (int16_t)(game_random() % 12),
                                    (int16_t)game_random()};
        for (unsigned i = 0; i < 15; ++i) {
            Racer *r = &game->racers[i];
            r->control_type = (uint8_t)(game_random() % 3 == 0);
            r->participant_enabled = (uint8_t)(game_random() % 3 != 0);
            r->destroyed = (uint8_t)(game_random() % 8 == 0);
            r->checkpoint_time_remaining = times[game_random() % 13];
            for (unsigned k = 0; k < 3; ++k) r->checkpoint_bonus_last_laps[k] = (int16_t)((int32_t)(game_random() % 7) - 1);
            Ship *s = &game->ships[i];
            s->section = &game->hazard_sections[game_random() % 4];
            s->lap_number = (int8_t)((int32_t)(game_random() % 8) - 1);
            s->autopilot_time_left = (int16_t)((int32_t)(game_random() % 3) - 1);
            s->flags_ec = game_random();
            s->handler = NULL;
            s->rate[0] = (int16_t)game_random();
            wrecks[i] = game_random() % 2 ? -1 : (int32_t)(game_random() % 6);
            flashes[i] = (int32_t)game_random();
        }
        begin(); emit(71); emit(n);
        Ship before[15]; Racer racers_before[15];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        const ShipChallengeCheckpoint in = {game->racers, game->ships, &countdown, wrecks, flashes,
                                            checkpoint_player, sound, spatial, phase, laps[lap_select],
                                            route_option};
        ship_challenge_checkpoint(&in, bonuses, index);
        for (unsigned j = 0; j < 15; ++j) {
            Ship a = game->ships[j], b = before[j];
            emit(a.flags_ec); emit((uint16_t)a.autopilot_time_left); emit((uint16_t)a.rate[0]);
            emit(a.handler == checkpoint_player);
            rule_expiries += a.handler != b.handler;
            a.flags_ec = b.flags_ec; a.autopilot_time_left = b.autopilot_time_left; a.rate[0] = b.rate[0]; a.handler = b.handler;
            assert(!memcmp(&a, &b, sizeof a));
            Racer ra = game->racers[j], rb = racers_before[j];
            emit((uint16_t)ra.checkpoint_time_remaining);
            for (unsigned k = 0; k < 3; ++k) emit((uint16_t)ra.checkpoint_bonus_last_laps[k]);
            rule_bonuses += ra.checkpoint_time_remaining != rb.checkpoint_time_remaining;
            ra.checkpoint_time_remaining = rb.checkpoint_time_remaining; memcpy(ra.checkpoint_bonus_last_laps, rb.checkpoint_bonus_last_laps, sizeof ra.checkpoint_bonus_last_laps);
            assert(!memcmp(&ra, &rb, sizeof ra));
            emit((uint32_t)flashes[j]);
        }
        snapshot(); ++rule_checkpoints;
    }
}
static void kill_zone_cases(void)
{
    static const int32_t masks[] = {127,15,0,31};
    static WallWorld w;
    for (unsigned n = 0; n < 1500; ++n) {
        geometry_prepare(); memset(game, 0x2d, sizeof *game);
        wall_cameras_draw(&w, n);
        w.mode = 0;
        wall_damage_draw(&w, n);
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, n % 16 == 7);
        rule_track();
        for (unsigned i = 0; i < 15; ++i) {
            game->ships[i].section = &game->hazard_sections[game_random() % 4];
            if (game_random() % 3 == 0) game->faces[game->ships[i].section->face].flags |= 0x41;
        }
        const uint8_t burst_mode = (uint8_t)(game_random() % 3);
        CountdownState countdown = {0};
        countdown.countdown_phase = (uint8_t)(game_random() % 4 == 0);
        countdown.halt = (uint8_t)(game_random() % 2);
        wall_begin(&w, 72, n);
        const ShipDamage damage = wall_damage(&w);
        const ShipDebrisBurst burst = {game->ships, game->racers, input->geometry.selected[0],
                                       input->geometry.selected[1], w.two, burst_mode, {0}, NULL};
        const ShipKillZones in = {game->ships, game->racers, &game->circuit, &damage, sound, spatial,
                                  &w.debris, &w.random, &burst, input->geometry.selected[0],
                                  ship_countdown(countdown.halt, countdown.countdown_phase)};
        ship_kill_zones(&in);
        assert(w.debris.records == game->missile_debris);
        rule_bursts += w.debris.index != w.debris_index_before;
        wall_capture(&w);
        geometry_snapshot(); ++rule_zones;
    }
}
/* Rescue droid: steer 800efce8 and
 * update 800f0014, on the eight-section ring with ship 0. */
#define GAME_DROID 0x80068800u
static unsigned droid_steers, droid_updates, droid_landings, droid_expiries;
static void droid_handler(void) { abort(); }
static int32_t droid_coordinate(void)
{
    return game_random() % 5 == 0 ? (int32_t)game_random() : (int32_t)(game_random() % 60000) - 30000;
}
/* Keep the retired retail values in the capture without changing the RNG stream. */
static uint16_t droid_retired_halfwords[3];
static uint8_t droid_retired_4d;
static void droid_prepare(ShipDroid *droid)
{
    prepare(); memset(game, 0x3c, sizeof *game);
    for (unsigned k = 0; k < 8; ++k) {
        Section *s = &game->ring[k];
        memset(s, 0, sizeof *s);
        s->next = &game->ring[(k + 1) % 8]; s->prev = &game->ring[(k + 7) % 8];
        for (unsigned a = 0; a < 3; ++a) s->pos[a] = droid_coordinate();
    }
    memset(droid, 0, sizeof *droid);
    droid->section = &game->ring[game_random() % 8];
    droid_retired_halfwords[0] = (uint16_t)game_random();
    droid->pos = (VECTOR){droid_coordinate(), droid_coordinate(), droid_coordinate(), (int32_t)game_random()};
    for (unsigned a = 0; a < 3; ++a) {
        droid->vel[a] = game_random() % 4 ? (int32_t)(game_random() % 200000) - 100000 : (int32_t)game_random();
        droid->push[a] = (int32_t)game_random();
    }
    droid->yaw = (int16_t)game_random(); droid->pitch = (int16_t)game_random();
    droid->roll = (int16_t)game_random(); droid->turn = (int16_t)game_random();
    droid_retired_halfwords[1] = (uint16_t)game_random(); droid_retired_halfwords[2] = (uint16_t)game_random();
    droid->timer = (int16_t)(game_random() % 4 ? (int32_t)(game_random() % 600) - 50 : (int32_t)game_random());
    droid->handler = droid_handler;
    droid_retired_4d = (uint8_t)game_random();
    droid->height = (int16_t)(game_random() % 4 ? (int32_t)(game_random() % 2000) - 200 : (int32_t)game_random());
}
static void droid_emit(const ShipDroid *d)
{
    assert(d->handler == droid_handler && d->section >= game->ring && d->section < game->ring + 8);
    emit((uint32_t)(d->section - game->ring)); emit(droid_retired_halfwords[0]);
    emit((uint32_t)d->pos.vx); emit((uint32_t)d->pos.vy); emit((uint32_t)d->pos.vz); emit((uint32_t)d->pos.pad);
    for (unsigned a = 0; a < 3; ++a) { emit((uint32_t)d->vel[a]); emit((uint32_t)d->push[a]); }
    emit((uint16_t)d->yaw); emit((uint16_t)d->pitch); emit((uint16_t)d->roll); emit((uint16_t)d->turn);
    emit(droid_retired_halfwords[1]); emit(droid_retired_halfwords[2]); emit((uint16_t)d->timer);
    emit(d->state); emit(droid_retired_4d); emit((uint16_t)d->height);
}
static void droid_steer_cases(void)
{
    for (unsigned n = 0; n < 2000; ++n) {
        ShipDroid droid; droid_prepare(&droid);
        droid.state = (uint8_t)game_random();
        if (n % 3 == 0) droid.pos = (VECTOR){droid.section->pos[0], (int32_t)((uint32_t)droid.section->pos[1] - 3000u),
                                             droid.section->pos[2], 0};
        begin(); emit(73); emit(n);
        ship_droid_steer(&droid);
        droid_emit(&droid);
        snapshot(); ++droid_steers;
    }
}
static void droid_update_cases(void)
{
    static const int32_t speed_scales[] = {1,2,3,4,1,2,-1,0x7fff,0x10001,-300};
    for (unsigned n = 0; n < 3000; ++n) {
        ShipDroid droid; droid_prepare(&droid);
        droid.state = (uint8_t[]){2,2,2,3,3,3,0,1,4,255}[n % 10];
        Ship *ship = &game->ships[0];
        ship->pos = (VECTOR){droid_coordinate(), droid_coordinate(), droid_coordinate(), (int32_t)game_random()};
        for (unsigned a = 0; a < 3; ++a)
            ship->dir[a] = game_random() % 4 ? (int32_t)(game_random() % 8193) - 4096 : (int32_t)game_random();
        ship->angle[0] = (int16_t)game_random();
        ship->flags = game_random();
        ship->section = &game->ring[game_random() % 8];
        ship->ship_index = (uint8_t)(game_random() % 15);
        const Ship ship_before = *ship;
        int16_t clock = (int16_t)game_random();
        const int32_t speed_scale = speed_scales[game_random() % 10];
        const int32_t viewed = (int32_t)(game_random() % 15);
        CountdownState countdown = {0};
        countdown.countdown_phase = (uint8_t)(game_random() % 4 == 0);
        countdown.halt = (uint8_t)(game_random() % 2);
        const uint8_t state = droid.state;
        begin(); emit(74); emit(n);
        const ShipDroidFrame frame = {sound, spatial, &clock, speed_scale, viewed,
                                      ship_countdown(countdown.halt, countdown.countdown_phase)};
        ship_droid_update(&droid, ship, &frame);
        assert(!memcmp(ship, &ship_before, sizeof ship_before));
        droid_landings += state == 2 && droid.state == 3;
        droid_expiries += state == 3 && droid.state == 0;
        droid_emit(&droid); emit((uint16_t)clock);
        snapshot(); ++droid_updates;
    }
}
static void sound_game_cases(void)
{
    assert((game = calloc(1, sizeof *game)));
    pickup_sound_cases();
    mine_hit_cases();
    target_cases();
    pad_cases();
    gate_hazard_cases();
    damage_cases();
    projectile_cases();
    shield_cases();
    status_cases();
    mine_update_cases();
    wave_cases();
    missile_cases(false);
    missile_cases(true);
    launcher_cases();
    mine_launcher_cases();
    wave_launcher_cases(1200, false);
    projectile_launcher_cases();
    homing_launcher_cases();
    wave_launcher_cases(96, true);
    drain_launcher_cases();
    drain_update_cases();
    missile_launcher_cases();
    targeted_launcher_cases();
    gate_launcher_cases();
    pickup_install_cases();
    pickup_button_cases();
    surface_contact_cases();
    wall_response_cases();
    wall_contact_cases();
    wall_collision_cases();
    projection_cases();
    physics_cases();
    player_cases();
    ai_cases();
    pair_collision_cases();
    pair_substep_cases();
    start_cases();
    frame_cases();
    pause_request_cases();
    checkpoint_cases();
    kill_zone_cases();
    printf("race rules: %u pause requests (%u opened), %u checkpoints (%u expiries, %u bonuses), "
           "%u kill-zone passes (%u with debris)\n", rule_pauses, rule_opens, rule_checkpoints,
           rule_expiries, rule_bonuses, rule_zones, rule_bursts);
    assert(rule_opens && rule_expiries && rule_bonuses && rule_bursts);
    droid_steer_cases();
    droid_update_cases();
    missile_lock_cases();
    printf("rescue droid: %u steers, %u updates (%u landings, %u expiries)\n", droid_steers, droid_updates,
           droid_landings, droid_expiries);
    assert(droid_landings && droid_expiries);
    assert(lock_sets && lock_clears && lock_forward_calls && lock_fallbacks && lock_double_assigns);
    printf("missile lock-on: %u calls (%u sets, %u clears, %u forward path, %u fallbacks, %u double assignments)\n",
           lock_calls, lock_sets, lock_clears, lock_forward_calls, lock_fallbacks, lock_double_assigns);
    assert(mine_hits && target_sets && target_clears && pad_collections && pad_sounds && hazard_weapons &&
           hazard_near && hazard_far && hazard_both && hazard_feedback);
    assert(damage_wrecks && damage_shields && damage_warnings && damage_feedback && damage_clamped && damage_ignored);
    assert(damage_cheat_self && damage_cheat_other && damage_cheat_early && damage_cheat_wreck);
    assert(projectile_holds && projectile_launches && projectile_hits && projectile_shielded && projectile_marked &&
           projectile_walls && projectile_wakes && projectile_kills && projectile_clears);
    assert(shield_warnings && shield_expiries && shield_stops);
    assert(status_warnings && status_expiries && status_stops && status_leads);
    assert(mine_update_expiries && mine_update_hits && mine_update_shielded && mine_update_kills);
    assert(wave_steps && wave_hits && wave_throws && wave_clears && wave_reservations && wave_expiries &&
           wave_full_flattens && wave_kills && wave_negative && wave_long);
    assert(missile_reflects[0] && missile_hits[0] && missile_shielded[0] && missile_zero_hits[0] &&
           missile_walls[0] && missile_trails[0] && missile_mine_hits[0] && missile_kills[0] && missile_heights[0]);
    assert(missile_reflects[1] && missile_hits[1] && missile_shielded[1] && missile_zero_hits[1] &&
           missile_walls[1] && missile_trails[1] && missile_mine_hits[1] && missile_kills[1] &&
           missile_fallbacks && missile_double_trails);
    assert(launch_starts && launch_muted && launch_unsampled);
    assert(mine_launches && mine_full && mine_counts && mine_sounds);
    assert(wave_launches && wave_counts && wave_ahead && wave_behind);
    assert(projectile_launch_starts && projectile_launch_counts && projectile_launch_held);
    assert(homing_launch_busy && homing_launch_sides[0] && homing_launch_sides[1]);
    assert(wave_dot_ahead == 64 && wave_dot_behind == 32);
    assert(drain_launches && drain_launch_slow && drain_launch_misses);
    assert(drain_moves && drain_running && drain_swaps && drain_stops && drain_kills && drain_floors);
    for (unsigned k = 0; k < 3; ++k) assert(missile_launches[k] && missile_launch_full[k]);
    assert(missile_launch_type_zero);
    assert(targeted_launches && targeted_launch_full && targeted_launch_untargeted);
    for (unsigned k = 0; k < 2; ++k) assert(targeted_launch_consumed[k]);
    for (unsigned k = 0; k < 3; ++k) assert(targeted_launch_sides[k]);
    assert(gate_launch_flag2 && gate_launch_wide && gate_launch_negative && gate_launch_wrapped);
    printf("sound game rules: %u pickup sounds, %u mine checks (%u hits), %u target checks (%u set, %u cleared), "
           "%u pad updates (%u collections, %u sounds), %u gate hazard updates (%u weapons, %u near, %u far, "
           "%u both sides, %u feedback)\n",
           pickup_calls, mine_calls, mine_hits, target_calls, target_sets, target_clears,
           pad_calls, pad_collections, pad_sounds, hazard_calls, hazard_weapons, hazard_near, hazard_far,
           hazard_both, hazard_feedback);
    printf("damage: %u calls (%u wrecks, %u shield exits, %u low-energy warnings, %u feedback lanes, "
           "%u clamped to zero, %u without effect)\n", damage_calls, damage_wrecks, damage_shields,
           damage_warnings, damage_feedback, damage_clamped, damage_ignored);
    printf("damage cheat: %u self clears, %u other clears, %u early exits, %u wrecks prevented\n",
           damage_cheat_self, damage_cheat_other, damage_cheat_early, damage_cheat_wreck);
    printf("projectile: %u calls (%u holds, %u launches, %u hits, %u shielded, %u marked, %u walls, "
           "%u bird wakes, %u kill credits, %u type-8 clears)\n", projectile_calls, projectile_holds,
           projectile_launches, projectile_hits, projectile_shielded, projectile_marked, projectile_walls,
           projectile_wakes, projectile_kills, projectile_clears);
    printf("shield: %u calls (%u warnings, %u expiries, %u row-8 stops)\n", shield_calls, shield_warnings,
           shield_expiries, shield_stops);
    printf("pickup status: %u calls (%u warnings, %u expiries, %u stops, %u leads)\n", status_calls,
           status_warnings, status_expiries, status_stops, status_leads);
    printf("mine update: %u calls (%u expiries, %u hits, %u shielded, %u kill credits)\n", mine_update_calls,
           mine_update_expiries, mine_update_hits, mine_update_shielded, mine_update_kills);
    printf("track wave: %u calls (%u steps, %u slowed, %u thrown, %u mines cleared, %u type-4 clears, "
           "%u expiries, %u full flattens, %u kill credits, %u negative-mark rings, %u long rings)\n",
           wave_calls, wave_steps, wave_hits, wave_throws, wave_clears, wave_reservations, wave_expiries,
           wave_full_flattens, wave_kills, wave_negative, wave_long);
    for (unsigned m = 0; m < 2; ++m)
        printf("%s missile: %u calls (%u reflected, %u hits, %u shielded, %u type-zero hits, %u walls, "
               "%u trails, %u mines hit, %u kill credits, %u height changes)\n", m ? "targeted" : "untargeted",
               missile_calls[m], missile_reflects[m], missile_hits[m], missile_shielded[m], missile_zero_hits[m],
               missile_walls[m], missile_trails[m], missile_mine_hits[m], missile_kills[m], missile_heights[m]);
    printf("targeted missile: %u fallbacks, %u double trails\n", missile_fallbacks, missile_double_trails);
    printf("status launchers: %u calls (%u row starts, %u muted, %u without sample)\n", launch_calls,
           launch_starts, launch_muted, launch_unsampled);
    printf("mine launcher: %u calls (%u launches, %u without a free entry, %u countdowns, %u type-zero owners); "
           "%u idle hook calls\n", mine_launch_calls, mine_launches, mine_full, mine_counts, mine_sounds, idle_calls);
    printf("wave launcher: %u calls (%u launches, %u countdowns, %u ahead, %u behind)\n", wave_launch_calls,
           wave_launches, wave_counts, wave_ahead, wave_behind);
    printf("projectile launcher: %u calls (%u launches, %u countdowns, %u with the type-8 byte set)\n",
           projectile_launch_calls, projectile_launch_starts, projectile_launch_counts, projectile_launch_held);
    printf("homing launcher: %u calls (%u launches: %u side 1, %u side 2; %u with entry 0 busy)\n", homing_launch_calls,
           homing_launch_starts, homing_launch_sides[0], homing_launch_sides[1], homing_launch_busy);
    printf("wave launcher, forced dot products: 96 calls (%u ahead, %u behind)\n", wave_dot_ahead, wave_dot_behind);
    printf("drain launcher: %u calls (%u launches, %u at pitch 0x80; %u misses)\n",
           drain_launch_calls, drain_launches, drain_launch_slow, drain_launch_misses);
    printf("drain update: %u calls (%u drains, %u still running, %u floored, %u kills; %u swaps, %u stopped)\n",
           drain_calls, drain_moves, drain_running, drain_floors, drain_kills, drain_swaps, drain_stops);
    printf("missile launchers: %u calls (launches %u/%u/%u, all slots taken %u/%u/%u, %u type-zero aims)\n",
           missile_launch_calls, missile_launches[0], missile_launches[1], missile_launches[2],
           missile_launch_full[0], missile_launch_full[1], missile_launch_full[2], missile_launch_type_zero);
    printf("targeted launcher: %u calls (%u launches, %u with all slots taken; targets %u first, %u second, %u none; "
           "sides %u/%u/%u)\n", targeted_launch_calls, targeted_launches, targeted_launch_full,
           targeted_launch_consumed[0], targeted_launch_consumed[1], targeted_launch_untargeted,
           targeted_launch_sides[0], targeted_launch_sides[1], targeted_launch_sides[2]);
    printf("gate launcher: %u calls (%u flag-2 faces, %u wide, %u wrapped near 65536, %u negative square sums)\n",
           gate_launch_calls, gate_launch_flag2, gate_launch_wide, gate_launch_wrapped, gate_launch_negative);
    printf("pickup installer: %u calls (%u direct, %u records installed, %u with no free record, %u pickup-6/7 "
           "run-outs, %u type-8 refusals, %u autopilots)\n", install_calls, install_direct, install_records,
           install_full, install_runout, install_type8_kept, install_autopilot);
    printf("pickup buttons: %u calls (%u records cancelled, %u by direct cancels, %u records installed, "
           "%u blocked fires, %u drops, %u redraws)\n", button_calls, button_cancels, button_cancel_found,
           button_installs, button_blocked, button_drops, button_redraws);
    printf("surface contact: %u calls (%u ignored, %u pushes, %u while wrecked, %u hits, %u with a second "
           "camera, %u clamped, %u from -0x3e81 under a flat normal, %u with positive y)\n", contact_calls,
           contact_ignored, contact_pushes, contact_wrecked, contact_hits, contact_second, contact_clamped,
           contact_near_clamp, contact_raised);
    printf("wall responses: %u calls (%u in mode 2, %u clamped, %u turn-capped scrapes, %u without feedback, "
           "%u wrecking)\n", wall_calls, wall_responses, wall_clamped, wall_capped, wall_quiet, wall_wrecks);
    printf("wall contact: %u calls (%u returning -1, %u of them height-gated, %u at the gate's edge, %u returning 0, "
           "%u returning 1; %u alternate scans, %u scanning every face, %u scrapes, %u level changes)\n",
           pass_calls, pass_results[0], pass_gated, pass_near_gate, pass_results[1], pass_results[2], pass_alternate,
           pass_all, pass_scrapes, pass_softs);
    printf("wall collision: %u calls (%u from flags 8, %u from flags 4, %u by a branching next, %u by a branching "
           "prev, %u without neighbours; %u on a branching section, %u at the first section's height gate edge, "
           "%u ending with flags bit 3, %u scrapes, %u level changes)\n", collision_calls, collision_paths[0],
           collision_paths[1], collision_paths[2], collision_paths[3], collision_paths[4], collision_branching,
           collision_near_gate, collision_ahead, collision_scrapes, collision_softs);
    printf("off-track projection: %u calls (%u near the table edge, %u with a wrapped denominator, %u with "
           "random-word centres)\n", projection_calls, projection_short, projection_long, projection_wide);
    printf("physics step: %u calls (%u off the track, %u of them set by a jump face, %u rescues, %u backwards "
           "over a jump, %u replays after a jump, %u activated (%u from the caller's leftover), %u damped, "
           "%u on lift tracks, %u settled by unknown_13a, %u rolling, %u of them at shift 0, %u at exact plane "
           "distances, %u at fixed fall magnitudes)\n", physics_calls,
           physics_off, physics_jump_off, physics_rescues, physics_backwards, physics_replays, physics_active,
           physics_leftover, physics_damped, physics_lifts, physics_settled, physics_rolled, physics_still,
           physics_exact, physics_fixed);
    free(game);
}

/* Output-list records contain real pointers on native64; only owner identities
 * are canonicalized. Approved color CODE profiles are asserted separately. */
static void output_list_cases(void)
{
    enum { N=128, O_RECORDS=0x80040000, O_FREE=0x80043000, O_REUSE=0x80043400,
           O_EVENTS=0x80044000, O_PARTICLES=0x80048000, O_CIRCUIT=0x80049000,
           O_SECTIONS=0x80049200, O_FACES=0x80049400, O_POINTS=0x80049600 };
    OutputListEntry *entries; int32_t *free_indices,*reuse_indices;
    ShipEventStorage *events; ParticlePoolRecord *particles;
    Circuit *circuit; Section *section; TrackFace *face; TrackPoint *point;
    entries=malloc(N*sizeof *entries);free_indices=malloc(N*sizeof *free_indices);
    reuse_indices=malloc(N*sizeof *reuse_indices);events=malloc(sizeof *events);
    particles=malloc(32*sizeof *particles);circuit=malloc(sizeof *circuit);
    section=malloc(4*sizeof *section);face=malloc(4*sizeof *face);point=malloc(4*sizeof *point);
    assert(entries && free_indices && reuse_indices && events && particles && circuit && section && face && point);
    /* Fresh allocations/reentry and reset retain every non-kind byte. The
     * special-mode route contract is satisfied by actual linked sections. */
    uint8_t *output_temp=malloc(0x20000),*output_main=malloc(0x20000);
    assert(output_temp && output_main);
    unsigned init_visits=0;
    const uint8_t modes[]={0,7,20,21,255};
    for(unsigned m=0;m<5;++m)for(unsigned arrangement=0;arrangement<2;++arrangement){
        uint8_t pattern=arrangement?0xa7:0x5b;
        memset(section,0,4*sizeof *section);memset(circuit,0,sizeof *circuit);
        const int16_t routes[]={114,420,349,999};
        for(unsigned i=0;i<4;++i){
            section[i].route=routes[(i+arrangement)%4];
            section[i].next=&section[(i+1)%4];
        }
        ShipOutputList owned={.free_count=-17,.reusable_count=91};
        circuit->sections=section;
        memset(output_temp,pattern,0x20000);memset(output_main,pattern,0x20000);
        ship_heap_init(output_temp,0x20000,output_main,0x20000);
        uintptr_t previous_records=0;
        for(unsigned reentry=0;reentry<2;++reentry){
            ship_output_init(&owned,(heap_blk *)output_temp,circuit,modes[m]);
            assert((uintptr_t)owned.records!=previous_records);previous_records=(uintptr_t)owned.records;
            assert(owned.free_count==-17 && owned.reusable_count==91);
            assert(owned.count==(m==0 || m==4?3:127));emit((uint32_t)owned.count);
            int32_t route=m==1?114:m==2?420:m==3?349:999;
            unsigned expected_owner=0;
            if(route!=999)for(unsigned i=0;i<4;++i)if(section[i].route==route)expected_owner=i+1;
            assert(owned.section==(expected_owner?&section[expected_owner-1]:NULL));
            emit(expected_owner);
            for(int32_t i=0;i<=owned.count;++i){
                const uint8_t *bytes=(const uint8_t *)&owned.records[i];
                for(unsigned b=0;b<sizeof *owned.records;++b){
                    uint8_t expected=i<owned.count && b==offsetof(OutputListEntry,kind)?0:pattern;
                    assert(bytes[b]==expected);
                }
                for(unsigned b=0;b<32;++b)emit(bytes[b]);
                emit((uint32_t)owned.records[i].lifetime);
                const uint8_t *tail=&owned.records[i].kind;for(unsigned b=0;b<8;++b)emit(tail[b]);
                assert((uint32_t)owned.free_indices[i]==pattern*0x01010101u);
                assert((uint32_t)owned.reusable_indices[i]==pattern*0x01010101u);
                if(i<owned.count)owned.records[i].kind=(uint8_t)(i+1);
            }
            ship_output_reset(&owned);
            for(int32_t i=0;i<=owned.count;++i){
                const uint8_t *bytes=(const uint8_t *)&owned.records[i];
                for(unsigned b=0;b<sizeof *owned.records;++b)
                    assert(bytes[b]==(i<owned.count && b==offsetof(OutputListEntry,kind)?0:pattern));
            }
            ++init_visits;
        }
    }
    printf("output list: %u original/native constructor/reset visits, mode routes, fresh reentry, real heaps and complete retained scalar backing\n",init_visits);
    const int32_t counts[]={-2,0,1,3,31,127};
    const int32_t lives[]={-32,-17,-16,-1,0,1,2,16,40,INT32_MAX};
    const unsigned kinds[]={0,1,3,5,6,7,10,255};
    const uint32_t seeds[]={0x12345678,0x12345670,0,UINT32_MAX};
    unsigned visits=0;
    for(unsigned c=0;c<6;++c)for(unsigned k=0;k<8;++k)for(unsigned l=0;l<10;++l)
        for(unsigned profile=0;profile<4;++profile){
        /* Very negative kind-3 lives make retail's inclusive loop enormous;
         * -32/-17 are its exact no-emission boundary and remain exercised. */
        if(kinds[k]==3 && lives[l]==INT32_MAX)continue;
        geometry_prepare();geometry_begin();gte_reset(geometry_gte);
        memset(entries,profile&1?0xa7:0x5b,N*sizeof *entries);
        memset(events,0x5b,sizeof *events);events->index=profile&1?254:0;
        ShipEventStorage before_events=*events;
        memset(particles,0x5b,32*sizeof *particles);
        memset(circuit,0,sizeof *circuit);memset(section,0,4*sizeof *section);
        memset(face,0,4*sizeof *face);memset(point,0,4*sizeof *point);
        section[0].face_count=1;section[0].route=114;face[0].point[0]=0;
        point[0].vx=INT32_MAX;point[0].vy=-200;point[0].vz=INT32_MIN;
        circuit->sections=section;circuit->faces=face;circuit->points=point;
        for(unsigned i=0;i<N;++i){
            entries[i].kind=i<3?kinds[k]:0;
            entries[i].reuse_locked=(uint8_t)(i%3);
            entries[i].lifetime=lives[l];
            entries[i].position[0]=(int32_t)(0x7ffffff0u+i*17);
            entries[i].position[1]=-(int32_t)i*7;entries[i].position[2]=(int32_t)i*21;
            entries[i].velocity[0]=INT16_MAX;entries[i].velocity[1]=INT16_MIN;entries[i].velocity[2]=-1;
            entries[i].rotation[0]=INT16_MAX;entries[i].rotation[1]=INT16_MIN;entries[i].rotation[2]=-257;
            entries[i].color[0]=i%4;entries[i].color[1]=(i+1)%4;entries[i].color[2]=(i+2)%4;
            entries[i].fade_parameters[0]=(uint8_t)(i%2?7:8);entries[i].fade_parameters[1]=8;
            entries[i].section=&section[i%4];
            free_indices[i]=(int32_t)(N-2-i);reuse_indices[i]=(int32_t)i;
        }
        OutputListEntry before_entries[N];memcpy(before_entries,entries,sizeof before_entries);
        uint32_t random=seeds[profile];int32_t free_count=profile==0?0:profile==1?18:profile==2?1:0;
        int32_t reuse_count=profile==3?18:0;
        ShipOutputList list={.records=entries,.free_indices=free_indices,.reusable_indices=reuse_indices,
            .count=counts[c],.free_count=free_count,.reusable_count=reuse_count};
        if(kinds[k]==3 && lives[l]==1){
            /* Real positional playback instead of an out-of-range silent path. */
            for(unsigned i=0;i<3;++i){entries[i].position[0]=100;entries[i].velocity[0]=0;entries[i].rotation[0]=0;}
            memcpy(before_entries,entries,sizeof before_entries);
        }
        list.section=profile>=2?section:NULL;
        if(profile==2){
            ShipParticleStorage pool={.records=particles};
            for(unsigned i=0;i<32;++i)particles[i].body.active=i%3?0:2;
            ship_output_rebuild(&list,&pool);
            emit(pool.free_count);for(unsigned i=0;i<20;++i)emit(pool.free_indices[i]);
        }
        ShipOutputStep step={.circuit=circuit,.events=events,.random=&random,.sound=sound,.spatial=spatial,
            .first_camera=&input->cameras[0],.second_camera=profile&1?&input->cameras[1]:NULL,
            .alternate=profile&1,.section_suppressed=(uint8_t)(l%4==3?255:l%4)};
        ship_output_update(&list,&step);
        emit(random);emit((uint32_t)list.free_count);emit((uint32_t)list.reusable_count);emit(events->index);
        unsigned written=(events->index-before_events.index)&255u;
        for(unsigned i=0;i<256;++i){
            EventRec48 *event=&events->records[i];
            bool emitted=((i-before_events.index-1)&255u)<written;
            if(!emitted)assert(!memcmp(event,&before_events.records[i],sizeof *event));
            else{
                assert(event->src_word>>24==0);
            }
            /* Separate real profiles above, not a changed comparison mask or
             * a normalized copy of the reference owner. */
            const uint8_t *bytes=(const uint8_t *)event;
            for(unsigned b=0;b<sizeof *event;++b)
                if(b!=offsetof(EventRec48,src_word)+3 || !emitted)emit(bytes[b]);
        }
        for(unsigned i=0;i<N;++i){
            OutputListEntry *entry=&entries[i];
            bool outside_claims=i==127 || list.count<=0 ||
                !((profile==1 || profile==3) && kinds[k]==3 && lives[l]==1);
            if((int32_t)i>=list.count && outside_claims)
                assert(!memcmp(entry,&before_entries[i],sizeof *entry));
            const uint8_t *bytes=(const uint8_t *)entry;
            for(unsigned b=0;b<32;++b)emit(bytes[b]);
            assert(entry->section>=section && entry->section<section+4);emit((uint32_t)(entry->section-section));
            emit((uint32_t)entry->lifetime);
            const uint8_t *tail=&entry->kind;for(unsigned b=0;b<8;++b)emit(tail[b]);
            emit((uint32_t)free_indices[i]);emit((uint32_t)reuse_indices[i]);
        }
        geometry_snapshot();++visits;
    }
    printf("output list: %u coupled original/native update visits, record/owner/free-list/RNG/event/sound/GTE captures; independent approved color CODE profiles\n",visits);
    free(output_main);free(output_temp);
    free(point);free(face);free(section);free(circuit);free(particles);free(events);
    free(reuse_indices);free(free_indices);free(entries);
}

static void voice_cases(void)
{
    const ShipSoundPhase phase = {0x12345678,-0x1234567};
    const int free_channels[] = {-1,0,10,20};
    for (unsigned cursor = 0; cursor < 21; ++cursor) {
        for (unsigned free_index = 0; free_index < 4; ++free_index) {
            for (unsigned protection = 0; protection < 3; ++protection) {
                prepare(); sound->voice_cursor = (uint8_t)cursor;
                for (unsigned i = 0; i < 24; ++i) sound->slots[i].flags = protection ? 3 : 1;
                for (unsigned i = 0; i < 21; ++i) {
                    sound->channels[i].voice_flags = 0x91u | ((i & 1u) << 2);
                    sound->channels[i].owner = (int32_t)(i*7%24);
                }
                if (protection == 2) sound->slots[sound->channels[13].owner].flags = 1;
                if (free_channels[free_index] >= 0)
                    sound->channels[free_channels[free_index]].voice_flags = 4;
                begin(); allocate();
            }
        }
    }
    const int second_channels[] = {-1,0,1,23};
    for (unsigned slot = 0; slot < 4; slot += 3) {
        for (unsigned second = 0; second < 4; ++second) {
            for (unsigned ownership = 0; ownership < 4; ++ownership) {
                prepare(); sound->slots[slot].channel0 = 22;
                sound->slots[slot].channel1 = (int8_t)second_channels[second];
                sound->channels[22].owner = (int32_t)(slot + (ownership & 1));
                if (second_channels[second] >= 0)
                    sound->channels[second_channels[second]].owner = (int32_t)(slot + ((ownership >> 1) & 1));
                else sound->samples[127].size2 = slot + ((ownership >> 1) & 1);
                begin(); mix(slot, 0, phase);
            }
        }
    }
    const uint8_t second_positions[] = {0,14,15,16,30,31,255};
    for (unsigned dual = 0; dual < 2; ++dual) {
        for (unsigned pan = 0; pan < 31; ++pan) {
            for (unsigned second = 0; second < (dual ? 7u : 1u); ++second) {
                prepare(); sound->slots[3].channel0 = 3; sound->slots[3].channel1 = 4;
                sound->channels[4].owner = 3; sound->slots[3].mode = dual ? 8 : 0;
                sound->slots[3].pan = (uint8_t)pan;
                sound->slots[3].pan_second = second_positions[second];
                begin(); mix(3, 1, phase);
            }
        }
    }
    const uint32_t fixed_modes[] = {2,4,6,10,12,14};
    for (unsigned i = 0; i < 6; ++i) {
        prepare(); sound->slots[3].mode = fixed_modes[i]; sound->slots[3].pan = 255;
        sound->slots[3].channel1 = 4; sound->channels[4].owner = 3;
        begin(); mix(3, 1, phase);
    }
    for (unsigned output_mode = 0; output_mode < 4; ++output_mode) {
        prepare(); sound->output_mode = (uint8_t)output_mode;
        sound->slots[0].mode = 10; sound->slots[0].channel1 = -1;
        sound->samples[127].size2 = 0;
        begin(); mix(0, 2, phase);
    }
    const int32_t pitches[] = {0,1,4096,-4096,INT32_MIN,INT32_MAX};
    const int32_t scales[] = {0,1,255,256,-1,-255,-256,-257,0x1000000,INT32_MAX};
    for (unsigned p = 0; p < 6; ++p) {
        for (unsigned s = 0; s < 10; ++s) {
            prepare(); sound->samples[7].base_pitch = pitches[p];
            sound->voice_cursor = (uint8_t)((p+s)%21); sound->output_mode = (s & 1) ? 1 : 2;
            begin(); play(7, 0x1ff, 15, 16, scales[s], s % 3 ? 0x18 : 0xa, -1, phase);
            update(false); update(false);
        }
    }
    const int16_t requests[] = {INT16_MIN,0,20,21,22,23};
    for (unsigned i = 0; i < 6; ++i) {
        prepare(); sound->voice_cursor = 11; begin();
        play(1, -1, 0, 30, 256, 0, requests[i], phase);
        play(2, 255, 30, 0, 255, 8, -1, phase);
    }
    for (unsigned guard = 0; guard < 4; ++guard) {
        prepare();
        if (guard == 0) sound->reverb.enabled = 0;
        else if (guard == 1) sound->ready = 0;
        else if (guard == 2) for (unsigned i = 0; i < 24; ++i) sound->slots[i].flags = 1;
        else for (unsigned i = 0; i < 21; ++i) {
            sound->channels[i].voice_flags = 1; sound->channels[i].owner = (int32_t)i+1;
            sound->slots[i+1].flags = 3;
        }
        begin(); play(0, 128, 15, 15, 256, 0, -1, phase);
    }
    for (unsigned stale = 0; stale < 2; ++stale) {
        prepare(); sound->slots[0].channel1 = stale ? 23 : -1; sound->samples[127].size2 = 0;
        for (unsigned i = 0; i < 21; ++i) {
            sound->channels[i].voice_flags = 1; sound->channels[i].owner = (int32_t)i+1;
            sound->slots[i+1].flags = 3;
        }
        sound->channels[23].owner = 0;
        begin(); play(0, 128, 15, 15, 256, 8, 21, phase); update(false);
    }
    prepare();
    for (unsigned i = 0; i < 21; ++i) {
        sound->channels[i].voice_flags = 1; sound->channels[i].owner = (int32_t)i+1;
        sound->slots[i+1].flags = 3;
    }
    sound->slots[1].flags = 1;
    begin(); play(0, 128, 15, 15, 256, 8, -1, phase); update(false);
    const int32_t mute_values[] = {-1,0,1,2,3,4,5,INT32_MIN,INT32_MAX};
    const uint32_t dirty_values[] = {3,0x90,0x93,0x80000003u,0x80000090u,0x80000093u};
    const int32_t volumes[] = {-32768,-1,0,32767,65535,INT32_MIN,INT32_MAX};
    for (unsigned mute = 0; mute < 10; ++mute) {
        prepare(); sound->mute_ticks = mute_values[mute%9]; sound->release_mask = 0xff123456;
        for (unsigned i = 0; i < 24; ++i) {
            sound->channels[i].dirty = dirty_values[i%6];
            sound->channels[i].vol_left = volumes[i%7]; sound->channels[i].vol_right = volumes[(i+3)%7];
            sound->channels[i].key_on_delay = i%4; sound->channels[i].voice_flags = i & 4u;
        }
        begin(); update(mute == 9); update(false); update(false); update(false);
    }
    for (unsigned keyed = 0; keyed < 2; ++keyed) {
        for (unsigned env = 0; env < 2; ++env) {
            for (unsigned duration = 0; duration < 3; ++duration) {
                for (unsigned protect = 0; protect < 3; ++protect) {
                    prepare(); sound->voice_callbacks_enabled = protect != 1;
                    sound->channels[3].voice_flags = 1; sound->slots[3].flags = protect ? 7 : 1;
                    sound->slots[3].lifetime = duration; sound->slots[4].channel0 = 8;
                    sound->slots[4].channel1 = 9;
                    sound->channels[8].voice_flags = sound->channels[9].voice_flags = 4;
                    sound->channels[8].key_on_delay = sound->channels[9].key_on_delay = 2;
                    begin();
                    SpuSetKey((int32_t)keyed, 1u<<3);
                    spu_write_reg(BASE+3*16+12, env ? 0x1234 : 0);
                    update(false); update(false);
                }
            }
        }
    }
    for (unsigned action = 1; action <= 2; ++action) {
        prepare(); completion->action = action; sound->voice_callbacks_enabled = 1;
        sound->channels[3].voice_flags = 1; sound->slots[3].flags = 3;
        sound->slots[4].channel0 = 8; sound->slots[4].channel1 = action == 1 ? -1 : 9;
        sound->channels[8].voice_flags = sound->channels[9].voice_flags = 4;
        sound->channels[8].key_on_delay = sound->channels[9].key_on_delay = 2;
        begin(); update(false); update(false);
    }
    prepare(); sound->reverb.enabled = 0; sound->release_mask = UINT32_MAX;
    sound->mute_ticks = 3; sound->channels[0].dirty = 0x93;
    begin(); update(true);
    /* Protected playback retains its own failures/dirty flags; subsequent
     * controls and SDK updates run independently, without reseeding state. */
    const uint32_t protected_modes[] = {0,8,0x10,0x18,10,12,14};
    for (unsigned p = 0; p < 6; ++p) {
        for (unsigned s = 0; s < 10; ++s) {
            for (unsigned m = 0; m < 7; ++m) {
                prepare(); sound->samples[127].base_pitch = pitches[p];
                sound->voice_cursor = (uint8_t)((p+s)%21);
                sound->output_mode = (uint8_t)(m%4);
                begin();
                assert(protected_play(127, -1, 15, 16, scales[s], protected_modes[m], phase) == 0);
                control(1, 0, scales[(s+3)%10], phase, 0);
                control(2, 0, 256+30, phase, 0);
                control(3, 0, -1, phase, 0);
                update(false); update(false);
                control(0, 0, 0, phase, 0x13572468); update(false);
            }
        }
    }
    for (unsigned guard = 0; guard < 5; ++guard) {
        prepare();
        if (guard == 0) sound->reverb.enabled = 0;
        if (guard == 1) sound->ready = 0;
        if (guard == 2) for (unsigned i=0;i<24;++i) sound->slots[i].flags = 3;
        if (guard >= 3) for (unsigned i=0;i<21;++i) {
            sound->channels[i].voice_flags = 1;
            sound->channels[i].owner = (int32_t)i+1;
            sound->slots[i+1].flags = 3;
        }
        if (guard == 4) sound->channels[7].voice_flags = 0;
        begin();
        int32_t result = protected_play(1,255,15,15,-257,8,phase);
        assert(result == (guard < 2 ? (int32_t)0x80170000u : guard == 4 ? 0 : -1));
    }
    const uint32_t slots_to_control[] = {0,3,23,24,UINT32_MAX,0x80000000u};
    const int32_t values_to_control[] = {INT32_MIN,-257,-1,0,1,15,30,256,286,INT32_MAX};
    for (unsigned op = 0; op < 5; ++op) {
        for (unsigned gate = 0; gate < 4; ++gate) {
            for (unsigned index = 0; index < 6; ++index) {
                for (unsigned v = 0; v < 10; ++v) {
                    prepare();
                    sound->reverb.enabled = gate != 0;
                    for (unsigned i=0;i<24;++i) {
                        sound->slots[i].flags = gate == 1 ? 1 : 3;
                        sound->slots[i].mode = 10; /* Fixed phase accepts any byte pan. */
                        sound->slots[i].channel1 = (int8_t)((i+1)%24);
                        sound->slots[i].base_pitch = (uint32_t)pitches[v%6];
                    }
                    if (slots_to_control[index] < 24) {
                        unsigned slot = slots_to_control[index];
                        sound->channels[(slot+1)%24].owner = gate == 3 ? (int32_t)slot : -1;
                        if (gate == 3) sound->channels[slot].owner = -1;
                    }
                    begin(); control(op,slots_to_control[index],values_to_control[v],phase,0xa5f00f5a);
                }
            }
        }
    }
    /* Nonzero secondary tests and the explicit sample aliases, including
     * primary -1; stop instead ignores any negative secondary. */
    const int8_t alias_channels[] = {-1,0,1,23};
    for (unsigned op = 0; op < 2; ++op) {
        for (unsigned first = 0; first < 4; ++first) {
            for (unsigned second = 0; second < 4; ++second) {
                for (unsigned match = 0; match < 4; ++match) {
                    prepare(); sound->slots[3].flags = 3;
                    sound->slots[3].channel0 = alias_channels[first];
                    sound->slots[3].channel1 = alias_channels[second];
                    sound->slots[3].base_pitch = 0xfffff001u;
                    sound->samples[127].size2 = match & 1 ? 3 : 2;
                    for (unsigned i=0;i<24;++i) sound->channels[i].owner = match & 2 ? 3 : 2;
                    sound->release_mask = 0x20000000u;
                    begin(); control(op,3,-257,phase,0x13572468u);
                }
            }
        }
    }
    /* Table-using pan updates across both endpoints and byte wrapping, then
     * volume-byte narrowing with actual flat/panned dispatch and owner misses. */
    for (unsigned out = 0; out < 4; ++out) {
        for (unsigned pan = 0; pan <= 30; ++pan) {
            prepare(); sound->slots[3].flags = 3;
            sound->slots[3].mode = 8; sound->slots[3].channel1 = 4;
            sound->channels[4].owner = 3; sound->output_mode = (uint8_t)out;
            begin(); control(2,3,(int32_t)pan+256,phase,0);
            control(3,3,(int32_t)pan-257,phase,0); update(false);
        }
    }
    /* Secondary-pan byte boundaries change the real dual-voice mixer rather
     * than merely checking the setter's stored byte. */
    const int32_t second_pans[] = {-257,-1,0,1,14,15,16,29,30,31,255,256,286};
    for (unsigned p = 0; p < sizeof second_pans / sizeof *second_pans; ++p) {
        prepare(); sound->slots[3].flags = 3; sound->slots[3].mode = 8;
        sound->slots[3].channel1 = 4; sound->channels[4].owner = 3;
        begin(); control(4,3,second_pans[p],phase,0); update(false);
    }
    /* Readiness is a guarded transition, not an unconditional init substitute. */
    for (unsigned enabled = 0; enabled < 3; ++enabled) {
        for (unsigned initial = 0; initial < 3; ++initial) {
            prepare(); sound->reverb.enabled = (uint8_t)enabled; sound->ready = (uint8_t)initial;
            begin(); ready();
            protected_play(1,77,15,15,256,0,phase);
        }
    }
    prepare();
    for (unsigned row = 0; row < 32; ++row) {
        spatial->slot[row][0] = (int32_t)(row%24);
        spatial->slot[row][1] = (int32_t)((row+3)%24);
    }
    begin(); spatial_reset();
    /* Signed-halfword endpoints, exact +/-16 and +/-17 boundaries, volume
     * byte narrowing, both columns, protected and unavailable voice owners. */
    const int16_t levels[] = {INT16_MIN,-256,-17,-16,-1,0,1,15,16,17,254,255,256,INT16_MAX};
    const int16_t currents[] = {INT16_MIN,-17,-16,-1,0,1,16,17,255,INT16_MAX};
    const uint32_t spatial_modes[] = {0,2,4,8,10,12};
    const unsigned spatial_rows[] = {0,3,4,11,31};
    for (unsigned c = 0; c < sizeof currents / sizeof *currents; ++c) {
        for (unsigned l = 0; l < sizeof levels / sizeof *levels; ++l) {
            for (unsigned gate = 0; gate < 4; ++gate) {
                unsigned row = spatial_rows[(c+l)%5], col = (c+l)&1u;
                prepare(); sound->reverb.enabled = gate != 0;
                sound->slots[3].flags = gate == 1 ? 1 : 3;
                sound->slots[3].mode = spatial_modes[(c+l)%6];
                sound->slots[3].channel1 = 4;
                sound->channels[4].owner = gate == 3 ? 2 : 3;
                spatial->current[row][col] = currents[c];
                int16_t slot = gate == 3 ? -1 : 3;
                begin(); spatial_volume(slot,levels[l],row,col,phase);
                spatial_volume(slot,levels[l],row,col,phase); update(false);
            }
        }
    }
    /* Existing protected voices exercise chained pan, second-pan, pitch and
     * volume calls, including pitch's live fixed-phase scalar. Missing slots
     * exercise actual allocation/failure; no action body is replaced. */
    const int32_t gains[] = {INT32_MIN,-8192,-1,0,6000,8192,24000,INT32_MAX};
    for (unsigned r = 0; r < 5; ++r) {
        for (unsigned l = 0; l < sizeof levels / sizeof *levels; ++l) {
            for (unsigned scenario = 0; scenario < 8; ++scenario) {
                unsigned row = spatial_rows[r], col = l&1u;
                prepare(); sound->reverb.enabled = scenario != 1;
                sound->ready = scenario != 2;
                spatial->current[row][col] = currents[(r+l)%10];
                spatial->source[row] = (ShipSoundSource){scenario == 3 ? -1 : 63,gains[l%8]};
                if (scenario >= 4) {
                    spatial->slot[row][col] = 3;
                    sound->slots[3].flags = scenario == 7 ? 1 : 3;
                    sound->slots[3].channel1 = 4; sound->channels[4].owner = 3;
                    sound->slots[3].mode = spatial_modes[l%6];
                    if (scenario == 5) sound->channels[3].owner = 2;
                    if (scenario == 6) sound->output_mode = 1;
                }
                if (scenario == 3) for (unsigned i = 0; i < 24; ++i) sound->slots[i].flags = 3;
                begin();
                spatial_update(row,col,scales[l%10],16,15,levels[l],scenario == 7,phase.right);
                spatial_update(row,col,256,15,30,255,false,phase.right);
                update(false); update(false);
                spatial_update(row,col,-257,0,0,-1,true,phase.right); update(false);
            }
        }
    }
    /* No available slot and primary allocation failure are distinct failures
     * propagated to spatial ownership, with the partial writes retained. */
    for (unsigned failure = 0; failure < 3; ++failure) {
        prepare(); spatial->source[31] = (ShipSoundSource){63,8192};
        for (unsigned i = 0; i < 24; ++i) sound->slots[i].flags = 3;
        if (failure) sound->slots[0].flags = 0;
        for (unsigned i = 0; i < 21; ++i) {
            sound->channels[i].voice_flags = 1; sound->channels[i].owner = (int32_t)i+1;
        }
        if (failure == 2) sound->channels[7].voice_flags = 0;
        begin(); spatial_update(31,1,256,15,15,255,false,phase.right);
        update(false);
    }
    geometry_cases(phase);
    engine_cases(phase);
    dispatch_cases(phase);
    event_cases();
    sound_game_cases();
    output_list_cases();
    printf("sound voices: %u independent cases, %u game/SDK/register captures; SPU RAM unchanged\n", cases, captures);
}

int main(int argc, char **argv)
{
    const bool collisions = argc == 3 && !strcmp(argv[2], "--ship-collisions");
    assert((argc == 2 || collisions) && (output = fopen(argv[1], "wb")));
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
    if (collisions) {
        assert((game = calloc(1, sizeof *game)));
        pair_substep_cases();
        pair_collision_cases();
        frame_cases();
        wall_response_cases();
        wall_contact_cases();
        wall_collision_cases();
        wall_substep_cases();
        track_substep_cases();
        free(game);
    } else {
        voice_cases();
    }
    assert(fclose(output) == 0);
    ship_psyz_gte_bind(previous_gte);
    free(input); free(input_before);
    free(sound); free(spatial); free(completion); free(ram_before); free(ram_after);
    return 0;
}
