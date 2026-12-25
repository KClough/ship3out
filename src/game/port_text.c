#include "frontend_language.h"
#include "port_labels.inc"

const char *ship_port_text(unsigned selector, ShipPortText key)
{
    if (selector >= SHIP_LANGUAGE_LIMIT) selector = SHIP_LANGUAGE_EN;
    unsigned row = ship_frontend_language_row(selector);
#ifdef SHIP_PSX
    if (row < SHIP_RETAIL_LANGUAGE_ROWS) {
        if (key == PORT_LANGUAGE) return retail_language[row];
        row = 0;
    } else {
        row -= SHIP_RETAIL_LANGUAGE_ROWS - 1;
    }
#endif
    return labels[row][key];
}
