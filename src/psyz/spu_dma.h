#ifndef SHIP_PSYZ_SPU_DMA_H
#define SHIP_PSYZ_SPU_DMA_H
#include <stdint.h>

/* Selected _spu_t bodies: address (31 ticks), mode (34), write (85), with
 * immediate register acknowledgements. Callers own their call pairs.
 * Addresses are SPU RAM byte offsets, never native pointers. Source must be
 * readable through ceil(size/64)*64 bytes. DMA4 owns its additional handler
 * work; these operations do not replace completion or callback ownership. */
void ship_psyz_spu_dma_address(uint32_t address);
void ship_psyz_spu_dma_mode(void);
void ship_psyz_spu_dma_write(const uint8_t *source, uint32_t size);

#endif
