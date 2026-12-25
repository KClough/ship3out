/* Synchronous SPU output for the native sound driver. Device calls may service
 * interrupts and observe game state before returning.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include <libcd.h>
#include <libspu.h>
#include "pal.h"
#include "sound_state.h"

static void common_volume(uint32_t volume, ShipSoundExternal external)
{
    short cd = (short)(volume << 6);
    SpuCommonAttr attr = {
        .mask = 0,
        .mvol = {0x3fc0, 0x3fc0},
        .mvolmode = {SPU_VOICE_DIRECT, SPU_VOICE_DIRECT},
        .cd = {.volume = {cd, cd}, .reverb = 0, .mix = 1},
        .ext = {.volume = {external.left, external.right}, .reverb = external.reverb, .mix = external.mix}
    };
    SpuSetCommonAttr(&attr);
}

static void cd_mix(uint8_t mode, uint32_t volume)
{
    uint8_t diagonal = (uint8_t)(((mode == 1 ? volume >> 1 : volume) * 25u) >> 6);
    uint8_t cross = mode == 1 ? diagonal : 0;
    CdlATV mix = {diagonal, cross, diagonal, cross};
    CdMix(&mix);
}

static void initialize(uint8_t mode, void *allocation_records)
{
    SpuInit();
    SpuInitMalloc(128, allocation_records);
    common_volume(255, (ShipSoundExternal){0});
    cd_mix(mode, 255);
    SpuSetTransferMode(0);
}

static int32_t allocate(uint32_t size)
{
    return (int32_t)SpuMalloc((int32_t)size);
}

static void transfer(uint32_t address, uint8_t *payload, uint32_t size)
{
    SpuSetTransferStartAddr(address);
    SpuWrite(payload, size);
    SpuIsTransferCompleted(1);
}

static void release(uint32_t address)
{
    SpuFree(address);
}

static void key(bool on, uint32_t mask)
{
    SpuSetKey(on ? SPU_ON : SPU_OFF, mask);
}

static bool ended(uint32_t mask)
{
    int32_t status = SpuGetKeyStatus(mask);
    return status == SPU_OFF || status == SPU_ON_ENV_OFF;
}

static void voice(unsigned index, const ShipSoundChannel *channel, uint32_t dirty, bool muted)
{
    SpuVoiceAttr attr;
    attr.voice = 1u << index;
    attr.mask = (dirty & 0x7fffffffu) | (muted ? 3u : 0u);
    attr.pitch = (uint16_t)channel->pitch;
    attr.addr = channel->spu_addr;
    attr.volume.left = muted ? 0 : (int16_t)((int32_t)(int16_t)channel->vol_left * 75 >> 7);
    attr.volume.right = muted ? 0 : (int16_t)((uint32_t)((int32_t)(int16_t)channel->vol_right * 75) >> 7);
    SpuSetVoiceAttr(&attr);
}

static void reverb_depth(uint8_t depth)
{
    SpuReverbAttr params;
    params.mask = SPU_REV_DEPTHL | SPU_REV_DEPTHR;
    params.depth.left = (short)((uint32_t)depth << 8);
    params.depth.right = (short)(0u - ((uint32_t)depth << 8));
    SpuSetReverbModeParam(&params);
}

/* Hardware startup only (801221dc and 80122284). Reservation is a real SDK
 * result; publish the game flags before clearing the work area. */
void ship_sound_reverb_enable(ShipSoundReverb *state)
{
    if (!state->enabled || state->reserved) return;
    SpuSetReverb(1);
    SpuSetReverbVoice(1, 0xffffffu);
    SpuReverbAttr params;
    params.mask = SPU_REV_MODE;
    params.mode = SPU_REV_MODE_STUDIO_C;
    SpuSetReverbModeParam(&params);
    if (SpuReserveReverbWorkArea(1) == 1) {
        state->reserved = 1;
        state->active = 0;
        state->depth = 0x40;
        SpuClearReverbWorkArea(SPU_REV_MODE_STUDIO_C);
        SpuSetReverb(1);
    }
}

void ship_sound_reverb_activate(ShipSoundReverb *state)
{
    if (state->enabled && state->reserved) {
        reverb_depth(state->depth);
        state->active = 1;
    }
}

#ifndef SHIP_PSX
static void until(uint64_t ticks)
{
    /* Device feedback is synchronous. DMA or an interrupt can already
     * have taken the mixer past this event; never rewind it. */
    if (ship_psyz_clock()->ticks < ticks) ship_psyz_advance_to(ticks);
}
#endif

const ShipSoundDriver ship_sound_spu = {
    .initialize = initialize,
    .common_volume = common_volume,
    .cd_mix = cd_mix,
    .allocate = allocate,
    .transfer = transfer,
    .release = release,
    .advance = ship_psyz_advance_by,
    .atomic = ship_psyz_advance_atomic,
    .key = key,
    .voice = voice,
    .ended = ended,
    .reverb_depth = reverb_depth,
#ifndef SHIP_PSX
    .until = until,
#endif
};
