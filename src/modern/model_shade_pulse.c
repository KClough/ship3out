/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include <libgte.h>

void ship_model_shade_pulse(VariableRecordList *list, int16_t phase, uint8_t mode)
{
    static const uint8_t sizes[9] = {0, 12, 24, 12, 24, 20, 28, 24, 36};
    int32_t shade = (rsin(phase * 0x8c) >> 5) + 0x80;
    if (shade >= 0x100)
        shade = 0xff;
    uint8_t *record = (uint8_t *)list->records;
    for (int32_t i = 0; i < list->count; ++i) {
        record[1] = mode ? 5 : 1;
        const uint8_t kind = record[0];
        const unsigned vertices = kind == 1 || kind == 3 ? 1 : kind == 5 ? 3 : kind == 7 ? 4 : 0;
        for (unsigned v = 0; v < vertices; ++v) {
            record[8 + v * 4] = (uint8_t)shade;
            record[9 + v * 4] = record[10 + v * 4] = (uint8_t)(0x40 + v);
        }
        record += kind < 9 ? sizes[kind] : 0;
    }
}

static struct { const void *records; int16_t phase; } pulse_notes[8];
static unsigned pulse_oldest;

void ship_model_shade_pulse_note(const VariableRecordList *list, int16_t next_phase)
{
    unsigned at = 0;
    while (at < 8 && pulse_notes[at].records != (const void *)list->records) ++at;
    if (at == 8) at = pulse_oldest++ % 8;
    pulse_notes[at].records = list->records;
    pulse_notes[at].phase = next_phase;
}

bool ship_model_shade_pulse_next(const VariableRecordList *list, int16_t *next_phase)
{
    for (unsigned at = 0; at < 8; ++at)
        if (pulse_notes[at].records == (const void *)list->records) {
            *next_phase = pulse_notes[at].phase;
            return true;
        }
    return false;
}
