/* G's sound frontend against recorded retail captures. The reference fixture
 * invoked the retail DMA handler at the blocking completion entry because its
 * DMA model did not deliver IRQs. G uses its real kernel/IRQ/event path. These
 * captures prove effects and ownership, not reference IRQ or whole-call timing.
 * The frontends share spu.c's DSP; this is not independent hardware evidence. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "wipe/spu.h"
#include <libapi.h>
#include <libspu.h>
#include "libspu_private.h"
#include "pal.h"
#include "sound_state.h"
#define BASE 0x1f801c00u
#define RETURN_PC 0x80001000u
#define CALLBACK_PC 0x80001004u
#define SOURCE 0x80010000u
#define SECOND 0x80090000u
#define TABLE 0x800a0000u
#define SOURCE_SIZE 0x80000u
#define RAM_SIZE 0x80000u
#define RECORDS 129u
static FILE *output;
static uint8_t *storage, *left, *second_storage, *right, *ram;
static unsigned calls;
static ShipSoundState *sound;
static SPU_MALLOC *blocks;
static void unexpected_callback(void) { abort(); }
static void emit(uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((value >> (i * 8)) & 255u, output) != EOF);
}
static void sample(unsigned index, uint32_t a, uint32_t n, uint32_t b, uint32_t m, int32_t pitch)
{
    sound->samples[index] = (ShipSoundSample){a,n,b,m,pitch};
}
static void enabled(uint8_t value)
{
    sound->reverb.enabled = value;
}
static void seed_game(void)
{
    enabled(2);
    sound->reverb.reserved = 3; sound->reverb.active = 4; sound->reverb.depth = 200;
    sound->uploaded_bytes = 0xfffffff0u; sound->voice_cursor = 19;
    for (unsigned i = 0; i < 128; ++i) sample(i, 0, 0, 0, 0, -1000 - (int32_t)i);
    for (unsigned i = 0; i < 24; ++i) {
        uint32_t c[] = {0x80000093u + i,0x1230u + i * 16,0x101u + i,0x202u + i,
            0xffff0000u + i,0x1357u + i,0x2468u + i,23u - i};
        uint32_t s[] = {900u + i,0x2345u + i,0x123u + i,0x18u + i,0x80000100u + i,23u - i};
        sound->channels[i] = (ShipSoundChannel){c[0],c[1],c[2],c[3],(int32_t)c[4],
            (int32_t)c[5],(int32_t)c[6],(int32_t)c[7]};
        sound->slots[i] = (ShipSoundSlot){s[0],s[1],s[2],s[3],s[4],s[5],(int8_t)i,
            (int8_t)(i + 31),(uint8_t)(i + 62),(uint8_t)(i + 93),(uint8_t)(i + 124)};
    }
}
static void snapshot(void)
{
    uint32_t values[] = {(uint32_t)_spu_transMode,(uint32_t)_spu_trans_mode,(uint32_t)_spu_inTransfer,
        (uint32_t)_spu_mem_mode_plus,(uint32_t)_spu_mem_mode_unitM,(uint32_t)_spu_rev_flag,
        (uint32_t)_spu_rev_reserve_wa,(uint32_t)_spu_rev_offsetaddr,(uint32_t)_spu_rev_attr.mode,
        (uint16_t)_spu_rev_attr.depth.left | ((uint32_t)(uint16_t)_spu_rev_attr.depth.right << 16),
        (uint32_t)_spu_rev_attr.delay,(uint32_t)_spu_rev_attr.feedback,(uint32_t)_spu_keystat,
        (uint32_t)_spu_RQmask,(uint32_t)_spu_RQvoice,(uint32_t)_spu_env,
        (uint32_t)_spu_AllocBlockNum,(uint32_t)_spu_AllocLastNum,(uint32_t)_spu_isCalled};
    for (unsigned i = 0; i < sizeof values / sizeof *values; ++i) emit(values[i]);
    emit(_spu_tsa); emit(_spu_memList == blocks);
    emit(_spu_transferCallback == unexpected_callback); emit(_spu_IRQCallback == unexpected_callback);
    for (unsigned i = 0; i < 24; ++i) emit(_spu_voice_centerNote[i]);
    for (unsigned i = 0; i < 10; ++i) emit(_spu_RQ[i]);
    emit(sound->reverb.enabled); emit(sound->reverb.reserved); emit(sound->reverb.active);
    emit(sound->reverb.depth); emit(sound->voice_cursor); emit(sound->uploaded_bytes);
    for (unsigned i = 0; i < 128; ++i) {
        ShipSoundSample *s = &sound->samples[i];
        emit(s->spu_addr); emit(s->size); emit(s->spu_addr2); emit(s->size2); emit((uint32_t)s->base_pitch);
    }
    for (unsigned i = 0; i < 24; ++i) {
        ShipSoundChannel *c = &sound->channels[i];
        emit(c->dirty); emit(c->spu_addr); emit(c->voice_flags); emit(c->key_on_delay);
        emit((uint32_t)c->vol_left); emit((uint32_t)c->vol_right); emit((uint32_t)c->pitch);
        emit((uint32_t)c->owner); emit(0x89abcdefu + i); /* retired retail +0x20: seed_game's value */
    }
    for (unsigned i = 0; i < 24; ++i) {
        ShipSoundSlot *s = &sound->slots[i];
        emit(s->lifetime); emit(s->base_pitch); emit(s->flags); emit(s->mode);
        emit(s->pitch_scale); emit(s->linked_slot);
        emit((uint8_t)s->channel0 | ((uint32_t)(uint8_t)s->channel1 << 8) |
             ((uint32_t)s->volume << 16) | ((uint32_t)s->pan << 24));
        /* Retired retail +0x1d..+0x1f: seed_game's i+155, i+186, i+217. */
        emit(s->pan_second | ((uint32_t)(uint8_t)(i + 155) << 8) |
             ((uint32_t)(uint8_t)(i + 186) << 16) | ((uint32_t)(uint8_t)(i + 217) << 24));
    }
    for (unsigned i = 0; i < RECORDS; ++i) { emit(blocks[i].addr); emit(blocks[i].size); }
    emit(spu_transfer_addr());
    for (unsigned i = 0; i < 256; ++i) emit(spu_read_reg(BASE + i * 2));
    spu_read_ram(0, ram, RAM_SIZE);
    assert(fwrite(ram, RAM_SIZE, 1, output) == 1);
}
static void init(bool hardware_only, uint32_t hot)
{
    ++calls; emit(0); emit(hardware_only); emit(hot);
    uint64_t before = ship_psyz_clock()->ticks;
    if (hardware_only) assert(_spu_init((int32_t)hot) == 0);
    else if (!hot) SpuInit();
    else if (hot == 1) SpuInitHot();
    else _SpuInit((int32_t)hot);
    emit((uint32_t)(ship_psyz_clock()->ticks - before));
    snapshot();
}
static void seed_sdk(void)
{
    for (unsigned i = 0; i < RAM_SIZE; ++i) ram[i] = (uint8_t)(i * 29u + (i >> 9) + 0x5bu);
    spu_write_ram(0, ram, RAM_SIZE);
    for (unsigned i = 0; i < 256; ++i) spu_write_reg(BASE + i * 2, (uint16_t)(0x1357u + i * 0x31u));
    spu_write_reg(BASE + 0x1aa, 0xc08f);
    _spu_transMode = 1; _spu_trans_mode = 1; _spu_inTransfer = 0;
    _spu_rev_flag = 2; _spu_rev_reserve_wa = 1; _spu_rev_offsetaddr = 0xf880;
    _spu_rev_attr = (SpuReverbAttr){.mode=7,.depth={0x1234,(short)0xfedc},.delay=31,.feedback=97};
    _spu_keystat = 0x12345; _spu_RQmask = (int32_t)0x80000093u; _spu_RQvoice = 0x2468; _spu_env = 1;
    _spu_AllocBlockNum = 128; _spu_AllocLastNum = 0; _spu_tsa = 0x2468;
    _spu_memList = blocks; _spu_transferCallback = unexpected_callback; _spu_IRQCallback = unexpected_callback;
    for (unsigned i = 0; i < 24; ++i) _spu_voice_centerNote[i] = (uint16_t)(0x1234u + i);
    for (unsigned i = 0; i < 10; ++i) _spu_RQ[i] = (uint16_t)(0x5678u + i);
    for (unsigned i = 0; i < RECORDS; ++i) blocks[i] = (SPU_MALLOC){0xa55a369c,0xa55a369c};
}
static void prepare(uint32_t mode)
{
    seed_game();
    init(false, 0);
    assert(SpuInitMalloc(128, (char *)blocks) == 128);
    SpuSetTransferMode((int32_t)mode);
}
static void header(uint8_t *data, uint32_t address, uint32_t size, uint32_t rate)
{
    uint32_t words[] = {size,rate};
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t value = (uint8_t)(words[i / 4] >> (24 - (i % 4) * 8));
        data[12 + i] = value;
        (void)address;
    }
}
static int32_t upload(uint32_t size, uint32_t rate, bool stereo, uint32_t size2, uint32_t rate2)
{
    header(left, SOURCE, size, rate); header(right, SECOND, size2, rate2);
    ++calls; emit(1); emit(size); emit(rate); emit(stereo); emit(size2); emit(rate2);
    int32_t result = ship_sound_sample_upload(sound, left, stereo ? right : NULL);
    emit((uint32_t)result); snapshot(); return result;
}
static int32_t release(unsigned index)
{
    ++calls; emit(2); emit(index);
    int32_t result = ship_sound_sample_release(sound, index);
    emit((uint32_t)result); snapshot(); return result;
}
static void reset_voices(bool deferred)
{
    ++calls; emit(3); emit(deferred);
    _spu_env = deferred ? 1 : 0;
    SpuSetKey(1, 0xffffff);
    const uint64_t before = ship_psyz_clock()->ticks;
    ship_sound_voices_reset(sound);
    emit((uint32_t)(ship_psyz_clock()->ticks - before));
    snapshot();
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    output = fopen(argv[1], "wb"); assert(output);
    storage = malloc(SOURCE_SIZE + 1); second_storage = malloc(1025); ram = malloc(RAM_SIZE);
    assert(storage && second_storage && ram);
    left = storage + 1; right = second_storage + 1;
    for (unsigned i = 0; i < SOURCE_SIZE; ++i) left[i] = (uint8_t)(i * 13u + (i >> 7) + 0x57u);
    for (unsigned i = 0; i < 1024; ++i) right[i] = (uint8_t)(i * 17u + (i >> 5) + 0x71u);
    sound = calloc(1, sizeof *sound); blocks = calloc(RECORDS, sizeof *blocks);
    assert(sound && blocks);
    sound->driver = &ship_sound_spu;
    /* Registration without a device still supplies pitch, ownership and
     * stereo sizes. No payload is available for a transfer. */
    uint8_t vag[48] = {0};
    header(vag, 0, 128, 22050);
    ShipSoundState silent = {.reverb.enabled = 1};
    assert(ship_sound_sample_upload(&silent, vag, vag) == 0);
    assert(silent.samples[0].base_pitch == 2048 && silent.samples[0].size2 == 128);
    assert(!silent.samples[0].spu_addr && !silent.samples[0].spu_addr2 && !silent.uploaded_bytes);
    assert(ship_sound_sample_release(&silent, 0) == 1);
    assert(ship_sound_sample_upload(&silent, vag, NULL) == 0 && !silent.samples[0].size2);
    if (sizeof(void *) > 4) assert((uintptr_t)sound > UINT32_MAX && (uintptr_t)blocks > UINT32_MAX && (uintptr_t)left > UINT32_MAX);
    ship_psyz_clock_reset();
    seed_game();
    init(false, 0); /* Real first public initialization, including SpuStart. */
    const uint32_t hot[] = {0,1,2,UINT32_MAX};
    for (unsigned level = 0; level < 2; ++level) {
        for (unsigned i = 0; i < 4; ++i) { seed_sdk(); init(level == 0, hot[i]); }
    }
    const uint32_t sizes[] = {0,1,2,7,8,15,16,17,63,64,65,127,128,129};
    for (unsigned mode = 0; mode < 2; ++mode) {
        prepare(mode);
        for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
            int32_t index = upload(sizes[i], 44100, (i & 1) != 0, 17, 44100);
            assert(index >= 0);
            assert(release((unsigned)index) == 1);
            assert(release((unsigned)index) == 1); /* Retained addresses. */
        }
    }
    prepare(0); enabled(0);
    assert(upload(64,44100,false,0,0) == -1); assert(release(0) == -1);
    enabled(1); assert(release(0) == -1);
    assert(upload(0x80000,44100,false,0,0) == -2);
    prepare(0);
    for (unsigned i = 0; i < 128; ++i) sample(i, 0x2000 + i * 16, 16, 0, 0, 4096);
    assert(upload(64,44100,false,0,0) == -3); /* Allocation precedes table search. */
    prepare(0); assert(upload(64,22050,true,64,44100) == -4);
    assert(release(0) == 1); /* Left upload survives rate mismatch. */
    prepare(0); assert(upload(64,44100,true,0x80000,44100) == -2);
    assert(release(0) == 1); /* Left upload survives second allocation failure. */
    prepare(0);
    sample(0, 0x2468, 0, 0x3450, 0x1357, 999);
    assert(upload(64,44100,false,0,0) == 0); /* Mono preserves stale right fields. */
    assert(release(0) == 1);
    sample(0, 0x2468, 23, 0, 0x1234, 99); assert(release(0) == 1);
    const uint32_t rates[] = {0,22050,44100,48000,0x7ffff,0x80000,0x7fffffff,0x80000000,UINT32_MAX};
    prepare(0);
    for (unsigned i = 0; i < sizeof rates / sizeof *rates; ++i) {
        assert(upload(64,rates[i],false,0,0) == 0); assert(release(0) == 1);
    }
    prepare(0); assert(upload(64,44100,true,65,44100) == 0);
    reset_voices(false); reset_voices(false);
    seed_game(); enabled(0); reset_voices(false);
    seed_game(); reset_voices(true);
    assert(fclose(output) == 0);
    free(storage); free(second_storage); free(ram);
    free(sound); free(blocks);
    printf("sound state: %u original/native reset, upload, ownership and key-off captures\n", calls);
    return 0;
}
