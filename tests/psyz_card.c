/* Native memory cards: empty slots time out;
 * a directory-backed slot completes requests and keeps card files. */
#define _DEFAULT_SOURCE
#include "wipe/card_image.h"
#include "card.h"
#include <kernel.h>
#include <libapi.h>
#include <romio.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static long events[2][2]; /* [software, hardware][IOE, TIMOUT] */

static unsigned fired(void)
{
    unsigned mask = 0;
    for (unsigned bank = 0; bank < 2; ++bank)
        for (unsigned spec = 0; spec < 2; ++spec)
            if (TestEvent(events[bank][spec]) == 1) mask |= 1u << (bank * 2 + spec);
    return mask;
}
enum { SW_IOE = 1, SW_TIMOUT = 2, HW_IOE = 4, HW_TIMOUT = 8 };

int main(void)
{
    for (unsigned bank = 0; bank < 2; ++bank)
        for (unsigned spec = 0; spec < 2; ++spec) {
            events[bank][spec] = OpenEvent(bank ? HwCARD : SwCARD, spec ? EvSpTIMOUT : EvSpIOE, 0x2000, NULL);
            EnableEvent(events[bank][spec]);
        }

    /* Both slots start empty. */
    for (long chan = 0; chan <= 0x10; chan += 0x10) {
        assert(_card_info(chan) == 1 && fired() == (SW_TIMOUT | HW_TIMOUT));
        assert(_card_load(chan) == 1 && fired() == (SW_TIMOUT | HW_TIMOUT));
        assert(_card_read(chan, 0, NULL) == 0 && fired() == (SW_TIMOUT | HW_TIMOUT));
        assert(_card_clear(chan) == 0 && fired() == (SW_TIMOUT | HW_TIMOUT));
    }
    struct DIRENTRY entry;
    assert(!firstfile("bu00:*", &entry) && psyz_open("bu00:FILE", FREAD) < 0 && !format("bu00:"));

    char directory[] = "/tmp/psyz-card-XXXXXX";
    assert(mkdtemp(directory));
    assert(ship_psyz_card_insert(0, directory));
    assert(_card_info(0) == 1 && fired() == (SW_IOE | HW_IOE));
    assert(_card_clear(0) == 1 && fired() == (SW_IOE | HW_IOE));
    assert(_card_info(1) == 1 && fired() == (SW_TIMOUT | HW_TIMOUT)); /* multitap */
    assert(_card_info(0x10) == 1 && fired() == (SW_TIMOUT | HW_TIMOUT));

    /* Files: creation reserves whole blocks; asynchronous I/O completes on SwCARD. */
    int fd = psyz_open("bu00:BESLES-02845W3B", FCREAT | 2 << 16);
    assert(fd >= 0 && psyz_close(fd) == fd);
    fd = psyz_open("bu00:BESLES-02845W3A", FCREAT | 1 << 16);
    assert(fd >= 0 && psyz_close(fd) == fd);
    char data[128], back[128] = {0};
    for (unsigned i = 0; i < sizeof data; ++i) data[i] = (char)(i * 7 + 1);
    fd = psyz_open("bu00:BESLES-02845W3A", FWRITE | FASYNC);
    assert(fd >= 0 && psyz_write(fd, data, sizeof data) == sizeof data && fired() == SW_IOE);
    assert(psyz_close(fd) == fd);
    fd = psyz_open("bu00:BESLES-02845W3A", FREAD);
    assert(fd >= 0 && psyz_read(fd, back, sizeof back) == sizeof back && fired() == 0);
    assert(!memcmp(data, back, sizeof data) && psyz_close(fd) == fd);
    assert(psyz_open("bu00:MISSING", FREAD) < 0 && psyz_open("bu10:BESLES-02845W3A", FREAD) < 0);
    assert(psyz_open("bu00:TOO-LONG-BYTE-NAME-XYZ", FCREAT | 1 << 16) < 0);

    assert(firstfile("bu00:BESLES-0284?W3*", &entry) && !strcmp(entry.name, "BESLES-02845W3A") &&
           entry.size == 8192);
    assert(nextfile(&entry) && !strcmp(entry.name, "BESLES-02845W3B") && entry.size == 2 * 8192);
    assert(!nextfile(&entry));
    assert(firstfile("bu00:BESLES-02845W3B", &entry) && !nextfile(&entry));
    assert(!firstfile("bu00:OTHER*", &entry) && !firstfile("bu10:*", &entry));

    assert(erase("bu00:BESLES-02845W3B") == 1 && erase("bu00:BESLES-02845W3B") == 0);
    assert(format("bu00:") == 1 && !firstfile("bu00:*", &entry) && !format("bu10:"));
    assert(ship_psyz_card_insert(0, NULL));
    assert(_card_info(0) == 1 && fired() == (SW_TIMOUT | HW_TIMOUT));

    /* A transferred image may have fragmented saves and full-width names. */
    char path[128];
    snprintf(path, sizeof path, "%s/card.mcd", directory);
    uint8_t image[MC_SIZE], trial[2 * MC_BLOCK], restored[sizeof trial];
    memset(trial, 0x59, MC_BLOCK);
    memset(trial + MC_BLOCK, 0xb2, MC_BLOCK);
    mc_format(image);
    assert(mc_put(image, "FIRST", NULL, MC_BLOCK) && mc_put(image, "KEEP", data, sizeof data));
    assert(mc_remove(image, "FIRST"));
    assert(mc_put(image, "BESCES-0284508820000", trial, sizeof trial) && mc_save(path, image));
    assert(mc_put(image, "OTHER", NULL, 12 * MC_BLOCK) && mc_save(path, image));
    assert(ship_psyz_card_insert(1, path));
    fd = psyz_open("bu10:BESCES-0284508820000", FREAD);
    assert(fd >= 0 && psyz_read(fd, restored, sizeof restored) == sizeof restored && psyz_close(fd) == fd);
    assert(!memcmp(trial, restored, sizeof trial));
    fd = psyz_open("bu10:KEEP", FWRITE);
    assert(fd >= 0 && psyz_write(fd, "A", 1) == 1 && psyz_close(fd) == fd);
    assert(ship_psyz_card_replace_named("bu10:BESCES-0284508821000", "bu10:BESCES-0284508820000", trial, sizeof trial));
    assert(erase("bu10:BESCES-0284508821000") == 1 && ship_psyz_card_insert(1, NULL));
    CardImageFile keep;
    assert(mc_read(path, image) && !mc_find(image, "BESCES-0284508820000", &keep) &&
           mc_find(image, "KEEP", &keep) && image[keep.blocks[0] * MC_BLOCK] == 'A');
    assert(unlink(path) == 0);
    assert(rmdir(directory) == 0);
    puts("card: empty slots, legacy files, and transferable raw images");
    return 0;
}
