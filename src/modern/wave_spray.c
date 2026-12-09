/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "track_wave.h"

/* One spark along an edge: direction from the flagged face's edge, position
 * a tenth-step along the same edge of `edge_face` (the flagged face or the
 * next one), all in retail's wrapping 32-bit arithmetic. */
static void spark(ShipEventStorage *events, uint32_t *random, const TrackPoint *points,
                  const TrackFace *face, const TrackFace *edge_face, unsigned base,
                  unsigned toward, int16_t fraction, const VECTOR *velocity)
{
    const TrackPoint *a = &points[face->point[base]], *b = &points[face->point[toward]];
    const VECTOR direction = {
        (int32_t)((uint32_t)a->vx - (uint32_t)b->vx) >> 7,
        (int32_t)((uint32_t)a->vy - (uint32_t)b->vy + 2u) >> 7,
        (int32_t)((uint32_t)a->vz - (uint32_t)b->vz) >> 7, 0};
    const TrackPoint *from = &points[edge_face->point[base]];
    const TrackPoint *to = &points[edge_face->point[toward]];
    const int32_t from_axes[3] = {from->vx, from->vy, from->vz};
    const int32_t to_axes[3] = {to->vx, to->vy, to->vz};
    int32_t position[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        const int32_t step = (int32_t)((uint32_t)fraction *
                                       ((uint32_t)to_axes[axis] - (uint32_t)from_axes[axis]));
        position[axis] = (int32_t)((uint32_t)from_axes[axis] + (uint32_t)(step / 10));
    }
    const VECTOR at = {position[0], position[1], position[2], 0};
    const uint32_t red = (uint32_t)(ship_effect_random(random) & 0x40) + 0x40;
    const uint32_t green = (uint32_t)ship_effect_random(random) & 8;
    const uint32_t blue = (uint32_t)ship_effect_random(random) & 8;
    const uint8_t size = (uint8_t)((ship_effect_random(random) & 3) + 4);
    ship_effect_event_spawn(events, 2, &at, velocity, &direction, red | green << 8 | blue << 16,
                            0x400, size);
}

void ship_wave_spray(ShipEventStorage *events, uint32_t *random, const Circuit *circuit,
                     const Section *section, bool ahead)
{
    if (!section) {
        return;
    }
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1))
        ++face;
    for (int32_t i = 0; i < 4; ++i) {
        const int32_t vx = (ship_effect_random(random) & 4) - 2;
        const int32_t vz = (ship_effect_random(random) & 4) - 2;
        const VECTOR velocity = {vx, 12, vz, 0};
        int16_t fraction = (int16_t)(2 * i + (ship_effect_random(random) & 8) - 4);
        spark(events, random, circuit->points, face, face, ahead ? 2 : 3, ahead ? 1 : 0,
              fraction, &velocity);
        fraction = (int16_t)(2 * i + (ship_effect_random(random) & 8) - 4);
        spark(events, random, circuit->points, face, face + 1, ahead ? 1 : 0, ahead ? 2 : 3,
              fraction, &velocity);
    }
}
