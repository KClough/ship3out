/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_CIRCUIT_OPS_H
#define SHIP_MODERN_CIRCUIT_OPS_H
#include "track.h"
/* 80144e14: section+1, or sections[0] when that passes the last section
 * (always for section_count <= 0). section must index circuit->sections and
 * |section_count| <= 2^24: retail compares 32-bit guest addresses, which wrap
 * beyond that. */
Section *ship_section_next(const Circuit *circuit, Section *section);
/* 80144e4c: negates every point's vx, wrapped; nothing for count <= 0. */
void ship_circuit_mirror_points(Circuit *circuit);
/* 80144e88: per face, wrapped halfword negation of normal.vx and reversed
 * point order (0<->3, 1<->2); nothing for count <= 0. */
void ship_circuit_mirror_faces(Circuit *circuit);
/* 80144a94: negate section x, reverse its faces, then toggle each face bit 2. */
void ship_circuit_mirror_sections(Circuit *circuit);
/* 8015bcf4: clears every section's unknown_3f. */
void ship_circuit_clear_marks(Circuit *circuit);
/* 8014f704 / 8014f814: with a non-NULL section whose mark unknown_3f is
 * below 8 (raise) or positive (lower), the first face at or after
 * section->face with flag bit 1 is found (one must exist). Its point 0 moves
 * 200 then 50 up (-vy) or down, its point 3 and the next face's point 0 by
 * 200, wrapped and in that order, and the mark steps by one. */
void ship_section_raise(Circuit *circuit, Section *section);
void ship_section_lower(Circuit *circuit, Section *section);
/* 8014f920: with a non-NULL section whose signed mark unknown_3f is positive,
 * the flagged face is found once as above; then, until the mark reaches zero,
 * its point 0 moves 200 then 50 down (+vy), its point 3 and the next face's
 * point 0 by 200, wrapped and in that order, and the mark steps down. */
void ship_section_flatten(Circuit *circuit, Section *section);
#endif
