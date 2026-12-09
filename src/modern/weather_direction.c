/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "weather_simulation.h"
#include "gte_state.h"
#include <libgte.h>
void ship_weather_direction(const Circuit *circuit, const Section *section,
                             VECTOR *out, int32_t *height, Gte *gte)
{
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1)) ++face;
    const TrackPoint *a = &circuit->points[face->point[0]];
    const TrackPoint *b = &circuit->points[face->point[3]];
    out->vx = (int32_t)((uint32_t)a->vx - (uint32_t)b->vx);
    out->vy = (int32_t)((uint32_t)a->vy - (uint32_t)b->vy);
    out->vz = (int32_t)((uint32_t)a->vz - (uint32_t)b->vz);
    Gte *previous = ship_psyz_gte_bind(gte);
    VectorNormal(out, out);
    ship_psyz_gte_bind(previous);
    *height = a->vy;
}
