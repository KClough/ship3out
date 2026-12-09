#ifndef SHIP_PSYZ_TICK_SCALE_H
#define SHIP_PSYZ_TICK_SCALE_H
#include <stdbool.h>
#include <stdint.h>

/* Exact low 64 bits of floor/ceil(value * numerator / denominator), without
 * a 128-bit intermediate. Kernel rates have nonzero denominator and satisfy
 * (denominator - 1) * numerator <= UINT64_MAX. The quotient's multiplication
 * deliberately retains the same modulo-2^64 result as narrowing wide math. */
static inline uint64_t ship_tick_scale(uint64_t value, uint64_t numerator,
                                       uint32_t denominator, bool round_up)
{
    uint64_t whole = value / denominator;
    uint64_t remainder = value % denominator;
    whole *= numerator;
    remainder *= numerator;
    return whole + remainder / denominator +
           (round_up && remainder % denominator != 0);
}
#endif
