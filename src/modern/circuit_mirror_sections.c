/* 80144a94: maintained native section-face mirror, preserving retail visit order. */
#include "circuit_ops.h"
#include <stdint.h>
#include <string.h>

_Static_assert(sizeof(TrackFace) == 24, "guest face stride");

void ship_circuit_mirror_sections(Circuit *circuit)
{
    for (int32_t i = 0; i < circuit->section_count; ++i) {
        Section *section = &circuit->sections[i];
        section->pos[0] = (int32_t)(0u - (uint32_t)section->pos[0]);
        const int32_t count = section->face_count;
        for (int32_t j = 0; j < count / 2; ++j) {
            TrackFace *a = &circuit->faces[section->face + j];
            TrackFace *b = &circuit->faces[section->face + count - 1 - j];
            TrackFace tmp;
            memcpy(&tmp, a, sizeof tmp);
            memcpy(a, b, sizeof tmp);
            memcpy(b, &tmp, sizeof tmp);
        }
        for (int32_t j = 0; j < count; ++j)
            circuit->faces[section->face + j].flags ^= 4;
    }
}
