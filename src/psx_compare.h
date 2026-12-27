#pragma once

#include <stdbool.h>
#include "wipe/link.h"

/* Sampling is by update entry, not by field. Either CPU can cross an update
 * boundary first. Keep the unmatched prefix until its peer arrives. */
typedef struct {
    LinkPsxTick pending[32];
    unsigned first, size;
    LinkPsxStats last;
    uint64_t cycles, words;
    unsigned intervals, late, peak_ram, peak_vram;
    bool racing;
} PsxStream;

typedef struct {
    PsxStream side[2];
    unsigned matched, different, unpaired;
} PsxComparison;

void psx_compare_feed(PsxComparison *comparison, unsigned side, const LinkFrame *frame, const LinkPsxTick *ticks);
bool psx_compare_report(const PsxComparison *comparison, bool require_race);
