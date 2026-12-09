/* Retail NFE page bank, 800d5b54. Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_NFE_PAGES_H
#define SHIP_MODERN_NFE_PAGES_H
#include "nfe_state.h"

enum { SHIP_FRONTEND_PAGES = 44 };
typedef struct {
    const char *const *messages;
    const char (*tracks)[64], (*vehicles)[64], (*teams)[64];
    const char *profile;
    uint32_t display_mode;
    uint16_t font_selection;
    uint8_t font_value;
} ShipFrontendPageText;

/* Writes only retail's initialized fields and strings, retaining all other
 * bytes. Classes are the three 32-byte rows at 80173950; medals the four
 * rows at 801739b0. All inputs and output owners must be disjoint. */
void ship_frontend_pages_fill(ShipFrontendMenuPage pages[SHIP_FRONTEND_PAGES],
                              char classes[3][32], char medals[4][32],
                              const ShipFrontendPageText *text);
#endif
