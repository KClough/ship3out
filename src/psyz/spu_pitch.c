/* Retail SDK FUN_8016c410 behavior, recovered from ag3-decomp revision
 * 8cbb764f69a57a520f19d758fb93ccba88a0ca74. Reconstructed game-code notice:
 * src/modern/UPSTREAM_NOTICE; this is not PSY-Z's approximate s_n2p.c.
 * The tables retain the retail values and addresses in their comments. */
#include <stdint.h>
#include "data/spu_semitone_pitch_table.c"
#include "data/spu_fine_pitch_table.c"

uint16_t _spu_note2pitch(uint16_t center_hi, uint16_t center_lo,
                         uint16_t note_hi, uint16_t note_lo)
{
    uint16_t fine_sum = (uint16_t)(note_lo + center_lo);
    int16_t semitones = (int16_t)(note_hi + (fine_sum >> 7) - center_hi);
    int octave = semitones / 12 - 2;
    int remainder = semitones % 12;
    if (remainder < 0) {
        remainder += 12;
        --octave;
    }
    uint32_t pitch = ((uint32_t)spu_semitone_pitch_multipliers[remainder] *
                      spu_fine_pitch_multipliers[fine_sum & 127u]) >> 16;
    if (octave >= 0)
        return 0x3fff;
    unsigned shift = (unsigned)-octave;
    /* MIPS variable shifts mask their counts; keep that behavior defined on
     * both host widths rather than invoking C's shift-by-width UB. */
    pitch += UINT32_C(1) << ((shift - 1u) & 31u);
    return (uint16_t)(pitch >> (shift & 31u));
}
