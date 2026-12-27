/* Native retail CdMix (801612d8 -> 8016848c): commit four attenuation
 * bytes. Mapping follows PSY-Z libcd CD_vol; playback retains wipe's decoder.
 * Unsigned Q7 matrix arithmetic: psx-spx CD-ROM controller sound map. */
#include <libcd.h>
#include "psyz_memory.h"
#include "cd_audio.h"
#include "pal.h"

static CdlATV attenuation = {0x80, 0, 0x80, 0};

bool ship_psyz_mix_memory(ShipPsyzVisit visit, void *ctx)
{
    return visit(ctx, &attenuation, sizeof attenuation);
}

/* Straight-line retail path. The matrix takes effect at CD_vol's final
 * 1f801803 = 0x20 apply write, after 35 instructions; 42 in all. */
int CdMix(CdlATV *volume)
{
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(31);
    attenuation = *volume;
    ship_psyz_advance_by(1);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    return 1;
}

void ship_psyz_cd_mix(int16_t *pcm, size_t frames)
{
    const int ll=attenuation.val0, lr=attenuation.val1;
    const int rr=attenuation.val2, rl=attenuation.val3;
    for (size_t i=0; i<frames; ++i) {
        const int left=pcm[2*i], right=pcm[2*i+1];
        const int out_l=(left*ll+right*rl)>>7;
        const int out_r=(left*lr+right*rr)>>7;
        pcm[2*i]=(int16_t)(out_l < -32768 ? -32768 : out_l > 32767 ? 32767 : out_l);
        pcm[2*i+1]=(int16_t)(out_r < -32768 ? -32768 : out_r > 32767 ? 32767 : out_r);
    }
}
