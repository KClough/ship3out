#ifndef SHIP_MDEC_H
#define SHIP_MDEC_H
#include <stdint.h>

/* The retail MDEC codec behind libpress DecDCTin/out. M calls the core
 * directly for movie playback. */

/* One DecDCTinRaw: cmd is the MDEC command word, param the payload as
 * little-endian halfwords (words guest words = 2 * words halfwords). Uploads
 * the quant/scale tables (commands 2/3) or decodes macroblocks into the
 * output FIFO (command 1), resetting the FIFO per frame. */
void ship_mdec_in(uint32_t cmd, const uint16_t *param, uint32_t halfwords);

/* One DecDCToutRaw: copy the next `words` FIFO bytes as little-endian words
 * into dst (zero-filled past the FIFO end). */
void ship_mdec_out(uint32_t *dst, uint32_t words);

/* What runs after the pixels of an out land (the DMA-complete callback).
 * The caller defers it; the core only stores it. */
void ship_mdec_out_callback(uint32_t fn);
uint32_t ship_mdec_out_callback_get(void);

/* DecDCTBufSize. */
uint32_t ship_mdec_buf_size(const uint16_t *bs);

#endif
