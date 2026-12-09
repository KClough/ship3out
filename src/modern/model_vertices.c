/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_geometry_internal.h"
#include "ship_abort.h"
void ship_model_vertices(const VariableRecordList *list, uint8_t mask,
                          SVECTOR vertices[4], SVECTOR *center)
{
    static const uint8_t strides[9] = {0,12,24,12,24,20,28,24,36};
    static const uint8_t offsets[9] = {0,4,16,4,16,4,12,4,16};
    const uint8_t *record = (const uint8_t *)list->records;
    for (int32_t i = 0; i < list->count; ++i) {
        if (record[0] < 1 || record[0] > 8) abort();
        if (record[1] & mask) {
            unsigned count = record[0] == 3 || record[0] == 4 || record[0] == 7 || record[0] == 8 ? 4 : 3;
            const uint8_t *indices = record + offsets[record[0]];
            int32_t sum[3] = {0};
            for (unsigned j = 0; j < count; ++j) {
                ship_model_vertex(list, indices[j], &vertices[j]);
                sum[0] += vertices[j].vx; sum[1] += vertices[j].vy; sum[2] += vertices[j].vz;
            }
            center->vx = sum[0] / (int32_t)count;
            center->vy = sum[1] / (int32_t)count;
            center->vz = sum[2] / (int32_t)count;
            return;
        }
        record += strides[record[0]];
    }
}
