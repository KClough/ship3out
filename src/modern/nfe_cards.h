/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_NFE_CARDS_H
#define SHIP_MODERN_NFE_CARDS_H
#include "card_block.h"
#include "frame.h"
#include <stdint.h>

typedef struct {
    uint32_t software[4], hardware[4]; /* 801d1bc0, 801d1bd8 */
    CardBlock slots[2][15];           /* 801d1d48 */
    int32_t previous[2], polls[2];    /* 801757dc/e0, 801757e4/e8 */
    uint8_t scanned[2], overflow[2];  /* 80175b84/85, 80175b86/87 */
    int16_t flags[2];                /* 80175b88/8a */
    int32_t ready[2];                /* 80175b8c/90 */
} ShipFrontendCards;

/* 800c2f50, including 800c0148, 800c19b0 and 800c17c8. Port is 0 or 1.
 * Directory-backed cards keep the frontend's fifteen-block layout. Invalid
 * file sizes or an overfull directory mark overflow and disable its flags. */
void ship_frontend_card_poll(ShipFrontendCards *, ShipFrame *, unsigned port, int32_t busy);
#endif
