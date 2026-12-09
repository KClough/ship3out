/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include <libgte.h>
#include "ship_abort.h"

void ship_model_light_pulse(VariableRecordList *list, int16_t phase)
{
    static const uint8_t sizes[9] = {0, 12, 24, 12, 24, 20, 28, 24, 36};
    const unsigned entries = (list->vertex_count + 2u) & ~1u;
    uint8_t *record = (uint8_t *)list->records;
    for (int32_t i = 0; i < list->count; ++i) {
        const uint8_t kind = record[0];
        if (kind == 4) {
            const uint8_t index = record[0x10];
            if (index >= entries)
                abort(); /* retail reads past the vertex table */
            const VariableRecordTableEntry *entry = &list->table[index];
            const int16_t value = index & 1 ? entry->component_2_or_clut : entry->component_1_or_tpage;
            int32_t brightness = (rsin(phase * 128 + (value >> 2)) >> 5) + 0x80;
            if (brightness >= 0x100)
                brightness = 0xff;
            record[0x14] = record[0x15] = record[0x16] = (uint8_t)brightness;
        }
        record += kind < 9 ? sizes[kind] : 0;
    }
}
