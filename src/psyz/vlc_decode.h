#ifndef SHIP_PSYZ_VLC_DECODE_H
#define SHIP_PSYZ_VLC_DECODE_H
#include <stdint.h>

/* Native suspend state for retail 8015be10. Bitstream registers stay 32-bit;
 * input/output cursors retain host pointer width. */
typedef struct ShipVlcState {
    uint32_t v0, v1, t0, a2, t2, t3, t7, t8, t9, continuation;
    const uint32_t *input;
    uint16_t *output, *end;
} ShipVlcState;

/* Retail MDEC run-length decoder, 8015bdc4/8015be10. */
typedef struct ShipVlc {
    uint16_t *scratch;            /* 0x1f800000: builder writes 428 bytes, decoder reads them */
    const uint16_t *coefficients; /* DAT_801785c8: 216 bytes as 108 little-endian halfwords */
    uint32_t *limit;              /* vlc_output_halfword_limit (0x801786a0) */
    ShipVlcState *saved;
} ShipVlc;

void ship_vlc_build_table(const ShipVlc *vlc);
/* Returns 1 when output hit the halfword limit (state saved for a resume
 * call with bs == NULL), 0 when the frame is complete. */
uint32_t ship_vlc_decode(const ShipVlc *vlc, const uint32_t *bs, uint32_t *out);

#endif
