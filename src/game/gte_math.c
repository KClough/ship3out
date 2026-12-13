#include "gte_math.h"

extern const int16_t square_root_coefficients[192];
extern const int16_t rsin_quarter_wave[1032];

uint32_t ship_square_root0(Gte *gte, int32_t value)
{
    gte_write_data(gte, 30, (uint32_t)value);
    unsigned leading = gte_read_data(gte, 31);
    if (leading == 32) return 0; /* Both 0 and -1 take this retail branch. */
    unsigned even = leading & ~1u;
    int32_t mantissa = even >= 24 ? (int32_t)((uint32_t)value << (even - 24)) :
                                   value >> (24 - even);
    /* Negative inputs normalize to -256..-65. Retail's signed lookup
     * consequently reads 258..640 bytes before its root table, inside the
     * adjacent sine table. Use that actual scalar data explicitly: native
     * arrays need neither guest placement nor out-of-bounds pointer reads. */
    int16_t coefficient = mantissa < 0 ? rsin_quarter_wave[1032 + mantissa - 64] :
                                        square_root_coefficients[mantissa - 64];
    return ((uint32_t)(int32_t)coefficient << ((31 - even) >> 1)) >> 12;
}
