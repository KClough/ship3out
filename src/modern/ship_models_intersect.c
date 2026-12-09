/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "model_geometry.h"
#include "collision_vectors.h"
#include "track_geometry.h"
#include "effects.h"
#include "gte_state.h"
#include <libgte.h>
#include "ship_abort.h"

int32_t ship_models_intersect(int32_t first, int32_t second, const Ship *ships,
                             ObjectHeader *const *models, Gte *gte)
{
    const Ship *ship1 = &ships[first], *ship2 = &ships[second];
    ObjectHeader *object1 = models[ship1->grid_slot];
    ObjectHeader *object2 = models[ship2->grid_slot];
    TransformObject *transforms[2] = {object1->transform, object2->transform};
    const Ship *actors[2] = {ship1, ship2};
    for (unsigned i = 0; i < 2; ++i) {
        TransformObject *transform = transforms[i];
        transform->local_tx = actors[i]->pos.vx;
        transform->local_ty = actors[i]->pos.vy;
        transform->local_tz = actors[i]->pos.vz;
        /* The native owners share the matrix/translation/dirty prefix only;
         * neither helper accesses the pointer-bearing suffix. */
        ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform,
            actors[i]->angle[0], actors[i]->angle[1], actors[i]->angle[2]);
    }
    Gte *previous = ship_psyz_gte_bind(gte);
    SetTransMatrix((MATRIX *)object2->transform);
    SetRotMatrix((MATRIX *)object2->transform);
    VECTOR points[4] = {{0}}, edges[6] = {{0}};
    for (unsigned i = 0; i < 4; ++i) {
        ship_model_vertex_transform(&points[i], &object2->list, (int32_t)i, gte);
    }
    static const unsigned endpoints[6][2] = {{0,2},{1,2},{3,2},{0,1},{1,3},{0,3}};
    for (unsigned i = 0; i < 6; ++i) {
        ship_vector_delta(points[endpoints[i][0]], points[endpoints[i][1]], &edges[i]);
    }
    const uint8_t *record = (const uint8_t *)object2->list.records;
    int32_t count = object2->list.count;
    SetTransMatrix((MATRIX *)object1->transform);
    SetRotMatrix((MATRIX *)object1->transform);
    for (int32_t i = 0; i < count; ++i) {
        const uint8_t *indices;
        switch (record[0]) {
        case 1: indices = record + 4; record += 12; break;
        case 5: indices = record + 4; record += 20; break;
        case 2: indices = record + 16; record += 24; break;
        case 6: indices = record + 12; record += 28; break;
        default: abort(); /* Retail invalid-kind path never returns. */
        }
        VECTOR a = {0}, b = {0}, c = {0}, ab = {0}, ac = {0}, normal = {0};
        /* Retail deliberately takes primitive bytes/count from object2 but
         * transforms the indexed vertices of object1. */
        ship_model_vertex_transform(&a, &object1->list, indices[0], gte);
        ship_model_vertex_transform(&b, &object1->list, indices[1], gte);
        ship_model_vertex_transform(&c, &object1->list, indices[2], gte);
        ship_vector_delta(a, b, &ab);
        ship_vector_delta(a, c, &ac);
        ship_vector_cross(&normal, ab, ac);
        static const unsigned origins[6] = {1,0,3,0,0,1};
        static const unsigned directions[6] = {1,0,2,3,5,4};
        for (unsigned edge = 0; edge < 6; ++edge) {
            VECTOR origin = {0}, direction = {0}, delta = {0};
            ship_vector_copy(&origin, points[origins[edge]]);
            ship_vector_copy(&direction, edges[directions[edge]]);
            ship_vector_delta(origin, a, &delta);
            int32_t numerator = (int32_t)((uint32_t)ship_vector_dot(delta, normal) << 12);
            int32_t denominator = ship_vector_dot(direction, normal);
            if (denominator == 0) {
                continue;
            }
            if (numerator == INT32_MIN && denominator == -1)
                abort(); /* Retail signed-division overflow trap. */
            int32_t t = numerator / denominator;
            VECTOR point = {
                (int32_t)((uint32_t)origin.vx + (uint32_t)((int32_t)((uint32_t)t * (uint32_t)direction.vx) >> 12)),
                (int32_t)((uint32_t)origin.vy + (uint32_t)((int32_t)((uint32_t)t * (uint32_t)direction.vy) >> 12)),
                (int32_t)((uint32_t)origin.vz + (uint32_t)((int32_t)((uint32_t)t * (uint32_t)direction.vz) >> 12)), 0};
            if ((uint32_t)t <= 4096u) {
                VECTOR da = {0}, db = {0}, dc = {0};
                ship_vector_delta(a, point, &da);
                ship_vector_delta(b, point, &db);
                ship_vector_delta(c, point, &dc);
                const int32_t angle = ship_triangle_angle(da, db, dc, gte);
                if (angle >= 30000) {
                    ship_psyz_gte_bind(previous);
                    return 1;
                }
            }
        }
    }
    ship_psyz_gte_bind(previous);
    return 0;
}
