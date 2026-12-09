/* Native 801221dc, 80122284 and 801222f4.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <libspu.h>
#include "sound_reverb.h"

void ship_sound_reverb_enable(ShipSoundReverb *state)
{
    if (state->enabled != 0 && state->reserved == 0) {
        SpuSetReverb(1);
        SpuSetReverbVoice(1, 0xffffffu);
        SpuReverbAttr params;
        params.mask = SPU_REV_MODE;
        params.mode = SPU_REV_MODE_STUDIO_C;
        SpuSetReverbModeParam(&params);
        long result = SpuReserveReverbWorkArea(1);
        if (result == 1) {
            state->reserved = 1;
            state->active = 0;
            state->depth = 0x40;
            SpuClearReverbWorkArea(SPU_REV_MODE_STUDIO_C);
            SpuSetReverb(1);
        }
    }
}

void ship_sound_reverb_activate(ShipSoundReverb *state)
{
    if (state->enabled != 0 && state->reserved != 0) {
        SpuReverbAttr params;
        params.mask = SPU_REV_DEPTHL | SPU_REV_DEPTHR;
        params.depth.left = (short)((uint32_t)state->depth << 8);
        params.depth.right = (short)(0u - ((uint32_t)state->depth << 8));
        SpuSetReverbModeParam(&params);
        state->active = 1;
    }
}

void ship_sound_reverb_depth(ShipSoundReverb *state, uint8_t depth)
{
    if (state->enabled != 0 && state->reserved != 0) {
        if (depth >= 0x80)
            depth = 0x7f;
        state->depth = depth;
        if (state->active != 0) {
            SpuReverbAttr params;
            params.mask = SPU_REV_DEPTHL | SPU_REV_DEPTHR;
            params.depth.left = (short)((uint32_t)state->depth << 8);
            params.depth.right = (short)(0u - ((uint32_t)state->depth << 8));
            SpuSetReverbModeParam(&params);
        }
    }
}
