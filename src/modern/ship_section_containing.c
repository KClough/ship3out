/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "ship_section_internal.h"
#include "track_geometry.h"
#include "effects.h"
#include <stdbool.h>
void ship_section_containing(Ship *ship, const Circuit *circuit, Gte *gte)
{
    Section *section = ship->section->prev->prev;
    Section *branch = section->branch;
    uint8_t flags = section->flags;
    /* Insertion shifts spare slots before four candidates exist. Define those
     * private pointer values; six measurements fill all four observable slots. */
    Section *candidates[4] = {section};
    int32_t distances[4] = {ship_section_distance(ship, section, gte), INT32_MAX, INT32_MAX, INT32_MAX};
    for (unsigned i = 0; i < 5; ++i) {
        section = section->next;
        if (section->branch) branch = section->branch;
        ship_section_insert(candidates, distances, section, ship_section_distance(ship, section, gte));
    }
    if (branch) {
        section = branch;
        if (!(branch->flags & 8) && (flags & 16)) section = section->next;
        for (unsigned i = 0; i < 5; ++i) {
            ship_section_insert(candidates, distances, section, ship_section_distance(ship, section, gte));
            section = branch->flags & 4 ? section->prev : section->next;
        }
    }
    if (!(candidates[0]->flags & 2)) {
        for (unsigned i = 0; i < 4; ++i) {
            const TrackFace *face = &circuit->faces[candidates[i]->face];
            while (!(face->flags & 1)) ++face;
            const TrackPoint *point = &circuit->points[face->point[0]];
            VECTOR origin = {point->vx, point->vy, point->vz, 0};
            int32_t height = ship_effect_plane_distance(gte, origin, ship->pos, face->normal);
            const bool contains = ship_face_contains(circuit, face, ship->pos, height, 2, gte);
            if (contains) {
                candidates[0] = candidates[i]; distances[0] = distances[i];
                break;
            }
        }
    }
    ship_section_commit(ship, candidates[0], distances[0]);
}
