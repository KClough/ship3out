// The DS side of the PS1 voices: start, change and stop the DS's own sound
// channels through libnds (the ARM7 owns the sound registers).
#include <nds.h>
#include <stdint.h>

static bool enabled;
static bool stops_pending;
#ifdef DS_STATS
uint32_t ds_snd_t_run, ds_snd_t_fifo, ds_snd_n_run;
#endif

static void enable(void)
{
    if (enabled) return;
    soundEnable();
    enabled = true;
}

void ds_snd_flush(const void *data, uint32_t bytes)
{
    DC_FlushRange(data, bytes);
}

int ds_snd_play(int ch, const void *data, uint32_t bytes, int loop, uint32_t loop_words,
                uint32_t hz, unsigned vol, unsigned pan)
{
    enable();
#ifdef DS_STATS
    const uint32_t t = cpuGetTiming();
#endif
    int r = soundPlaySampleChannel(ch, data, SoundFormat_ADPCM, bytes, (u16)hz, (u8)vol,
                                  (u8)pan, loop != 0, (u16)loop_words);
    stops_pending = false; // The play reply also acknowledges preceding stops.
#ifdef DS_STATS
    ds_snd_t_fifo += cpuGetTiming() - t;
#endif
    return r;
}

void ds_snd_set(int ch, uint32_t hz, unsigned vol, unsigned pan, unsigned what)
{
    if (what & 1) soundSetFreq(ch, (u16)hz);
    if (what & 2) soundSetVolume(ch, (u8)vol);
    if (what & 4) soundSetPan(ch, (u8)pan);
}

// Unlike soundKill(), check for a full software FIFO: a lost stop would
// leave the hardware reading a sample after we free it.
static void send_command(unsigned fifo, uint32_t command)
{
    while (!fifoSendValue32(fifo, command)) swiWaitForVBlank();
}

void ds_snd_stop(int ch)
{
    send_command(FIFO_SOUND, SOUND_KILL | (ch << 16));
    stops_pending = true;
}

void ds_snd_sync(void)
{
    if (!stops_pending) return;
    // BlocksDS dispatches all channels in order on one ARM7 FIFO thread.
    // SOUND_KILL has no reply; use the read-only battery query as a fence.
    fifoMutexAcquire(FIFO_PM);
    send_command(FIFO_PM, PM_REQ_BATTERY);
    fifoWaitValue32(FIFO_PM);
    (void)fifoGetValue32(FIFO_PM);
    fifoMutexRelease(FIFO_PM);
    stops_pending = false;
}

#ifdef DS_STATS
/* Timing for the DS_STATS report: the Makefile wraps these two only then. */
void __real_spu_ds_run(unsigned frames);
void __wrap_spu_ds_run(unsigned frames)
{
    const uint32_t t = cpuGetTiming();
    extern volatile uint32_t ds_phase;
    const uint32_t phase = ds_phase;
    ds_phase = 6;
    __real_spu_ds_run(frames);
    ds_phase = phase;
    ds_snd_t_run += cpuGetTiming() - t;
    ds_snd_n_run++;
}

uint32_t ds_snd_t_game, ds_snd_n_game;
struct ShipSoundState;
void __real_ship_sound_update(struct ShipSoundState *sound, int countdown);
void __wrap_ship_sound_update(struct ShipSoundState *sound, int countdown)
{
    const uint32_t t = cpuGetTiming();
    extern volatile uint32_t ds_phase;
    const uint32_t phase = ds_phase;
    ds_phase = 6;
    __real_ship_sound_update(sound, countdown);
    ds_phase = phase;
    ds_snd_t_game += cpuGetTiming() - t;
    ds_snd_n_game++;
}
#endif
