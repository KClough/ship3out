/* The sound processor: twenty-four ADPCM voices, reverb and the mixer.
 * There is no DMA channel; SpuWrite is served natively in hal.c, and the
 * SPU interrupt flag is kept but never raised (the game does not use it). */
#ifndef WIPE_SPU_H
#define WIPE_SPU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SPU_RATE      44100
#ifdef __cplusplus
extern "C" {
#endif

/* The 0x1F801C00..0x1F801E00 register window, halfword by halfword. */
uint16_t spu_read_reg(uint32_t phys);
void     spu_write_reg(uint32_t phys, uint16_t value);

/* Observers of every register and transfer write, called with the caller's
 * arguments before the write is applied, valid or not. G's semantic capture
 * installs them; the machine and the window leave them null. This is how a
 * host that has no linker wrapping (macOS ld) sees the same write stream. */
typedef void (*SpuWriteRegHook)(uint32_t phys, uint16_t value);
typedef void (*SpuWriteRamHook)(uint32_t addr, const uint8_t *data, uint32_t size);
extern SpuWriteRegHook spu_write_reg_hook;
extern SpuWriteRamHook spu_write_ram_hook;

/* Sound RAM, by byte address in the SPU's own 512K space. */
void     spu_write_ram(uint32_t addr, const uint8_t *data, uint32_t size);
void     spu_read_ram(uint32_t addr, uint8_t *data, uint32_t size);
/* The transfer address (0x1F801DA6 * 8); a completed transfer advances it. */
uint32_t spu_transfer_addr(void);
void     spu_transfer_done(uint32_t bytes);

/* Mix `frames` stereo frames into the output ring. */
void     spu_run(unsigned frames);
/* G-only caller: CD-ROM-matrix-attenuated 44.1 kHz stereo input. NULL is
 * silent input, exactly spu_run. CD capture precedes input volume; CD enable,
 * reverb routing and master gain use the same live DSP/register state. */
void     spu_run_cd(const int16_t *cd, unsigned frames);
/* Host playback policy, retained across device resets/state loads. Mute CD
 * mixing/reverb input, not voices, CD decoding or raw CD capture. */
void     spu_set_cd_muted(bool muted);
/* Drain up to `frames` stereo frames at SPU_RATE. */
size_t   spu_take(int16_t *out, size_t frames);
size_t   spu_queued(void);

void     spu_reset(void);

/* The whole SPU but its output ring, as spu_state_size() bytes; loading
 * empties the ring. */
size_t   spu_state_size(void);
void     spu_state_save(uint8_t *out);
void     spu_state_load(const uint8_t *in);

#ifdef __cplusplus
}
#endif

#endif /* WIPE_SPU_H */
