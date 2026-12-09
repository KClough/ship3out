/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "model_geometry_internal.h"
void ship_model_pair_bounds(const ObjectHeader *object, SVECTOR out[2])
{
    int16_t bounds[2][3] = {{-125, 0, 0}, {125, 0, 0}};
    const unsigned count = (object->list.vertex_count + 2u) & ~1u;
    for (unsigned i = 0; i < count; ++i) {
        SVECTOR p;
        ship_model_vertex(&object->list, (int32_t)i, &p);
        if (p.vx <= bounds[0][0] && p.vy >= bounds[0][1] && p.vz <= bounds[0][2]) {
            bounds[0][0] = p.vx; bounds[0][1] = p.vy; bounds[0][2] = p.vz;
        }
        if (p.vx >= bounds[1][0] && p.vy >= bounds[1][1] && p.vz <= bounds[1][2]) {
            bounds[1][0] = p.vx; bounds[1][1] = p.vy; bounds[1][2] = p.vz;
        }
    }
    for (unsigned i = 0; i < 2; ++i) {
        out[i].vx = bounds[i][0]; out[i].vy = bounds[i][1]; out[i].vz = bounds[i][2];
    }
}
