/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 4f68695748e8e672ef3b7b66935558c98024e2e32ec1dbf8c109b03efab91f4b
 */
/* 8017bcec: twelve Q15 pitch multipliers for whole semitones within an octave.
 * FUN_8016c410 multiplies the selected entry by the fine-pitch ratio at
 * 8017bd04 before applying the octave shift. */
#include <stdint.h>

const uint16_t spu_semitone_pitch_multipliers[12] = {
    0x8000, 0x879c, 0x8fac, 0x9837, 0xa145, 0xaadc,
    0xb504, 0xbfc8, 0xcb2f, 0xd744, 0xe411, 0xf1a1,
};
