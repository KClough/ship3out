/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "variable_record_ops.h"

static void paint(uint8_t *colour, unsigned count, uint8_t red, uint8_t green, uint8_t blue)
{
    for (unsigned i = 0; i < count; ++i, colour += 4) {
        colour[0] = red;
        colour[1] = green;
        colour[2] = blue;
    }
}

void ship_object_recolour(VariableRecordList *list, const uint8_t rgb[3])
{
    uint8_t *record = (uint8_t *)list->records;
    const uint8_t red = rgb[0], green = rgb[1], blue = rgb[2];
    const uint8_t half_red = red >> 1, half_green = green >> 1, half_blue = blue >> 1;
    /* Unknown record types neither recolour nor advance, as in retail. */
    for (int32_t index = 0; index < list->count; ++index) {
        switch (record[0]) {
        case 1: case 3: paint(record + 8, 1, red, green, blue); record += 12; break;
        case 2: case 4: paint(record + 20, 1, half_red, half_green, half_blue); record += 24; break;
        case 5: paint(record + 8, 3, red, green, blue); record += 20; break;
        case 7: paint(record + 8, 4, red, green, blue); record += 24; break;
        case 6: paint(record + 16, 3, half_red, half_green, half_blue); record += 28; break;
        case 8: paint(record + 20, 4, half_red, half_green, half_blue); record += 36; break;
        }
    }
}
