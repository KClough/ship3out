/* M CD-ROM audio boundary. */
#ifndef SHIP_PSYZ_CD_AUDIO_H
#define SHIP_PSYZ_CD_AUDIO_H
#include <stddef.h>
#include <stdint.h>
/* Apply the current CdMix matrix in place to decoded stereo CD-DA/XA PCM.
 * Coefficients are unsigned Q7; sums saturate before SPU input gain. */
void ship_psyz_cd_mix(int16_t *pcm, size_t frames);
#endif
