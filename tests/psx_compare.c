#include "psx_compare.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    PsxComparison c = {0};
    LinkFrame one = {.psx_count = 1}, two = {.psx_count = 2};
    LinkPsxTick ticks[2] = {{.session = 1, .count = 12}, {.session = 1, .count = 12}};
    /* Two updates on one side straddle separate fields on the other.
     * Alternate which CPU crosses the sample point first, past ring wrap. */
    for (unsigned i = 0; i < 80; i++) {
        ticks[0].tick = i * 2;
        ticks[1].tick = i * 2 + 1;
        ticks[1].ship[11].position[2] = 128 + (int)i;
        psx_compare_feed(&c, i & 1, &two, ticks);
        psx_compare_feed(&c, !(i & 1), &one, ticks);
        psx_compare_feed(&c, !(i & 1), &one, ticks + 1);
    }
    assert(c.matched == 160 && psx_compare_report(&c, true));

    /* Missing the final tick before a restart must not shift later pairs. */
    ticks[0].tick = 160;
    ticks[1].tick = 0;
    ticks[1].restart = 1;
    psx_compare_feed(&c, 0, &two, ticks);
    psx_compare_feed(&c, 1, &one, ticks + 1);
    assert(c.unpaired == 1 && c.matched == 161 && !c.different);
    assert(!psx_compare_report(&c, true));

    c = (PsxComparison){0};
    psx_compare_feed(&c, 1, &two, ticks);
    ticks[0].ship[11].rotation[2]++;
    ticks[1].random++;
    psx_compare_feed(&c, 0, &two, ticks);
    assert(c.matched == 2 && c.different == 2 && !psx_compare_report(&c, true));

    c = (PsxComparison){0};
    psx_compare_feed(&c, 0, &two, ticks);
    psx_compare_feed(&c, 1, &one, ticks);
    assert(!psx_compare_report(&c, true));
    puts("E/P gameplay: field skew, restarts, mismatches and truncated streams passed");
    return 0;
}
