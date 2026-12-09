/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"
#include "gte_math.h"
#include "ship_abort.h"

void ship_effect_face_basis(Gte *g, int16_t matrix[9], const TrackPoint *points,
                            const TrackFace *face)
{
    const TrackPoint *one = &points[face->point[1]], *two = &points[face->point[2]],
                     *three = &points[face->point[3]];
    int32_t delta[3] = {(uint32_t)two->vx - (uint32_t)one->vx, (uint32_t)two->vy - (uint32_t)one->vy,
                        (uint32_t)two->vz - (uint32_t)one->vz};
    for (unsigned a = 0; a < 3; ++a)
        gte_write_data(g, 9 + a, delta[a]);
    gte_execute(g, 0x4aa00428);
    int32_t length =
        ship_square_root0(g, gte_read_data(g, 25) + gte_read_data(g, 26) + gte_read_data(g, 27));
    if (!length)
        abort();
    for (unsigned a = 0; a < 3; ++a)
        matrix[a * 3] = (int32_t)((uint32_t)delta[a] << 12) / length;
    VECTOR edge, origin = {two->vx, two->vy, two->vz, 0}, second = {one->vx, one->vy, one->vz, 0},
                 first = {three->vx, three->vy, three->vz, 0};
    ship_effect_normal(g, &edge, &first, &origin, &second);
    length = ship_square_root0(g, (uint32_t)edge.vx * (uint32_t)edge.vx +
                                      (uint32_t)edge.vy * (uint32_t)edge.vy +
                                      (uint32_t)edge.vz * (uint32_t)edge.vz);
    if (!length)
        abort();
    matrix[1] = (int32_t)((uint32_t)edge.vx << 12) / length;
    matrix[4] = (int32_t)((uint32_t)edge.vy << 12) / length;
    matrix[7] = (int32_t)((uint32_t)edge.vz << 12) / length;
    VECTOR offset = {(uint32_t)origin.vx + (uint32_t)edge.vx,
                     (uint32_t)origin.vy + (uint32_t)edge.vy,
                     (uint32_t)origin.vz + (uint32_t)edge.vz, 0};
    ship_effect_normal(g, &edge, &offset, &origin, &second);
    length = ship_square_root0(g, (uint32_t)edge.vx * (uint32_t)edge.vx +
                                      (uint32_t)edge.vy * (uint32_t)edge.vy +
                                      (uint32_t)edge.vz * (uint32_t)edge.vz);
    if (!length)
        abort();
    matrix[2] = (int32_t)((uint32_t)edge.vx << 12) / length;
    matrix[5] = (int32_t)((uint32_t)edge.vy << 12) / length;
    matrix[8] = (int32_t)((uint32_t)edge.vz << 12) / length;
}
