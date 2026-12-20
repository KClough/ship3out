#include "psx.h"
#include "file_io.h"
#include "ship_abort.h"
#include <libetc.h>
#include <libspu.h>
#include <string.h>

/* These three entry points never nest. Each image was linked at the same
 * address. No CD access or decompression is needed after startup. */
extern uint8_t __cold_slot[], __pause_size[], __results_size[], __restart_size[];
extern void psx_flush_cache(void);
static const uint32_t sizes[] = {
    (uintptr_t)__pause_size, (uintptr_t)__results_size, (uintptr_t)__restart_size,
};
enum { PAUSE, RESULTS, RESTART };
static uint32_t bank[3];
static int current = -1;
static volatile bool complete;

static void dma_complete(void)
{
    complete = true;
}

/* This pressing supplies SpuWrite but no public SpuRead. The sound driver
 * waits for every transfer. Borrow DMA4 only between synchronous uploads,
 * without delivering our completion to the SDK's sample-upload event. */
static void activate(int image)
{
    if (current == image) return;
    volatile uint32_t *delay = (volatile uint32_t *)0x1f801014;
    volatile uint32_t *dma = (volatile uint32_t *)0x1f8010c0;
    volatile uint16_t *address = (volatile uint16_t *)0x1f801da6;
    volatile uint16_t *control = (volatile uint16_t *)0x1f801daa;
    const uint32_t saved_delay = *delay;
    const uint16_t saved_control = *control;
    void (*previous)(void) = DMACallback(4, dma_complete);
    complete = false;
    *address = bank[image] >> 3;
    while (*address != bank[image] >> 3) {}
    *control = saved_control | 0x30;
    while ((*control & 0x30) != 0x30) {}
    *delay = (saved_delay & 0xf0ffffff) | 0x22000000;
    dma[0] = (uintptr_t)__cold_slot & 0xffffff;
    dma[1] = ((sizes[image] / 64) << 16) | 16;
    dma[2] = 0x01000200;
    while (!complete) {}
    *control = saved_control;
    *delay = saved_delay;
    DMACallback(4, previous);
    psx_flush_cache();
    current = image;
}

void psx_cold_init(void)
{
    uint8_t *source = game.heaps->temp_heap + PSX_BOOT_CODE + PSX_BOOT_BANKS;
    const char *path = "\\COLD.BIN;1";
    const uint32_t bytes = sizes[PAUSE] + sizes[RESULTS] + sizes[RESTART];
    if (ship_file_size(&game.files, path) != bytes ||
        ship_read_file(&game.files, path, source) != bytes) abort();
    int32_t base = SpuMalloc(bytes);
    if (base < 0) abort();
    SpuSetTransferStartAddr(base);
    if (SpuWrite(source, bytes) != bytes || !SpuIsTransferCompleted(1)) abort();
    /* Verify each image before executing any of it. Leave restart hot. */
    for (int i = PAUSE; i <= RESTART; ++i) {
        bank[i] = base;
        activate(i);
        if (memcmp(__cold_slot, source, sizes[i])) abort();
        source += sizes[i];
        base += sizes[i];
    }
}

__attribute__((noinline, section(".handoff"))) void psx_pause(void)
{
    activate(PAUSE);
    ship_game_race_pause(&game);
}

__attribute__((noinline, section(".handoff"))) void psx_results(void)
{
    activate(RESULTS);
    ship_game_race_results(&game);
}

__attribute__((noinline, section(".handoff"))) void psx_restart(int32_t mode, int32_t clock)
{
    activate(RESTART);
    ship_game_race_restart(&game, mode, clock);
}
