/* Native SDK state must preserve values the game can subsequently read.
 * The independent existing GTE is the reference; it is not linked into PSY-Z. */
#include <psyz.h>
#include <libgte.h>
#include "wipe/gte.h"
#include "gte_state.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void compare(const Gte *reference, unsigned scenario, uint32_t command)
{
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t expected = i < 32 ? gte_read_data(reference, i) : gte_read_ctrl(reference, i - 32);
        uint32_t actual = i < 32 ? Psyz_GteDataRead(i) : Psyz_GteCtrlRead(i - 32);
        if (expected != actual) {
            fprintf(stderr, "GTE case %u command %08x %s%u: retail backend %08x, SDK %08x\n",
                    scenario, command, i < 32 ? "data" : "ctrl", i & 31, expected, actual);
            abort();
        }
    }
}

static void unaligned_colours(void)
{
    static const uint8_t colours[3][4] = {
        {0x22, 0x33, 0x44, 0xe1}, {0x80, 0x07, 0x9a, 0x01}, {0xff, 0x00, 0x3e, 0x80}};
    uint8_t inputs[3][9], outputs[3][9];
    CVECTOR *source[3], *destination[3];
    Gte reference;
    gte_reset(&reference);
    for (unsigned reg = 0; reg < 32; ++reg) {
        Psyz_GteDataWrite(reg, 0);
        Psyz_GteCtrlWrite(reg, 0);
    }
    for (unsigned i = 0; i < 3; ++i) {
        memset(inputs[i], 0x5a, 9);
        memset(outputs[i], 0xa5, 9);
        source[i] = (CVECTOR *)(void *)(inputs[i] + 1);
        destination[i] = (CVECTOR *)(void *)(outputs[i] + 1);
        memcpy(source[i], colours[i], 4);
        uint32_t word = colours[i][0] | ((uint32_t)colours[i][1] << 8) |
                        ((uint32_t)colours[i][2] << 16) | ((uint32_t)colours[i][3] << 24);
        gte_write_data(&reference, 20 + i, word);
        gte_write_data(&reference, 6, word);
    }
    Psyz_GteLdRgb3(source[0], source[1], source[2]);
    gte_write_data(&reference, 8, 2048);
    Psyz_GteDataWrite(8, 2048);
    gte_write_ctrl(&reference, 21, 4096);
    Psyz_GteCtrlWrite(21, 4096);
    gte_write_ctrl(&reference, 22, 8192);
    Psyz_GteCtrlWrite(22, 8192);
    gte_write_ctrl(&reference, 23, 16384);
    Psyz_GteCtrlWrite(23, 16384);
    gte_execute(&reference, 0x4a08002a);
    Psyz_GteCommand(0x08002a);
    compare(&reference, 65536, 0x4a08002a);
    Psyz_GteStRgb3(destination[0], destination[1], destination[2]);
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t expected = gte_read_data(&reference, 20 + i);
        for (unsigned byte = 0; byte < 4; ++byte)
            assert(outputs[i][byte + 1] == (uint8_t)(expected >> (byte * 8)));
        assert(outputs[i][0] == 0xa5);
        for (unsigned byte = 5; byte < 9; ++byte)
            assert(outputs[i][byte] == 0xa5);
        assert(!memcmp(inputs[i] + 1, colours[i], 4));
    }
}

int main(void)
{
    Gte reference, shared;
    gte_reset(&reference);
    gte_reset(&shared);
    Gte *previous = ship_psyz_gte_bind(&shared);
    uint32_t random = 0x9e3779b9;
    const uint32_t commands[] = {0x01, 0x06, 0x0c, 0x10, 0x11, 0x12, 0x13, 0x14, 0x16, 0x1b, 0x1c,
                                 0x1e, 0x20, 0x28, 0x29, 0x2a, 0x2d, 0x2e, 0x30, 0x3d, 0x3e, 0x3f};
    for (unsigned scenario = 0; scenario < 65536; ++scenario) {
        for (unsigned i = 0; i < 64; ++i) {
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            if (i < 32) {
                gte_write_data(&reference, i, random);
                if (scenario & 1)
                    gte_write_data(&shared, i, random);
                else
                    Psyz_GteDataWrite(i, random);
            } else {
                gte_write_ctrl(&reference, i - 32, random);
                if (scenario & 1)
                    gte_write_ctrl(&shared, i - 32, random);
                else
                    Psyz_GteCtrlWrite(i - 32, random);
            }
        }
        compare(&reference, scenario, 0);
        uint32_t command = 0x4a000000u | (random & 0x000fe400u) |
                           commands[scenario % (sizeof commands / sizeof commands[0])];
        for (unsigned step = 0; step < 4; ++step) {
            gte_execute(&reference, command);
            if (step & 1)
                gte_execute(&shared, command);
            else
                Psyz_GteCommand(command & 0x01ffffffu);
            compare(&reference, scenario, command);
            for (unsigned reg = 0; reg < 32; ++reg) {
                assert(gte_read_data(&shared, reg) == gte_read_data(&reference, reg));
                assert(gte_read_ctrl(&shared, reg) == gte_read_ctrl(&reference, reg));
            }
            command = 0x4a000000u | (random & 0x000fe400u) |
                      commands[(scenario + step + 1) % (sizeof commands / sizeof commands[0])];
        }
    }
    unaligned_colours();
    Gte other;
    gte_reset(&other);
    Gte saved = shared;
    assert(ship_psyz_gte_bind(&other) == &shared);
    Psyz_GteCtrlWrite(24, 0x12345678);
    assert(other.ofx == 0x12345678 && !memcmp(&saved, &shared, sizeof saved));
    assert(ship_psyz_gte_bind(&shared) == &other);
    compare(&shared, 65537, 0);
    assert(ship_psyz_gte_bind(previous) == &shared);
    printf("PSY-Z GTE: 65536 seeded cases, 22 opcodes, 262144 alternating game/SDK commands; all "
           "64 registers and owner isolation agree\n");
    return 0;
}
