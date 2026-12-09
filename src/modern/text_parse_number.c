/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"
#include "bios_libc.h"

int32_t ship_text_parse_number(const uint8_t *text)
{
    uint8_t digits[6];
    uint32_t count = 0;
    while ((uint32_t)(*text - '0') >= 10u)
        ++text;
    while ((uint32_t)(*text - '0') < 10u && count < 5)
        digits[count++] = *text++;
    uint32_t first = 0;
    while (first + 1 < count && digits[first] == '0')
        ++first;
    digits[count] = 0;
    return ship_bios_atoi((const char *)&digits[first]);
}
