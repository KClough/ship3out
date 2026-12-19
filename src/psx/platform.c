#include "pal.h"
#include "card.h"
#include "cpu_profile.h"
#include "psx.h"
#include "pad_native.h"
#include <libapi.h>
#include <libetc.h>
#include <stdio.h>
#include <string.h>

/* Picolibc diagnostics go to the PSX development TTY. */
static int tty(char c, FILE *stream)
{
    /* Also retain the last diagnostics for debuggers without a TTY. */
    static volatile char log[1024];
    static unsigned next;
    log[next++ % sizeof log] = c;
    *(volatile uint8_t *)0x1f802080 = (uint8_t)c;
    return 0;
}

static FILE console = FDEV_SETUP_STREAM(tty, NULL, NULL, _FDEV_SETUP_WRITE);
FILE *const stdout = &console;
FILE *const stderr = &console;
ShipCpuProfile ship_cpu_profile;

_Noreturn void _exit(int code)
{
    for (;;) __asm__ volatile ("nop");
}

bool ship_psyz_interrupts_enabled(void)
{
    uint32_t status;
    __asm__ volatile ("mfc0 %0,$12\n\tnop" : "=r"(status) :: "memory");
    return (status & 1) != 0;
}

bool ship_psyz_card_present(unsigned port)
{
    /* Do not consume the async events owned by the frontend poller. */
    return port < 2 && game.host->frontend.cards.scanned[port] && game.host->frontend.cards.previous[port] != 2;
}

bool ship_psyz_pad_snapshot(unsigned port, uint8_t data[8])
{
    ship_frame_enter(&game.host->frame);
    memcpy(data, game.host->controller.ports[port], 8);
    ship_frame_leave(&game.host->frame);
    return !data[0];
}

bool ship_psyz_card_replace_named(const char *name, const char *previous, const void *data, size_t size)
{
    if (!size || size % 8192 || size > 15 * 8192) return false;
    int fd = psyz_open(name, FWRITE);
    if (fd < 0) {
        fd = psyz_open(name, FCREAT | (size / 8192 << 16));
        if (fd < 0) return false;
        psyz_close(fd);
        fd = psyz_open(name, FWRITE);
        if (fd < 0) return false;
    }
    const bool ok = psyz_write(fd, (char *)data, size) == (int)size;
    psyz_close(fd);
    if (!ok) return false;
    return !previous || !strcmp(previous, name) || erase((char *)previous);
}

bool ship_psyz_card_replace(const char *name, const void *data, size_t size)
{
    return ship_psyz_card_replace_named(name, NULL, data, size);
}
