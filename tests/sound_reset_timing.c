/* Original game/SDK instructions versus shared native C. Both own their
 * state; only test inputs and emitted observations are shared. The existing
 * DSP is common, so this is not independent hardware/mixer evidence. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "wipe/gpu.h"
#include "wipe/pal.h"
#include "wipe/spu.h"
#include "sound_state.h"
#include <libetc.h>
#include <libgpu.h>
#include <libspu.h>
#include "libspu_private.h"
#include "pal.h"

#define SPU 0x1f801c00u
#define RETURN_PC 0x80001000u
#define CASES (768u + 1015u)
static FILE *output;
static bool watching, audible;
static uint64_t origin;
static bool nested;
static unsigned interrupt_work;
static ShipSoundState sound = {.driver = &ship_sound_spu};

static uint64_t ticks(void)
{
    return ship_psyz_clock()->ticks;
}

static void emit(uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((value >> (i * 8)) & 255u, output) != EOF);
}

static void game_state(void)
{
    emit(sound.voice_cursor);
    for (unsigned i = 0; i < 24; ++i) {
        const ShipSoundChannel *c = &sound.channels[i];
        const ShipSoundSlot *s = &sound.slots[i];
        const uint32_t words[] = {
            c->dirty, c->spu_addr, c->voice_flags, c->key_on_delay,
            (uint32_t)c->vol_left, (uint32_t)c->vol_right, (uint32_t)c->pitch,
            (uint32_t)c->owner, 0x89abcdefu + i, /* retired retail +0x20: seed's value */
            s->lifetime, s->base_pitch, s->flags, s->mode,
            s->pitch_scale, s->linked_slot,
            (uint8_t)s->channel0 | ((uint32_t)(uint8_t)s->channel1 << 8) |
                ((uint32_t)s->volume << 16) | ((uint32_t)s->pan << 24),
            /* Retired retail +0x1d..+0x1f: seed's i+155, i+186, i+217. */
            s->pan_second | ((uint32_t)(uint8_t)(i + 155) << 8) |
                ((uint32_t)(uint8_t)(i + 186) << 16) | ((uint32_t)(uint8_t)(i + 217) << 24)
        };
        for (unsigned j = 0; j < sizeof words / sizeof *words; ++j) emit(words[j]);
    }
}

static void bus(uint32_t address, uint16_t value)
{
    if (!watching || (address != SPU + 0x18c && address != SPU + 0x18e)) return;
    emit(1); emit((uint32_t)(ticks() - origin)); emit(address); emit(value);
}

void __real_spu_write_reg(uint32_t, uint16_t);
void __wrap_spu_write_reg(uint32_t address, uint16_t value)
{
    bus(address, value);
    __real_spu_write_reg(address, value);
}
static void field(void)
{
    if (!watching) return;
    emit(2); emit((uint32_t)(ticks() - origin)); game_state();
    if (nested) {
        SpuSetKey(2, 1);
        interrupt_work += 10;
    }
}

static void advance(uint64_t target)
{
    ship_psyz_advance_to(target);
}

static void drain(bool record)
{
    int16_t pcm[2048];
    size_t frames;
    while ((frames = spu_take(pcm, 1024)) != 0) {
        if (!record) continue;
        emit((uint32_t)frames);
        for (size_t i = 0; i < frames * 2; ++i) {
            audible |= pcm[i] != 0;
            emit((uint16_t)pcm[i]);
        }
    }
    if (record) emit(0);
}

static void seed(void)
{
    sound.voice_cursor = 19;
    _spu_keystat = 0xffffff;
    _spu_env = 0;
    spu_reset();
    const uint8_t adpcm[16] = {
        4, 3, 0x12, 0x43, 0x65, 0x87, 0xa9, 0xcb,
        0xed, 0x0f, 0x21, 0x43, 0x65, 0x87, 0xa9, 0xcb
    };
    spu_write_ram(0x1000, adpcm, sizeof adpcm);
    spu_write_reg(SPU + 0x180, 0x3fff);
    spu_write_reg(SPU + 0x182, 0x3fff);
    spu_write_reg(SPU + 0x1aa, 0xc000);
    for (unsigned i = 0; i < 24; ++i) {
        const uint32_t c[] = {0x93u+i,0x1230u+i*16,0x101u+i,0x202u+i,
            0xffff0000u+i,0x1357u+i,0x2468u+i,23u-i};
        const uint32_t s[] = {900u+i,0x2345u+i,0x123u+i,0x18u+i,0x100u+i,23u-i};
        sound.channels[i] = (ShipSoundChannel){c[0],c[1],c[2],c[3],(int32_t)c[4],
            (int32_t)c[5],(int32_t)c[6],(int32_t)c[7]};
        sound.slots[i] = (ShipSoundSlot){s[0],s[1],s[2],s[3],s[4],s[5],(int8_t)i,
            (int8_t)(i+31),(uint8_t)(i+62),(uint8_t)(i+93),(uint8_t)(i+124)};
        spu_write_reg(SPU + i*16, (uint16_t)(0x100+i*11));
        spu_write_reg(SPU + i*16+2, (uint16_t)(0x180+i*7));
        spu_write_reg(SPU + i*16+4, 0x1000);
        spu_write_reg(SPU + i*16+6, 0x200);
        spu_write_reg(SPU + i*16+8, 0);
        spu_write_reg(SPU + i*16+10, 0);
        spu_write_reg(SPU + i*16+14, 0x200);
    }
    spu_write_reg(SPU + 0x188, 0xffff);
    spu_write_reg(SPU + 0x18a, 0xff);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    output = fopen(argv[1], "wb"); assert(output);
    ship_psyz_clock_reset();
    ResetGraph(0);
    assert(VSyncCallback(field) == 0);
    ship_psyz_audio_start(spu_run);
    gpu_gp1(0x08000009);
    advance(0);
    for (unsigned i = 0; i < CASES; ++i) {
        uint64_t start = i < 768 ? (uint64_t)(i+1)*171*768+i :
            (uint64_t)(i-768+200)*PSX_FRAME_PAL_NUM/PSX_FRAME_PAL_DEN-(i-768);
        advance(start-65536);
        drain(false);
        seed();
        advance(start);
        drain(false);
        emit(i);
        origin = ticks();
        nested = i >= 768 && (i & 1);
        interrupt_work = 0;
        watching = true;
        ship_sound_voices_reset(&sound);
        watching = false;
        emit(3); emit((uint32_t)(ticks()-origin));
        assert(ticks()-origin == 1014 + interrupt_work);
        game_state();
        advance(ticks()+12288);
        drain(true);
        for (unsigned j = 0; j < 256; ++j) emit(spu_read_reg(SPU+j*2));
    }
    assert(audible && fclose(output) == 0);
    fprintf(stderr,"voice reset timing: %u sample phases and %u field placements; bus/game state/PCM captures\n",768u,1015u);
    return 0;
}
