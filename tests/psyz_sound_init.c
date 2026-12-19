/* Native-only policy checks. Retail common-attribute residue and ignored CD
 * attenuation are deliberately not used as expected PCM for these cases. */
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <libcd.h>
#include <libspu.h>
#include "libspu_private.h"
#include "sound_init.h"
#include "cd_audio.h"
#include "pal.h"
#include "wipe/spu.h"

static void matrix_cases(void)
{
    static const struct {
        CdlATV matrix;
        int16_t input[2],expected[2];
    } cases[]={
        {{128,0,128,0},{-32768,32767},{-32768,32767}},
        {{0,0,0,0},{-32768,32767},{0,0}},
        {{0,128,0,128},{-32768,32767},{32767,-32768}},
        {{64,64,64,64},{12000,-8000},{2000,2000}},
        {{255,255,255,255},{32767,32767},{32767,32767}},
        {{255,255,255,255},{-32768,-32768},{-32768,-32768}},
        {{1,255,129,64},{-1,127},{63,126}},
        {{128,0,128,0},{-1,1},{-1,1}},
        {{1,0,1,0},{-1,127},{-1,0}}
    };
    for(unsigned i=0;i<sizeof cases/sizeof *cases;++i){
        CdlATV matrix=cases[i].matrix;
        int16_t pcm[2]={cases[i].input[0],cases[i].input[1]};
        assert(CdMix(&matrix)==1);ship_psyz_cd_mix(pcm,1);
        assert(pcm[0]==cases[i].expected[0]);assert(pcm[1]==cases[i].expected[1]);
    }
}

static void cd_dsp(void)
{
    const int16_t input[]={400,-800,-1200,1600};
    int16_t output[4];uint8_t captured[4];
    spu_reset();
    spu_write_reg(0x1f801d80,0x2000);spu_write_reg(0x1f801d82,0x2000);
    spu_write_reg(0x1f801db0,0x4000);spu_write_reg(0x1f801db2,0x4000);
    /* CD must still sound while voice enable/mute bits are both clear. */
    spu_write_reg(0x1f801daa,1);spu_run_cd(input,2);
    assert(spu_take(output,2)==2);
    assert(output[0]==100 && output[1]==-200 && output[2]==-300 && output[3]==400);
    spu_read_ram(0,captured,4);
    assert(captured[0]==0x90 && captured[1]==1 && captured[2]==0x50 && captured[3]==0xfb);
    spu_read_ram(0x400,captured,4);
    assert(captured[0]==0xe0 && captured[1]==0xfc && captured[2]==0x40 && captured[3]==6);
    spu_write_reg(0x1f801daa,0);spu_run_cd(input,2);
    assert(spu_take(output,2)==2);
    assert(output[0]==0 && output[1]==0 && output[2]==0 && output[3]==0);
    /* Capture is independent of the CD mixer-enable bit. */
    spu_read_ram(4,captured,4);assert(captured[0]==0x90 && captured[1]==1);
    spu_write_reg(0x1f801daa,1);spu_run(2);assert(spu_take(output,2)==2);
    assert(output[0]==0 && output[1]==0 && output[2]==0 && output[3]==0);
}

static void cd_music_mute(void)
{
    enum { FRAMES = 256 };
    static const uint8_t block[16] = {
        0, 3, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
        0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
    };
    int16_t input[FRAMES * 2], baseline[FRAMES * 2], output[FRAMES * 2];
    for (unsigned i = 0; i < FRAMES; ++i) {
        input[2 * i] = 16000;
        input[2 * i + 1] = -12000;
    }
    for (unsigned phase = 0; phase < 3; ++phase) {
        spu_set_cd_muted(phase == 1);
        spu_reset(); /* Host policy survives device initialization. */
        spu_write_ram(0x1000, block, sizeof block);
        spu_write_reg(0x1f801c00, 0x3fff);
        spu_write_reg(0x1f801c02, 0x3fff);
        spu_write_reg(0x1f801c04, 0x1000);
        spu_write_reg(0x1f801c06, 0x0200);
        spu_write_reg(0x1f801c0e, 0x0200);
        spu_write_reg(0x1f801d80, 0x3fff);
        spu_write_reg(0x1f801d82, 0x3fff);
        spu_write_reg(0x1f801db0, 0x7fff);
        spu_write_reg(0x1f801db2, 0x7fff);
        spu_write_reg(0x1f801daa, 0xc001);
        spu_write_reg(0x1f801d88, 1);
        spu_run_cd(phase ? input : NULL, FRAMES);
        assert(spu_take(output, FRAMES) == FRAMES);
        if (phase == 0) {
            bool audible = false;
            for (unsigned i = 0; i < FRAMES * 2; ++i) audible |= output[i] != 0;
            assert(audible);
            memcpy(baseline, output, sizeof baseline);
        } else if (phase == 1) {
            assert(memcmp(baseline, output, sizeof baseline) == 0);
            uint8_t captured[2];
            spu_read_ram(0, captured, sizeof captured);
            assert(captured[0] == 0x80 && captured[1] == 0x3e);
            spu_read_ram(0x400, captured, sizeof captured);
            assert(captured[0] == 0x20 && captured[1] == 0xd1);
            assert(spu_read_reg(0x1f801daa) == 0xc001);
            assert(spu_read_reg(0x1f801db0) == 0x7fff);
        } else {
            assert(memcmp(baseline, output, sizeof baseline) != 0);
        }
    }
    puts("music-off: CD inaudible, effect PCM unchanged, raw CD capture retained; music-on restored");
}

static void assert_common(uint16_t cd)
{
    assert(spu_read_reg(0x1f801d80)==0x3fc0);assert(spu_read_reg(0x1f801d82)==0x3fc0);
    assert(spu_read_reg(0x1f801db0)==cd && spu_read_reg(0x1f801db2)==cd);
    assert(spu_read_reg(0x1f801db4)==0 && spu_read_reg(0x1f801db6)==0);
    assert((spu_read_reg(0x1f801daa)&15)==1);
}

int main(void)
{
    matrix_cases();cd_dsp();cd_music_mute();ship_psyz_clock_reset();
    ShipSoundState sound={0};SPU_MALLOC records[129];
    sound.uploaded_bytes=12345;sound.master_volume[0]=75;sound.master_volume[1]=76;
    sound.cd_volume=191;sound.reverb.active=7;sound.reverb.depth=23;
    sound.channels[23].owner=17;sound.channels[23].pitch=1234;
    sound.slots[23].mode=9;sound.slots[23].volume=127;
    sound.samples[127].base_pitch=2345;
    const uint8_t modes[]={0,1,2,255};
    for(unsigned m=0;m<sizeof modes/sizeof *modes;++m){
        for(unsigned i=0;i<128;++i){
            sound.samples[i].spu_addr=100;sound.samples[i].size=200;
            sound.samples[i].spu_addr2=300;sound.samples[i].size2=400;
        }
        for(unsigned i=0;i<24;++i){
            sound.channels[i].dirty=31;sound.channels[i].voice_flags=4;sound.channels[i].key_on_delay=5;
            sound.slots[i].lifetime=11;sound.slots[i].flags=12;
            sound.slots[i].channel0=2;sound.slots[i].channel1=3;
        }
        sound.release_mask=0xffffff;sound.ready=1;sound.reverb.reserved=1;sound.voice_cursor=20;
        ship_sound_initialize(&sound,modes[m],&ship_sound_spu,records);assert_common(0x3fc0);
        assert(sound.output_mode==modes[m] && sound.reverb.enabled==1);
        assert(sound.reverb.reserved==0 && sound.ready==0 && sound.release_mask==0 && sound.voice_cursor==0);
        assert(sound.uploaded_bytes==12345 && sound.samples[127].base_pitch==2345);
        assert(sound.reverb.active==7 && sound.reverb.depth==23);
        assert(sound.channels[23].owner==17 && sound.channels[23].pitch==1234);
        assert(sound.slots[23].mode==9 && sound.slots[23].volume==127);
        for(unsigned i=0;i<128;++i){
            assert(sound.samples[i].spu_addr==0 && sound.samples[i].size==0);
            assert(sound.samples[i].spu_addr2==0 && sound.samples[i].size2==0);
        }
        for(unsigned i=0;i<24;++i){
            assert(sound.channels[i].dirty==0 && sound.channels[i].voice_flags==0 && sound.channels[i].key_on_delay==0);
            assert(sound.slots[i].lifetime==0 && sound.slots[i].flags==0);
            assert(sound.slots[i].channel0==-1 && sound.slots[i].channel1==-1);
        }
        assert(sound.master_volume[0]==75 && sound.master_volume[1]==76 && sound.cd_volume==191);
        int16_t pcm[]={-12800,25600};ship_psyz_cd_mix(pcm,1);
        assert(pcm[0]==(modes[m]==1 ? 4900 : -9900));assert(pcm[1]==(modes[m]==1 ? 4900 : 19800));
        /* Previously enabled sweep/external inputs must not leak into G. */
        spu_write_reg(0x1f801d80,0x807f);spu_write_reg(0x1f801db4,0x1234);spu_write_reg(0x1f801daa,0xc00f);
        ship_sound_common_volume(&sound,0x14b,-1,191,255,(ShipSoundExternal){0});assert_common(0x2f80);
        assert(sound.master_volume[0]==75 && sound.master_volume[1]==255 && sound.cd_volume==191);
        pcm[0]=-12800;pcm[1]=25600;ship_psyz_cd_mix(pcm,1);
        assert(pcm[0]==(modes[m]==1 ? 3700 : -7400));assert(pcm[1]==(modes[m]==1 ? 3700 : 14800));
        ship_sound_scale(&sound,128);assert_common(0x17c0);assert(sound.cd_volume==191);
        ship_sound_cd_volume(&sound,255);assert_common(0x3f80);
        ship_sound_master_volume(&sound,255,0);assert_common(0x3f80);
        assert(sound.master_volume[0]==255 && sound.master_volume[1]==0);
        sound.reverb.enabled=0;uint8_t old_mode=sound.output_mode;
        ship_sound_output_mode(&sound,1,(ShipSoundExternal){0});assert(sound.output_mode==old_mode);
        ship_sound_scale(&sound,0);assert_common(0); /* Not guarded by enabled. */
        sound.reverb.enabled=1;ship_sound_output_mode(&sound,1,(ShipSoundExternal){0});assert_common(0x3f80);
        assert(sound.output_mode==1);
        /* Restore preserved caller inputs for the next initialization. */
        sound.master_volume[0]=75;sound.master_volume[1]=76;sound.cd_volume=191;
    }
    const struct {int32_t level,scale;uint16_t cd;uint8_t stored;} edges[]={
        {255,255,0x3f80,255},{191,128,0x17c0,191},{-1,256,0,255},
        {256,-1,0,0},{257,-1,0,1},{INT32_MIN,INT32_MAX,0,0},
        {INT32_MAX,INT32_MAX,0x3f80,255}
    };
    for(unsigned i=0;i<sizeof edges/sizeof *edges;++i){
        ship_sound_common_volume(&sound,75,75,edges[i].level,edges[i].scale,(ShipSoundExternal){0});
        assert_common(edges[i].cd);assert(sound.cd_volume==edges[i].stored);
    }
    puts("native sound initialization/common controls, CD matrix saturation/routing and actual DSP input/capture passed");
}
