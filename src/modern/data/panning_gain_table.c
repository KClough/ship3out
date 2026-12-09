/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * bb3305268cd80b9ec5f01f68c1f8279d5885d94967ac304c8bac4993c8e10c7c
 */
/* 80175e7c, 32 bytes: the byte panning-gain table FUN_80121d4c applies to
   SFX volume, then the zero bytes that carry it to the audio words.

   FUN_80121d4c computes a stereo pair from one volume: the left channel
   volume is volume * table[position] >> 8 and the right one is
   volume * table[30 - position] >> 8, so the position 0..30 walks a
   symmetric fade and the extremes read the zero tail and silence their
   channel. The ramp holds 0xff for positions 0..10, then falls f3, e6,
   da, cd, b3, a7, 8f, 77, 5f, 47, 30, 17 to 0 at position 23, and the
   bytes at 80175e94..9b stay zero; the live audio words at 80175e9c
   begin right after, so the image places exactly these 32 bytes here. */

#include <stdint.h>

/* 80175e7c */
const uint8_t panning_gain_table[32] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xf3, 0xe6, 0xda, 0xcd, 0xb3,
    0xa7, 0x8f, 0x77, 0x5f, 0x47, 0x30, 0x17, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
