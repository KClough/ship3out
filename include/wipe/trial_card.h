#ifndef WIPE_TRIAL_CARD_H
#define WIPE_TRIAL_CARD_H

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define SHIP_TRIAL_CARD_PREFIX "BESCES-02845"

static inline void ship_trial_card_name(char name[21], unsigned track, unsigned speed, unsigned ship, unsigned clock)
{
    snprintf(name, 21, SHIP_TRIAL_CARD_PREFIX "%05u%03x", clock, (track - 1) | (speed << 6) | (ship << 8));
}

static inline void ship_trial_card_time(uint8_t title[256], unsigned clock)
{
    char time[24];
    snprintf(time, sizeof time, "%u:%02u.%02u", clock / 6000, clock / 100 % 60, clock % 100);
    /* Retail's fixed-length prefix, class, track and team take 26 glyphs. */
    for (unsigned i = 0; time[i] && 56 + 2 * i < 0x60; ++i) {
        const unsigned digit = (unsigned)(time[i] - '0');
        title[56 + 2 * i] = digit < 10 ? 0x82 : 0x81;
        title[57 + 2 * i] = digit < 10 ? 0x4f + digit : 0x40;
    }
}

static inline unsigned ship_trial_card_read_bits(const uint8_t *stream, unsigned *cursor, unsigned count)
{
    unsigned value = 0;
    for (unsigned i = 0; i < count; ++i, ++*cursor)
        value |= (unsigned)((stream[*cursor / 8] >> (*cursor % 8)) & 1) << i;
    return value;
}

/* Early native saves kept the DualShock mode even for pure digital driving.
 * Retail forces both analog axes in that mode, masking the recorded D-pad. */
static inline bool ship_trial_card_recover_digital(uint8_t image[16384])
{
    enum { BITS = 0x1ec, LIMIT = 0x3000 * 8 };
    if (image[0x110] != 3 || image[0x142] != 3 || memcmp(image + 0x164, (uint8_t[8]){0}, 8))
        return false; /* single mode-3 stream, with no mode change */
    const unsigned end = image[0x10c] | image[0x10d] << 8 | image[0x10e] << 16 | (unsigned)image[0x10f] << 24;
    if (!end || end > LIMIT) return false;
    for (unsigned pass = 0, written = 0; pass < 2; ++pass) {
        unsigned pos = 0;
        unsigned axes[2] = {image[0x117], image[0x116]};
        while (pos < end) {
            const unsigned start = pos;
            const bool changed = ship_trial_card_read_bits(image + BITS, &pos, 1);
            if (changed && end - pos < 16) return false;
            pos += changed ? 16 : 0;
            const unsigned buttons = pos - start;
            for (unsigned axis = 0; axis < 2; ++axis) {
                if (pos >= end) return false;
                if (ship_trial_card_read_bits(image + BITS, &pos, 1)) {
                    if (end - pos < 8) return false;
                    axes[axis] = ship_trial_card_read_bits(image + BITS, &pos, 8);
                }
                if (axes[axis] != 128) return false;
            }
            if (pass) for (unsigned i = start; i < start + buttons; ++i, ++written) {
                const unsigned value = (image[BITS + i / 8] >> (i % 8)) & 1;
                const unsigned shift = written % 8;
                uint8_t *byte = &image[BITS + written / 8];
                *byte = (*byte & ~(1u << shift)) | (value << shift);
            }
        }
        if (pass) {
            if (written % 8) image[BITS + written / 8] &= (1u << (written % 8)) - 1;
            memset(image + BITS + (written + 7) / 8, 0, 0x3000 - (written + 7) / 8);
            for (unsigned i = 0; i < 4; ++i)
                image[0x108 + i] = image[0x10c + i] = written >> (8 * i);
            image[0x110] = image[0x142] = 1;
            image[0x116] = image[0x117] = 0;
        }
    }
    return true;
}
#endif
