#include "playback.h"
#include <stdio.h>

bool lab_verify_playback(HostPlayback *player, const Machine *ref, bool headless)
{
    Lab *lab = player->lab;
    if (lab->driving || !ref->entered || !ref->asked) return true;

    const LabCase *c = &lab->cases[lab->index];
    const LabPair *pair = &c->pair[lab->recorded];
    const LabTrack *track = &lab->tracks[lab->side];
    const uint32_t offset = ref->cursor.words - c->fork;
    if (!lab->stale && offset < track->count && ref->last.history_witness != track->points[offset].witness) {
        fprintf(stderr, "lab: %s %s %c word %u: expected %08x got %08x\n", pair->id,
                lab->recorded ? "Recorded" : "Hold", 'A' + lab->side, ref->cursor.words,
                track->points[offset].witness, ref->last.history_witness);
        lab->stale = true;
        if (headless) return false;
    }
    if (demo_over(player->played, &ref->cursor) &&
        (ref->cursor.words < host_viewer_end(player) || ref->last.phase != PHASE_RACE)) {
        fprintf(stderr, "lab: %s ended outside the case window\n", pair->id);
        return false;
    }
    return true;
}

bool lab_next_verification(Lab *lab, uint32_t word)
{
    const LabPair *pair = &lab->cases[lab->index].pair[lab->recorded];
    printf("lab: %s %s %c verified through word %u\n", pair->id, lab->recorded ? "Recorded" : "Hold",
           'A' + lab->side, word);
    if (lab->side && !lab->recorded && lab->index + 1 == lab->count) return false;
    lab->action = LAB_VERIFY;
    return true;
}
