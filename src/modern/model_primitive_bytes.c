/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
int32_t ship_model_primitive_bytes(const VariableRecordList *list)
{
    static const uint8_t sizes[9] = {0, 12, 24, 12, 24, 20, 28, 24, 36};
    const uint8_t *record = (const uint8_t *)list->records;
    uint32_t total = 0;
    for (int32_t i = 0; i < list->count; ++i) {
        const unsigned size = record[0] < 9 ? sizes[record[0]] : 0;
        total += size;
        record += size;
    }
    return (int32_t)total;
}
