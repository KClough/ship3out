/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
const Section *ship_effect_near_section(const Section *section, VECTOR position)
{
    TrackVector delta;
    const Section *best;
    const Section *branch = NULL;
    const Section *start;
    const Section *forward_invalid;
    const Section *back_invalid;
    s32 found = 0;
    s32 i;
    s32 distance;
    s32 current;
    u8 flags;
    s32 first_x;
    s32 cached_x;

    start = section;
    first_x = position.vx;
    flags = section->flags;
    delta.vx = first_x - section->pos[0];
    delta.vy = position.vy - section->pos[1];
    delta.vz = position.vz - section->pos[2];
    distance = delta.vx * delta.vx + delta.vy * delta.vy + delta.vz * delta.vz;
    best = section;
    if (best->branch != NULL) {
        branch = best->branch;
        found = 1;
    }
    back_invalid = NULL;
    /* Separate the initial X value from the backward-loop cache. */
    cached_x = first_x;
    for (i = 2; i >= 0; i--) {
        section = section->prev;
        if (section->branch != back_invalid) {
            branch = section->branch;
            found = 1;
        }
        delta.vx = cached_x - section->pos[0];
        delta.vy = position.vy - section->pos[1];
        delta.vz = position.vz - section->pos[2];
        current = delta.vx * delta.vx + delta.vy * delta.vy + delta.vz * delta.vz;
        if (current < distance) {
            distance = current;
            best = section;
        }
    }
    section = start;
    forward_invalid = NULL;
    for (i = 5; i >= 0; i--) {
        section = section->next;
        if (section->branch != forward_invalid) {
            branch = section->branch;
            found = 1;
        }
        delta.vx = position.vx - section->pos[0];
        delta.vy = position.vy - section->pos[1];
        delta.vz = position.vz - section->pos[2];
        current = delta.vx * delta.vx + delta.vy * delta.vy + delta.vz * delta.vz;
        if (current < distance) {
            distance = current;
            best = section;
        }
    }
    if (found == 1) {
        if (!(branch->flags & 8)) {
            section = branch;
            i = 5;
            if (flags & 16) {
                section = section->next;
                goto branch_count;
            }
        } else {
            section = branch;
        branch_count:
            i = 5;
        }
        do {
            delta.vx = position.vx - section->pos[0];
            delta.vy = position.vy - section->pos[1];
            delta.vz = position.vz - section->pos[2];
            current = delta.vx * delta.vx + delta.vy * delta.vy + delta.vz * delta.vz;
            if (current < distance) {
                distance = current;
                best = section;
            }
            if (branch->flags & 4)
                section = section->prev;
            else
                section = section->next;
            i--;
        } while (i >= 0);
    }
    return best;
}
