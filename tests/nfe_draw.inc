#include "wipe/gte.h"
#include "quad_texture.h"
#include <stddef.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include "nfe_draw.h"

static void code_read_aborts(const Gte *gte, unsigned reg)
{
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        assert(signal(SIGABRT, SIG_DFL) != SIG_ERR);
        struct rlimit limit = {0, 0};
        assert(setrlimit(RLIMIT_CORE, &limit) == 0);
        (void)gte_read_data(gte, reg);
        _exit(0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child);
    assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
}
static void code_guard_cases(void)
{
    Gte gte, other;
    gte_reset(&gte); gte_reset(&other);
    gte_write_rgbc_undefined(&gte, 0xdeadbeef, 0x800c271c);
    assert(gte_peek_data(&gte, 6) == 0x00adbeef);
    assert(gte_read_rgb(&gte, 6) == 0x00adbeef);
    code_read_aborts(&gte, 6);
    gte_execute(&gte, 0x4a780010);
    assert(gte_read_rgb(&gte, 22) == 0x00adbeef);
    code_read_aborts(&gte, 22);
    gte_write_rgbc_undefined(&gte, 0x004080c0, 0x800c5abc);
    gte_execute(&gte, 0x4a780010);
    Gte copy = gte;
    code_read_aborts(&copy, 21);
    code_read_aborts(&copy, 22);
    assert(gte_read_data(&other, 6) == 0 && gte_read_data(&other, 22) == 0);
    gte_write_data(&gte, 6, 0x73112233);
    assert(gte_read_data(&gte, 6) == 0x73112233);
    gte_execute(&gte, 0x4a780010);
    code_read_aborts(&gte, 20);
    code_read_aborts(&gte, 21);
    assert(gte_read_data(&gte, 22) == 0x73112233);
    gte_write_data(&gte, 20, 0x84123456);
    assert(gte_read_data(&gte, 20) == 0x84123456);
    code_read_aborts(&gte, 21);
    gte_write_data(&gte, 21, 0x95234567);
    assert(gte_read_data(&gte, 21) == 0x95234567);
    /* Overwriting RGBC alone must not unguard old FIFO entries. */
    code_read_aborts(&copy, 21);
    gte_reset(&copy);
    assert(gte_read_data(&copy, 6) == 0 && gte_read_data(&copy, 20) == 0);
    assert(gte_read_data(&copy, 21) == 0 && gte_read_data(&copy, 22) == 0);
}

static void card_open_cases(void)
{
    static const uint16_t specs[4] = {4, 0x8000, 0x100, 0x2000};
    for (unsigned n = 0; n < 32; ++n) {
        if(!(n%4))nfe_trace("card-open",n);
        uint32_t software[4], hardware[4];
        ship_frontend_card_events_open(software, hardware);
        for (unsigned i = 0; i < 8; ++i) {
            uint32_t desc = i < 4 ? 0xf4000001u : 0xf0000011u;
            uint32_t handle = i < 4 ? software[i] : hardware[i - 4];
            assert(handle != UINT32_MAX);
            if ((n + i) & 1) DeliverEvent(desc, specs[i % 4]);
            uint32_t pending = (uint32_t)TestEvent(handle);
            assert(TestEvent(handle) == 0 && CloseEvent(handle));
            assert(pending == ((n + i) & 1));
            word(pending);
        }
    }
}

static uint32_t draw_link(uintptr_t link, const ShipFrontendTextureSlot *slots)
{
    uintptr_t first = (uintptr_t)slots;
    if (link >= first && link - first < 512 * sizeof *slots) {
        size_t slot = (link - first) / sizeof *slots;
        size_t offset = (link - first) % sizeof *slots;
        assert(offset >= offsetof(ShipFrontendTextureSlot, polys));
        offset -= offsetof(ShipFrontendTextureSlot, polys);
        assert(offset % sizeof(POLY_FT4) == 0 && offset / sizeof(POLY_FT4) < 2);
        return (TEMP + slot * 84 + 4 + offset / sizeof(POLY_FT4) * 40) & 0xffffffu;
    }
    return link & 0xffffffu;
}
static void draw_cases(void)
{
    static const int32_t positions[] = {32, -51, 32760, -32760, INT32_MIN, INT32_MAX, 65537, -65537};
    uint8_t *wire = malloc(512 * 84);
    assert(wire);
    ShipFrontendTextureSlot *slots = malloc(512 * sizeof *slots);
    assert(slots);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)slots > UINT32_MAX);
#endif
    for (unsigned kind = 0; kind < 4; ++kind) for (unsigned n = 0; n < 128; ++n) {
        if(!(n%8))nfe_trace("draw-case",kind*128+n);
        QuadTextureResource textures[56];
        const QuadTextureResource *table[56];
        for (unsigned i = 0; i < 56; ++i) {
            QuadTextureResource *t = &textures[i];
            memset(t, 0x39 + i, sizeof *t);
            t->pixel_width = (uint16_t)(n * 257 + i);
            t->pixel_height = (uint16_t)(n * 1031 + i * 3);
            t->pixel_x = (int16_t)(n * 107 + i * 19);
            t->pixel_y = (int16_t)(n * 67 + i * 131);
            ship_asset_put16(t->u_top_right, (uint16_t[]){255, 511, 65535, 31}[n % 4]);
            table[i] = t;
        }
        memset(wire, 0xa5, 512 * 84);
        for (unsigned i = 0; i < 512; ++i) wire[i * 84] = (uint8_t)(1 + i % 255);
        unsigned start = n % 16 == 15 ? 509 : n * 13 % 500;
        for (unsigned i = 0; i < 3; ++i) wire[(start + i) * 84] = 0;
        unsigned buffer = n & 1;
        uint16_t depth = (uint16_t)(n * 997);
        uint8_t flags = (uint8_t)(n * 2 + seam);
        int32_t x = positions[n % 8], y = positions[n / 8 % 8];
        int32_t height = positions[n / 16 % 8], width = positions[(n + 3) % 8];
        uint32_t mode = n % 8;
        int32_t hidden = n % 5 == 0 ? -7 : 0;
        unsigned pushes = kind == 0 ? !(flags & 8) : kind == 1 ? 2 :
            kind == 2 ? mode == 1 ? 2 : mode >= 2 && mode <= 4 ? 3 : 1 : !hidden;
        uint8_t profile = seam ? 0x67 : 0x19;
        Gte *live;
        (void)profile;
        Gte gte; live = &gte;
        gte_reset(live);
        for (unsigned reg = 0; reg < 32; ++reg) {
            gte_write_data(live, reg, 0x53412100u + reg * 17 + n);
            gte_write_ctrl(live, reg, 0x19441100u + reg * 103 + n);
        }
        Gte before = *live;
        uint32_t head = 0x61abcdef;
        for (unsigned i = 0; i < 512; ++i) {
            slots[i].active = wire[i * 84];
            for (unsigned b = 0; b < 2; ++b) {
                uint8_t *packet = wire + i * 84 + 4 + b * 40;
                OT_TYPE *tag = (void *)&slots[i].polys[b];
                tag->tag = ship_asset_u32(packet) & 0xffffffu;
                tag->len = ship_asset_u32(packet) >> 24;
                memcpy((uint8_t *)tag + sizeof *tag, packet + 4, 36);
            }
        }
        _Alignas(OT_TYPE) uint8_t line_packets[4 * sizeof(LINE_F2)];
        memset(line_packets, 0xa5, sizeof line_packets);
        OT_TYPE ot = {.tag = head & 0xffffffu, .len = head >> 24};
        ShipRenderer renderer = {.gte = live, .ot = &ot, .packets = line_packets};
        ShipFrontendDraw state = {.renderer = &renderer, .slots = slots,
            .textures = table, .depth = &depth, .buffer = buffer};
        if (kind == 0) ship_frontend_texture(&state, &textures[0], (int16_t)x, (int16_t)y, n % 3, flags);
        else if (kind == 1) ship_frontend_texture_stretch(&state, &textures[0], (int16_t)x, (int16_t)y, (int16_t)height, flags);
        else if (kind == 2) ship_frontend_card_rating(&state, x, y, mode);
        else ship_frontend_box(&state, x, y, width, height, hidden);
        for (unsigned i = 0; i < 512; ++i) {
            wire[i * 84] = slots[i].active;
            for (unsigned b = 0; b < 2; ++b) {
                const OT_TYPE *tag = (const void *)&slots[i].polys[b];
                uint8_t *packet = wire + i * 84 + 4 + b * 40;
                uintptr_t link = tag->tag;
                if (link >= (uintptr_t)line_packets && link < (uintptr_t)renderer.packets)
                    link = MAIN + (link - (uintptr_t)line_packets) / sizeof(LINE_F2) * 16;
                ship_asset_put32(packet, draw_link(link, slots) | (uint32_t)tag->len << 24);
                memcpy(packet + 4, (const uint8_t *)tag + sizeof *tag, 36);
            }
        }
        uintptr_t link = ot.tag;
        if (link >= (uintptr_t)line_packets && link < (uintptr_t)renderer.packets)
            link = MAIN + (link - (uintptr_t)line_packets) / sizeof(LINE_F2) * 16;
        head = draw_link(link, slots) | (uint32_t)ot.len << 24;
        if (kind == 3 && !hidden) {
            for (unsigned i = 0; i < 4; ++i) {
                const LINE_F2 *line = (const void *)(line_packets + i * sizeof *line);
                uintptr_t next = line->tag;
                if (next >= (uintptr_t)line_packets && next < (uintptr_t)renderer.packets)
                    next = MAIN + (next - (uintptr_t)line_packets) / sizeof *line * 16;
                word(draw_link(next, slots) | (uint32_t)line->len << 24);
                assert(fwrite((const uint8_t *)line + sizeof(OT_TYPE), 12, 1, out) == 1);
            }
        }
        word(head);
        assert(fwrite(wire, 512 * 84, 1, out) == 1);
        for (unsigned reg = 0; reg < 32; ++reg) {
            uint32_t value = gte_peek_data(live, reg);
            bool code = reg == 6 || (reg >= 20 && reg <= 22);
            if (code) {
                bool changed = pushes && (reg == 6 || reg >= 23 - (pushes < 3 ? pushes : 3));
                uint32_t expected = gte_peek_data(&before, reg) >> 24;
                if (changed) {
                    expected = 0;
                } else if (pushes && reg >= 20) expected = gte_peek_data(&before, reg + pushes) >> 24;
                assert((value >> 24) == expected);
                /* Compare RGB; assert the approved CODE difference separately. */
                assert(fwrite(&value, 3, 1, out) == 1);
            } else word(value);
            word(gte_read_ctrl(live, reg));
        }
    }
    free(slots);
    free(wire);
}
