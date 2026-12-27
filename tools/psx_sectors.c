/* Convert mkisofs output to the data track of a single-file PSX BIN. */
#include <libchdr/cdrom.h>
#include <stdio.h>
#include <string.h>

static unsigned bcd(unsigned n)
{
    return (n / 10) * 16 + n % 10;
}

int main(void)
{
    uint32_t edc[256];
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t v = i;
        for (unsigned bit = 0; bit < 8; ++bit)
            v = (v >> 1) ^ ((v & 1) ? 0xd8018001u : 0);
        edc[i] = v;
    }

    /* Sync, absolute MSF, mode, then two identical XA data subheaders. */
    uint8_t sector[2352] = {[15] = 2, [18] = 8, [22] = 8};
    memset(sector + 1, 0xff, 10);
    for (unsigned frame = 150; ; ++frame) {
        size_t n = fread(sector + 24, 1, 2048, stdin);
        if (!n && feof(stdin) && !ferror(stdin)) break;
        if (n != 2048) {
            fprintf(stderr, "Cannot read ISO sector %u\n", frame - 150);
            return 1;
        }
        sector[12] = bcd(frame / 4500);
        sector[13] = bcd(frame / 75 % 60);
        sector[14] = bcd(frame % 75);
        uint32_t crc = 0;
        for (unsigned i = 16; i < 2072; ++i)
            crc = (crc >> 8) ^ edc[(crc ^ sector[i]) & 255];
        for (unsigned i = 0; i < 4; ++i) sector[2072 + i] = crc >> (8 * i);
        ecc_generate(sector);
        if (fwrite(sector, 1, sizeof sector, stdout) != sizeof sector) return 1;
    }
    return fflush(stdout) != 0;
}
