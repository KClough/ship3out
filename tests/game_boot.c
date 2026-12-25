/* Native main captures for comparison to recorded retail boot checkpoints.
 * boot: compared at the first boot movie call (80115f34). Writes VRAM, SPU
 * RAM/registers, GTE control, display/draw environments and boot-owned game
 * state; timing, counter-1 seeds and native-width heap layout are reported,
 * not compared. SPU RAM 0x000-0xfff is the CD/voice capture ring the mixer
 * rewrites every sample, so the capture omits it. The retail snapshot and G
 * intentionally differ on external attributes: retail used stack residue for
 * external volume/reverb/mix; G passes zero.
 * startup: the post-movie tail of main, captured at the first frontend call
 * (801179b8). The retail capture ran the loading-screen callback a variable
 * number of times during CD waits. Skip its transient display buffers (VRAM
 * x<512), draw/display environments and sound commit state (SPU registers,
 * channel dirty and key-on pending words, mute ticks). Everything startup loads or builds
 * is written: texture VRAM, SPU RAM, sound/engine, session, racers, roster,
 * music TOC, textures, scene entries, random entries and asset bases.
 * frontend: the frontend call's setup, compared at MainFeLoop (800dc0b0)
 * after startup. The retail capture waited during overlay load and card
 * init, so only the state the setup owns is written: profile block
 * 80188a10, code state 8018ae44, cheat flags 8018ae34 and the record colour
 * cursor 8017be9c. Card event handles are BIOS-specific and not written.
 * pages: MainFeLoop startup through 800d5b54, stopped before 800d4708.
 * Writes every initialized page field/string (not unused heap contents),
 * localized class/medal labels, profile label and 512 inactive texture slots.
 * assets: through NFE textures, pads, icons, help text and controls at
 * 800dc8e4, before the first calibration call. Compares texture VRAM and every
 * loaded texture descriptor/line, pad state and editable control values.
 * init: initialization complete, before the first frame at 800dcba0.
 * Adds calibration, card-directory state, latched controls and sound state.
 * poll: first-frame prelude, before draw at 800dcfb0/800dcfc4; adds names,
 * profile/unlock changes, selected owners, button edges and racer controls.
 * draw: first language-menu drawing, state at 800dcfb8/800dcfcc before input;
 * adds glyph count, blink state and the actual first presented framebuffer.
 * Music handshakes/timing/seeds are not menu-state parity requirements. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wipe/gpu.h"
#include "wipe/scene.h"
#include "wipe/spu.h"
#include "game_main.h"
#include "race_snapshot.h"
#ifndef __EMSCRIPTEN__
#include "../src/disc_import.h"
#endif
#include "camera_simulation.h"
#include "pad_native.h"
#include "game_state.h"
#include "camera_player.h"
#include "camera_update.h"
#include "event_data.h"
#include "ship_update.h"
#include "ship_control.h"
#include "weapon_missile.h"
#include "speed_class.h"
#include "circuit_ops.h"
#include "pal.h"
#include "cdda.h"
#include <psyz/gte.h>
#include "wipe/demo.h"
#include "wipe/pad.h"
#include "test_assets.h"
#include "roster_capture.h"

static FILE *out, *frames, *displays;
static FILE *trail_codes;
static const char *capture_path;
static bool view_effects_rgb_untouched;
static void bytes(const void *data, size_t count) { assert(fwrite(data, count, 1, out) == 1); }
static void word(uint32_t value) { bytes(&value, 4); }
/* Retail bytes G no longer stores. Retail only clears them (ag3-oracle's
 * retired-span table traps any other access), so the capture reports zeros. */
static void retired(size_t count)
{
    static const uint8_t zero[0x8a];
    assert(count <= sizeof zero);
    bytes(zero, count);
}
/* Retired racer +0x374..+0x37b, like +0xf4 (256): constants retail's grid
 * reset (ra 80133bf0) stores, with no known reader. Every capture follows a reset. */
static void retired_grid_halves(void)
{
    static const int16_t halves[4] = {320, 256, 512, 256};
    bytes(halves, sizeof halves);
}
static void racer_prefix(const Racer *r) { bytes(r, 5); retired(3); bytes((const uint8_t *)r + 8, 0x34 - 8); }

static void trail_code_record(uint8_t code);

static void trail_mesh_record(const void *block, unsigned count, bool called, bool oriented,
                               const void *vertices, const void *matrix, const void *quads)
{
    word(called);
    if (!called) return;
    word(oriented);
    const uint8_t *ring = block;
    int32_t head;
    memcpy(&head, ring, sizeof head);
    assert(head >= 0 && (unsigned)head < count);
    unsigned written = 0;
    for (; written < count; ++written)
        if (!oriented && !ring[4 + ((unsigned)head + written) % count * 72 + 68]) break;
    word(written);
    if (written) bytes(vertices, written * 24);
    for (unsigned i = 0; i < written; ++i)
        trail_code_record(ring[4 + ((unsigned)head + i) % count * 72 + 67]);
    if (written == count) {
        bytes(matrix, 18); bytes((const uint8_t *)matrix + 20, 12);
        const uint8_t *records = quads;
        for (unsigned i = 0; i < (count - 1) * 4; ++i)
            for (unsigned v = 0; v < 4; ++v)
                trail_code_record(records[i * 24 + 8 + v * 4 + 3]);
    }
}

static void lock_on_record(const void *record)
{
    const uint8_t *data = record;
    for (unsigned v = 0; v < 8; ++v) bytes(data + v * 16, 12);
    bytes(data + 128, 2); bytes(data + 132, 8);
    bytes(data + 140, 4); bytes(data + 144, 8);
}

/* Approved framebuffer identity rule: only the two adjacent physical pages
 * may stand for the current back buffer. Frame/generation alignment is not
 * shifted. Preserve every original GP0 word in a separate raw stream. */
static FILE *race_gp0_open(const char *path, unsigned page)
{
    assert(page <= 1);
    char raw_path[4096];
    const int size = snprintf(raw_path, sizeof raw_path, "%s.gp0", path);
    assert(size >= 0 && (size_t)size < sizeof raw_path);
    FILE *raw = fopen(raw_path, "wb");
    assert(raw);
    printf("race GP0 raw: %s; physical back page %u\n", raw_path, page);
    return raw;
}

static void race_gp0_packet(FILE *raw, const void *payload, uint32_t length, int32_t framebuffer_page)
{
    assert(length && fwrite(payload, length * 4, 1, raw) == 1);
    word(length);
    assert(framebuffer_page == -1 ||
           (framebuffer_page >= 0 && framebuffer_page <= 1 && (length == 6 || length == 9)));
    uint32_t first;
    memcpy(&first, payload, 4);
    const unsigned command = first >> 24;
    const bool textured = command >= 0x20 && command <= 0x3f && (command & 4);
    const bool gouraud = command >= 0x20 && command <= 0x3f && (command & 0x10);
    const unsigned color_stride = 2 + !!(command & 4);
    const unsigned uv_stride = 2 + !!(command & 0x10);
    if (textured)
        assert(length == 1 + ((command & 8) ? 4 : 3) * uv_stride - !!(command & 0x10));
    const int32_t origin = framebuffer_page * 256;
    if (framebuffer_page != -1 && length == 9) {
        uint32_t clear;
        memcpy(&clear, (const uint8_t *)payload + 6 * 4, 4);
        assert(clear >> 24 == 2);
    }
    for (unsigned i = 0; i < length; ++i) {
        uint32_t value;
        memcpy(&value, (const uint8_t *)payload + i * 4, 4);
        const uint32_t opcode = value >> 24;
        if (framebuffer_page != -1 && length == 9 && i == 7) {
            /* Approved: only this owning DRAWENV's absolute clear origin.
             * A clear of the opposite page still fails; X/size/RGB stay exact. */
            const uint32_t y = value >> 16;
            assert(y >= (uint32_t)origin && y < (uint32_t)origin + 256);
            value = (value & 0xffffu) | ((y - (uint32_t)origin) << 16);
        } else if (framebuffer_page != -1 && (opcode == 0xe3 || opcode == 0xe4)) {
            const int32_t y = (value >> 10) & 1023;
            assert(y >= origin && y < origin + 256);
            value = (value & ~(1023u << 10)) | ((uint32_t)(y - origin) << 10);
        } else if (framebuffer_page != -1 && opcode == 0xe5) {
            const int32_t y = (int32_t)(value << 10) >> 21;
            value = (value & ~(2047u << 11)) | (((uint32_t)(y - origin) & 2047u) << 11);
        }
        /* Separately approved: UV2/UV3 upper halves are unwritten padding,
         * never read by the GPU. UV0 CLUT and UV1 texture page stay exact;
         * the original words above and retained-owner captures are untouched. */
        if (textured && i >= 2 + 2 * uv_stride && (i - 2) % uv_stride == 0)
            value &= 0xffffu;
        /* Separately approved: non-first Gouraud color upper bytes are
         * GPU-ignored too; interpolated vertices only initialize RGB. */
        if (gouraud && i && i % color_stride == 0)
            value &= 0xffffffu;
        word(value);
    }
}
/* Pad records, disconnect counters, connection flags and page 14's row count
 * follow blank-time pad polls. The retail capture spent additional fields
 * loading, so native has no poll before its first language frame. The entry
 * and idle stages compare this state only once both sides have polled. */
static bool pads_polled;
static void pad_state(const void *data, size_t count) { if (pads_polled) bytes(data, count); }
/* Append per-frame state and display records separately: retail scanout may
 * retire after the next frame's draw. */
static bool entry_idle, entry_start;
static void frames_append(void)
{
    FILE *streams[2] = {frames, displays};
    for (unsigned i = 0; i < 2; ++i) {
        if (!streams[i]) continue;
        rewind(streams[i]);
        char block[65536];
        size_t count;
        while (!entry_idle && (count = fread(block, 1, sizeof block, streams[i])) > 0) bytes(block, count);
        assert(!ferror(streams[i]) && fclose(streams[i]) == 0);
    }
}

/* The idle timeout is a PAL-field deadline (20000 poll units, 1000 fields)
 * from frontend begin. Different loading durations affect the language-frame
 * count and per-frame counters, but not the first frame passing the deadline. */
static void idle_record(const int32_t clocks[2], int32_t deadline, unsigned count)
{
    assert(count >= 2 && clocks[0] <= deadline && clocks[1] > deadline);
    word((uint32_t)deadline);
}

/* The start stage plays race1.dmo's frontend presses, keyed to the screen
 * each frame drew, from the language timeout until screen 3's first draw. */
static Demo *start_demo;
static DemoCursor start_cursor;
static unsigned start_frames;
static int32_t start_base[3]; /* card poll counter, dialog, clock */
static int32_t menu_until;
static int32_t menu_target(const char *stage)
{
    if (!strcmp(stage, "start")) return 3;
    if (!strcmp(stage, "speed")) return 43;
    if (!strcmp(stage, "class")) return 4;
    if (!strcmp(stage, "track")) return 5;
    if (!strcmp(stage, "team")) return 6;
    if (!strcmp(stage, "setup")) return 44;
    if (!strcmp(stage, "exit")) return 45;
    if (!strcmp(stage, "resources")) return 46;
    if (!strcmp(stage, "grid")) return 47;
    if (!strcmp(stage, "trails")) return 48;
    if (!strcmp(stage, "begin")) return 49;
    if (!strcmp(stage, "scene")) return 50;
    if (!strcmp(stage, "prepare")) return 51;
    if (!strcmp(stage, "restart")) return 52;
    if (!strcmp(stage, "detached-actions")) return 52;
    if (!strcmp(stage, "input")) return 53;
    if (!strcmp(stage, "ships")) return 54;
    if (!strcmp(stage, "progress")) return 55;
    if (!strcmp(stage, "finish")) return 56;
    if (!strcmp(stage, "post")) return 57;
    if (!strcmp(stage, "effects")) return 58;
    if (!strcmp(stage, "world")) return 59;
    if (!strcmp(stage, "view")) return 60;
    if (!strcmp(stage, "projection")) return 61;
    if (!strcmp(stage, "worlddraw")) return 62;
    if (!strcmp(stage, "hud")) return 63;
    if (!strcmp(stage, "shipdraw")) return 64;
    if (!strcmp(stage, "shadows")) return 65;
    if (!strcmp(stage, "trailupdate")) return 66;
    if (!strcmp(stage, "viewobjects")) return 67;
    if (!strcmp(stage, "vieweffects")) return 68;
    if (!strcmp(stage, "traildraw")) return 69;
    if (!strcmp(stage, "viewtail")) return 70;
    if (!strcmp(stage, "viewflush")) return 71;
    if (!strcmp(stage, "framepresent")) return 72;
    return -1;
}
static void start_open(void)
{
    char error[256];
    assert((start_demo = demo_load("tests/demos/race1.dmo", error, sizeof error)));
    demo_enter(start_demo, &start_cursor, DEMO_MENU);
}
static uint16_t start_pad(uint32_t screen) { return demo_pad(start_demo, &start_cursor, PHASE_MENU, screen); }
/* Normalize frame counters at the first start-screen frame: the recorded
 * retail reference took longer to load the language resources. */
static void start_record(int32_t screen, int16_t selected, uint16_t fade, uint32_t cursor,
                         const uint8_t splash[2], int32_t scene, int32_t card_flags, int32_t dialog,
                         int32_t clock, int32_t attract, const uint8_t color[3])
{
    if (!start_frames++) {
        start_base[0] = card_flags; start_base[1] = dialog; start_base[2] = clock;
    }
    word((uint32_t)screen); word((uint16_t)selected); word(fade); word(cursor); bytes(splash, 2);
    word((uint32_t)scene); word((uint32_t)(card_flags - start_base[0]));
    word((uint32_t)(dialog - start_base[1])); word((uint32_t)(clock - start_base[2]));
    word((uint32_t)(attract - clock)); bytes(color, 3);
}
static void final_counters(int32_t card_flags, int32_t dialog)
{
    if (entry_idle) return;
    if (entry_start) {
        card_flags -= start_base[0];
        dialog -= start_base[1];
    }
    word((uint32_t)card_flags); word((uint32_t)dialog);
}

/* Real physical-pad pulses, keyed to language-screen draws, not boot fields.
 * Both wraps are checked before returning to English and confirming. The
 * idle stage presses nothing, as race1 does, so the screen times out. */
static uint16_t entry_pad(unsigned frame, int16_t selected)
{
    if (entry_idle || frame < 4) return 0;
    const unsigned pulse = (frame - 4) / 8, phase = (frame - 4) % 8;
    if (pulse < 6) {
        static const int16_t before[6] = {2, 1, 0, 4, 0, 1};
        if (phase == 0) {
            assert(selected == before[pulse]);
            return pulse < 3 ? PAD_UP : PAD_DOWN;
        }
        return 0;
    }
    assert(selected == 2);
    return PAD_CROSS;
}

/* A frame's own DISPENV rectangle, independent of scanout timing, captured at
 * submission because retail scanout may retire after the next frame's draw.
 * Long runs keep a 64-bit FNV-1a digest; the final frame keeps its pixels. */
static void buffer_record(const int16_t rect[4])
{
    assert(rect[0] >= 0 && rect[1] >= 0 && rect[2] > 0 && rect[3] > 0 &&
           rect[0] + rect[2] <= VRAM_W && rect[1] + rect[3] <= VRAM_H);
    bytes(rect, 8);
    static uint16_t pixels[VRAM_W * VRAM_H];
    gpu_copy_vram(pixels);
    uint64_t digest = 0xcbf29ce484222325u;
    for (int row = 0; row < rect[3]; ++row) {
        const uint8_t *p = (const uint8_t *)(pixels + (rect[1] + row) * VRAM_W + rect[0]);
        for (size_t i = 0; i < (size_t)rect[2] * sizeof *pixels; ++i)
            digest = (digest ^ p[i]) * 0x100000001b3u;
    }
    bytes(&digest, sizeof digest);
}

/* Grid construction owns these scalar fields, not the untouched model/heap
 * bytes or handler addresses. The tail starts at flags after three pointers;
 * offsets below name the original scalar fields, not a native memory layout. */
static void grid_ship_record(const uint8_t *prefix, const uint8_t *tail,
                             uint32_t section, uint32_t last_section)
{
    static const unsigned prefix_fields[][2] = {
        {0,6}, {8,6}, {16,6}, {0x28,12}, {0x58,12}, {0x68,12}, {0x78,12},
    };
    static const unsigned tail_fields[][2] = {
        {0xe4,16}, {0xf8,32}, {0x11c,40}, {0x148,12},
        {0x156,5}, {0x15d,3}, {0x160,1}, {0x162,7},
    };
    for (unsigned i = 0; i < sizeof prefix_fields / sizeof *prefix_fields; ++i)
        bytes(prefix + prefix_fields[i][0], prefix_fields[i][1]);
    word(section); word(last_section);
    for (unsigned i = 0; i < sizeof tail_fields / sizeof *tail_fields; ++i)
        bytes(tail + tail_fields[i][0] - 0xe4, tail_fields[i][1]);
}

static void trail_reset_record(const void *block, unsigned count)
{
    word(block != NULL);
    if (!block) return;
    const uint8_t *data = block;
    bytes(data, 4);
    for (unsigned i = 0; i < count; ++i) bytes(data + 4 + i * 72 + 68, 1);
}

/* Approved insertion/inactive oriented-mesh CODE; preserve the raw bytes.
 * Order: GTE RGB/FIFO, active main entries, consumed mesh entries/quad CODE. */
static void trail_code_record(uint8_t code)
{
    if (!trail_codes) {
        char path[4096];
        const int size = snprintf(path, sizeof path, "%s.trail-code", capture_path);
        assert(size >= 0 && (size_t)size < sizeof path);
        trail_codes = fopen(path, "wb");
        assert(trail_codes);
    }
    assert(fputc(code, trail_codes) != EOF);
}

static void race_gte_record(Gte *gte, const void *trail_blocks,
                            const void *output_records, unsigned output_count,
                            unsigned mesh_fades)
{
    unsigned inserted = 0;
    /* Known RGB writers only: insertion, ordinary mesh flagged entries and
     * oriented mesh entries (including constructor-uninitialized CODE).
     * Unknown pools and possible queue flushes stay strict. */
    bool survived = menu_until == 66 || menu_until == 67 ||
                    ((menu_until >= 68 && menu_until <= 72) && view_effects_rgb_untouched);
    if (menu_until >= 67)
        for (unsigned i = 0; i < output_count; ++i) {
            const uint8_t kind = ((const uint8_t *)output_records)[i * 48 + 0x28];
            if (kind == 3 || kind == 5 || kind == 6 || kind == 7) survived = false;
        }
    if (survived)
        for (unsigned i = 0; i < 15; ++i) {
            const uint8_t *block = (const uint8_t *)trail_blocks + i * 508;
            int32_t index;
            memcpy(&index, block, sizeof index);
            assert(index >= 0 && index < 7);
            if (block[4 + (unsigned)index * 72 + 68]) ++inserted;
        }
    if (survived) inserted += mesh_fades;
    for (unsigned i = 0; i < 32; ++i) {
        uint32_t value = gte_read_data(gte, i);
        if (inserted && (i == 6 || (i >= 20 && i <= 22 && i + inserted >= 23))) {
            trail_code_record(value >> 24);
            value &= 0x00ffffff;
        }
        word(value);
    }
    for (unsigned i = 0; i < 32; ++i) word(gte_read_ctrl(gte, i));
}

/* Only flagged first-frame entries have producer-defined XYZ and RGB.
 * Main insertion's unwritten CODE is preserved separately, by approval. */
static void trail_written_record(const void *block, unsigned count, bool main)
{
    if (!block) return;
    const uint8_t *data = block;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *entry = data + 4 + i * 72;
        if (!entry[68]) continue;
        for (unsigned v = 0; v < 4; ++v) bytes(entry + v * 16, 12);
        bytes(entry + 64, 3);
        if (main) trail_code_record(entry[67]);
    }
}

/* The pointer-free FT4 GP0 payload is shared across SDK pointer widths.
 * Spawn construction leaves CLUT, padding and banks 1/2's RGB/XY untouched. */
static void spawn_packet_record(const uint8_t *payload, uint32_t length, unsigned bank)
{
    word(length); bytes(payload + 3, 1);
    for (unsigned v = 0; v < 4; ++v) bytes(payload + 8 + v * 8, 2);
    bytes(payload + 18, 2);
    if (!bank) {
        bytes(payload, 3);
        for (unsigned v = 0; v < 4; ++v) bytes(payload + 4 + v * 8, 4);
    }
}

/* Textured FT4 template fields written by 80138ef0 (no RGB/XY). */
static void ft4_texture_record(const uint8_t *payload, uint32_t length)
{
    word(length); bytes(payload + 3, 1);
    for (unsigned v = 0; v < 4; ++v) bytes(payload + 8 + v * 8, 2);
    bytes(payload + 10, 2); bytes(payload + 18, 2);
}

/* Bird entry fields 800f8464's layout/placement writes; the rest of the
 * 0xcc-byte heap record keeps prior heap contents in retail. `prefix` is
 * bytes 0..0x17, `tail` 0x9c bytes from x (+0x20). */
static void bird_record(const uint8_t *prefix, uint32_t section, uint32_t face, const uint8_t *tail, uint32_t kind)
{
    bytes(prefix, 3); bytes(prefix + 4, 3); bytes(prefix + 8, 3); bytes(prefix + 0x10, 8);
    word(section); word(face);
    for (unsigned row = 0; row < 0x60; row += 0x10) bytes(tail + row, 12);
    bytes(tail + 0x70, 12); bytes(tail + 0x80, 0x17); bytes(tail + 0x98, 4);
    word(kind);
}

/* Object names are NUL-terminated within 16 bytes; retail heap bytes after
 * the terminator are not part of the name. */
static void name_record(const char *name)
{
    const char *end = memchr(name, 0, 16);
    const size_t length = end ? (size_t)(end - name) : 16;
    word((uint32_t)length); bytes(name, length);
}

/* 800f4908's camera configuration with its pointer slots as indices:
 * +0x50 entry_index (config offset), +0x54 entry (entry index), the 32 views'
 * two route sections (+0x6c + view*0x30) and +0x664/+0x668 sections. */
enum { CONFIG_SLOTS = 2 + 64 + 2 };
static void config_record(const uint8_t *wire, const uint32_t slots[CONFIG_SLOTS])
{
    uint8_t copy[0xcb0];
    memcpy(copy, wire, sizeof copy);
    memcpy(copy + 0x50, slots, 8);
    for (unsigned view = 0; view < 32; ++view) memcpy(copy + 0x6c + view * 0x30, slots + 2 + view * 2, 8);
    memcpy(copy + 0x664, slots + 66, 8);
    bytes(copy, sizeof copy);
}

/* Only the newly presented rectangle is owned by this frame. The other
 * buffer can still contain the discarded CD-loading presentation. */
static void draw_record(const char *path)
{
    /* Capture the submitted page, not the previous field's latched size. */
    gpu_scanout();
    int x, y, width, height;
    gpu_display_rect(&x, &y, &width, &height);
    assert(width > 0 && height > 0 && x >= 0 && y >= 0 &&
           x + width <= VRAM_W && y + height <= VRAM_H);
    word((uint32_t)width); word((uint32_t)height);
    static uint16_t pixels[VRAM_W * VRAM_H];
    gpu_copy_vram(pixels);
    for (int row = 0; row < height; ++row)
        bytes(pixels + (y + row) * VRAM_W + x, (size_t)width * sizeof *pixels);
    char image[1024];
    assert(snprintf(image, sizeof image, "%s.ppm", path) < (int)sizeof image);
    assert(gpu_write_ppm(image));
}

/* The submitted race page can be drawn before its DISPENV retires. Capture
 * this view's actual GPU output, never the previous loading-screen scanout. */
static void race_draw_record(const int16_t rectangle[4])
{
    assert(rectangle[0] >= 0 && rectangle[1] >= 0 && rectangle[2] > 0 && rectangle[3] > 0 &&
           rectangle[0] + rectangle[2] <= VRAM_W && rectangle[1] + rectangle[3] <= VRAM_H);
    word((uint32_t)rectangle[2]); word((uint32_t)rectangle[3]);
    static uint16_t pixels[VRAM_W * VRAM_H];
    gpu_copy_vram(pixels);
    for (int row = 0; row < rectangle[3]; ++row)
        bytes(pixels + (rectangle[1] + row) * VRAM_W + rectangle[0], (size_t)rectangle[2] * sizeof *pixels);
}

static void pages_record(const uint8_t *bank, const char *profile,
                         const void *classes, const void *medals, const void *packets)
{
    static const uint8_t item_counts[44] = {
        1,5,5,8,4,8,8,8,4,8,1,8,8,4,10,5,5,5,1,2,3,3,3,2,3,3,1,3,0,0,0,3,6,2,4,3,2,1,0,5,6,3,1,2,
    };
    for (unsigned page = 0; page < 44; ++page) {
        if (page == 38) continue; /* Retail never initializes this page. */
        const uint8_t *title = bank + page * 0xed2 + 0xe80;
        bytes(title, 3); bytes(title + 0x20, 4);
        if (page == 14) pad_state(title + 0x42, 2); else bytes(title + 0x42, 2);
        if (page != 20) bytes(title + 0x44, 2); /* This page retains its back link. */
        bytes(title + 0x48, 9);
        if (page != 2) bytes(title + 3, strlen((const char *)title + 3) + 1);
        for (unsigned i = 0; i < item_counts[page]; ++i) {
            const uint8_t *item = bank + page * 0xed2 + i * 0xe8;
            bytes(item + 0x32, 4); bytes(item + 0xd8, 16);
            /* Page 2's labels after row zero are populated later. */
            if (page != 2 || i == 0) bytes(item, strlen((const char *)item) + 1);
        }
    }
    static const uint8_t detail_pages[] = {42,11,30,12,35,36,13,31,14,21,15,16,17,18,20,22,34,23,27,28,29};
    for (unsigned i = 0; i < sizeof detail_pages; ++i) {
        const uint8_t *detail = bank + detail_pages[i] * 0xed2 + 0xe80 + 0x24;
        bytes(detail, strlen((const char *)detail) + 1); bytes(detail + 0x1a, 4);
    }
    static const uint8_t detail_items[][2] = {{16,2}, {17,0}, {17,1}};
    for (unsigned i = 0; i < sizeof detail_items / sizeof *detail_items; ++i) {
        const uint8_t *detail = bank + detail_items[i][0] * 0xed2 + detail_items[i][1] * 0xe8 + 0x36;
        bytes(detail, strlen((const char *)detail) + 1);
    }
    bytes(profile, strlen(profile) + 1); bytes(classes, 3 * 32); bytes(medals, 4 * 32);
    /* Only slot occupancy is state; polygon storage is native-width. */
    for (unsigned i = 0; i < 512; ++i) {
        const ShipFrontendTextureSlot *slots = packets;
        bytes(&slots[i].active, 1);
    }
}

static void frontend_texture_vram(void)
{
    static uint16_t vram[1024 * 512];
    gpu_copy_vram(vram);
    /* Like startup_devices: the loading-screen framebuffer is dropped, not
     * compared; these columns contain the loaded texture atlas. */
    for (unsigned y = 0; y < 512; ++y) bytes(vram + y * 1024 + 512, 512 * 2);
}

/* Retail DRAWENV wire: 28 scalar bytes, the tag's length byte, 15 codes. */
static void draw_env(const uint8_t scalars[28], uint8_t length, const uint32_t code[15])
{
    bytes(scalars, 28); bytes(&length, 1); bytes(code, 60);
}

/* Startup-owned retail scalars and pointer-free records: address, symbol, bytes. */
#define STARTUP_SCALARS(X, TRACKING) \
    X(0x801d1b3c, race_countdown_state, 14) X(0x801757a0, countdown_seconds, 2) X(0x801757a2, countdown_frames, 2) \
    X(0x80173ac0, race_link_enabled, 2) X(0x801d1b14, serial_link_phase, 2) X(0x801d1b24, DAT_801d1b24, 2) \
    X(0x801d1b28, DAT_801d1b28, 2) X(0x801d1b34, serial_link_dtr_toggle, 2) X(0x801d1b38, serial_link_rts_toggle, 2) \
    X(0x801d1b4c, serial_link_probe_frames, 2) X(0x801d1b78, serial_link_reset_halfword, 2) \
    X(0x801d1b08, serial_link_dsr_sample, 4) X(0x801d1b0c, serial_link_cts_sample, 4) \
    X(0x801d1b50, serial_link_previous_cts_sample, 4) X(0x801d1b54, serial_link_previous_dsr_sample, 4) \
    X(0x8017493c, menu_state_93c, 4) X(0x8017580c, menu_mode, 2) X(0x8018f08c, race_link_mode, 1) \
    X(0x8019be44, race_primary_racer_index, 4) X(0x8018ae98, race_secondary_racer_index, 4) X(0x8019be9c, race_remote_primary_index, 4) \
    X(0x8019bea0, race_remote_secondary_index, 4) X(0x80194b90, race_phase, 4) X(0x8018ae94, race_split_screen, 4) \
    X(0x80194b28, race_replay_target_index, 4) X(0x8018ae44, frontend_code_state, 60) X(0x80198628, race_racer_count, 2) \
    TRACKING() X(0x80173ad2, texture_slot_count, 2) \
    X(0x8017f848, rescue_droid_texture_base, 2) X(0x80173a94, cosmetic_random, 4) \
    X(0x801e9808, ship_archive.next, 4) \
    X(0x801cd964, game.controls.action[0], 12) X(0x801cd958, game.controls.action[1], 12) X(0x80197398, game.controls.action[2], 12) \
    X(0x801a4b6c, game.controls.action[3], 12) X(0x801a5810, game.controls.action[4], 12) X(0x801cd98c, game.controls.action[5], 12) \
    X(0x8019be48, game.controls.action[6], 12) X(0x8018f0b8, game.controls.action[7], 12)
/* Startup's texture records begin at main's 0x113 count; lower slots belong to later owners. */
enum { GUEST_RACER = 0x3a4, STARTUP_TEXTURES = 0x113, ROSTER_SEEDED = 6 };
enum { PROFILE_BYTES = 0x2330, CODE_STATE_BYTES = 60, CHEAT_FLAG_BYTES = 16 };

/* Roster +6 is rand()%15 after srand(counter 1): a counter-1 seed product,
 * reported like the boot seeds. No retail or NFE code reads it directly. */
static void roster_record(const RosterEntry *entry)
{
    uint8_t roster[ROSTER_WIRE_BYTES] = {0};
    roster_fixture_defaults(roster, true);
    roster_capture(roster, entry);
    bytes(roster, ROSTER_SEEDED);
    bytes(roster + ROSTER_SEEDED + 1, sizeof roster - ROSTER_SEEDED - 1);
    printf("startup roster seeded byte %u\n", roster[ROSTER_SEEDED]);
}

/* Texture area of VRAM (x>=512) and SPU RAM past the capture ring. */
static void startup_devices(void)
{
    static uint16_t vram[1024 * 512];
    gpu_copy_vram(vram);
    for (unsigned y = 0; y < 512; ++y) bytes(&vram[y * 1024 + 512], 1024);
    static uint8_t ram[0x80000 - 0x1000];
    spu_read_ram(0x1000, ram, sizeof ram); bytes(ram, sizeof ram);
}

static void devices(void)
{
    static uint16_t vram[1024 * 512];
    gpu_copy_vram(vram); bytes(vram, sizeof vram);
    int x, y, w, h; gpu_display_rect(&x, &y, &w, &h);
    word((uint32_t)x); word((uint32_t)y); word((uint32_t)w); word((uint32_t)h);
    static uint8_t ram[0x80000 - 0x1000];
    spu_read_ram(0x1000, ram, sizeof ram); bytes(ram, sizeof ram);
    for (uint32_t r = 0x1f801c00; r < 0x1f801e00; r += 2) {
        uint16_t value = spu_read_reg(r);
        /* Capture-buffer half: free-running sample phase. The retail capture
         * is about 16 fields ahead at this point due to loading time. */
        if (r == 0x1f801dae) value &= (uint16_t)~0x800;
        bytes(&value, 2);
    }
}

static ShipGame game;
static ShipGameHost game_host;
/* Exact camera identities; unknown callbacks fail rather than sharing a bucket. */
static uint32_t camera_id(void (*handler)(void))
{
    assert(!handler || handler == (void (*)(void))ship_camera_countdown ||
           handler == (void (*)(void))ship_camera_update || handler == (void (*)(void))ship_camera_reverse ||
           handler == (void (*)(void))ship_camera_player || handler == (void (*)(void))ship_camera_attached ||
           handler == (void (*)(void))ship_camera_alternate || handler == (void (*)(void))ship_camera_chase);
    return !handler ? 0 : handler == (void (*)(void))ship_camera_countdown ? 1
         : handler == (void (*)(void))ship_camera_update ? 2 : handler == (void (*)(void))ship_camera_reverse ? 3
         : handler == (void (*)(void))ship_camera_player ? 4 : handler == (void (*)(void))ship_camera_attached ? 5
         : handler == (void (*)(void))ship_camera_alternate ? 6 : 7;
}
static uint32_t controller_id(void (*handler)(void))
{
    assert(!handler || handler == (void (*)(void))ship_start_control || handler == (void (*)(void))ship_player_control ||
           handler == (void (*)(void))ship_ai_control || handler == (void (*)(void))ship_ai_hover ||
           handler == (void (*)(void))ship_track_return);
    return !handler ? 0 : handler == (void (*)(void))ship_start_control ? 1
         : handler == (void (*)(void))ship_player_control ? 2 : handler == (void (*)(void))ship_ai_control ? 3
         : handler == (void (*)(void))ship_ai_hover ? 4 : 5;
}
static void sound_record(bool startup)
{
    const ShipSoundState *s = &game.sound;
    bytes(s->samples, sizeof s->samples);
    if (!startup) for (unsigned i = 0; i < 24; ++i) { bytes(&s->channels[i], sizeof s->channels[i]); retired(4); }
    else for (unsigned i = 0; i < 24; ++i) {
        const uint8_t *channel = (const uint8_t *)&s->channels[i];
        bytes(channel + 4, 8); bytes(channel + 16, 16); retired(4);
    }
    for (unsigned i = 0; i < 24; ++i) { bytes(&s->slots[i], offsetof(ShipSoundSlot, pan_second) + 1); retired(3); }
    uint8_t scalars[12] = {s->reverb.enabled, s->reverb.reserved, s->reverb.active, s->reverb.depth,
        s->ready, s->output_mode, s->master_volume[0], s->master_volume[1], s->cd_volume, s->voice_cursor,
        s->voice_callbacks_enabled, 0};
    bytes(scalars, sizeof scalars);
    word(s->uploaded_bytes); word(s->release_mask);
    if (!startup) word((uint32_t)s->mute_ticks);
    bytes(game.spatial.samples, sizeof game.spatial.samples);
    bytes(game.spatial.current, sizeof game.spatial.current);
    bytes(game.spatial.target, sizeof game.spatial.target);
}
static int32_t racer_index(const Racer *racer) { return racer ? (int32_t)(racer - race_racers) : -1; }
static void startup_record(void)
{
    startup_devices();
    for (unsigned i = 0; i < 32; ++i) word(Psyz_GteCtrlRead(i));
    sound_record(true);
    const ShipSoundEngine *engine = &game.sound_engine;
    bytes(engine->pulse, 4); bytes(&engine->active, 1); bytes(&engine->reverb_gate, 1);
    word((uint32_t)engine->reverb_level);
    for (unsigned i = 0; i < 2; ++i) {
        const ShipSoundTracking *t = &game.sound_geometry.tracking[i];
        bytes(&t->changed, 2); bytes(&t->camera_mode, 2); word(t->previous_handler != NULL);
        bytes(t->previous_position, 12); word(t->previous_position_tail);
    }
    for (unsigned i = 0; i < 32; ++i) {
        const VECTOR *v = &game.sound_geometry.positions[i];
        word((uint32_t)v->vx); word((uint32_t)v->vy); word((uint32_t)v->vz); word((uint32_t)v->pad);
    }
#define NATIVE_SCALAR(address, symbol, size) assert(sizeof symbol == size); bytes(&symbol, size);
#define NATIVE_TRACKING() \
    bytes(&race_camera_tracking, offsetof(CameraTracking, previous_velocity)); \
    word(64); word(8); word(32); /* Frozen retail grid-reset words. */ \
    bytes(race_camera_tracking.previous_velocity, sizeof race_camera_tracking.previous_velocity);
    STARTUP_SCALARS(NATIVE_SCALAR, NATIVE_TRACKING)
#undef NATIVE_TRACKING
#undef NATIVE_SCALAR
    word((uint32_t)racer_index(race_primary_racer)); word((uint32_t)racer_index(race_secondary_racer));
    word((uint32_t)racer_index(race_active_racer));
    assert(race_roster_entry == &game.entry);
    roster_record(&game.entry);
    word((uint32_t)game.music_toc_count); bytes(game.music_toc, (size_t)game.music_toc_count * 4);
    for (unsigned i = 0; i < race_racer_count; ++i) {
        const Racer *r = &race_racers[i];
        racer_prefix(r); bytes(&r->feedback, 0x18);
        word(r->engine_trail_bank != NULL); word(r->wingtip_trail_0 != NULL); word(r->wingtip_trail_1 != NULL);
        bytes(&r->destroyed, 2); retired(0x8a); word(r->drawenv_page_0 != NULL); word(r->drawenv_page_1 != NULL);
        bytes(&r->geom_offset_x, 8); word(256); bytes(&r->rival_arrow_frame, 12); retired(4);
        bytes(&r->route_icon_running, 0x10); bytes(r->lap_best_marks, 0x16); retired(2);
        word(r->camera != NULL); word(r->camera_transform != NULL); bytes(&r->camera_left, 4); retired_grid_halves();
        retired(4);
        word((uint32_t)r->pickup_blink_timer);
        word(r->f39c == (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown ? 1 : r->f39c ? 2 : 0);
    }
    const unsigned textures = (uint16_t)game.textures.count;
    word(textures);
    for (unsigned i = STARTUP_TEXTURES; i < textures; ++i) bytes(game.texture_table[i], sizeof(QuadTextureResource));
    for (unsigned i = 0; i < 92; ++i) {
        const SceneNodeEntry *e = &game.assets.entries[i];
        bytes(&e->reserved, 2); bytes(&e->unknown_06, 2);
    }
    bytes(game.random_entries, sizeof game.random_entries);
    const ShipStartupModels *m = &game.models;
    const uint16_t bases[7] = {m->texture_base, (uint16_t)m->pulse_base, m->pickup_base, m->random_base,
                               (uint16_t)m->position_base, game.assets.route_base, game.assets.droid_base};
    bytes(bases, sizeof bases);
    const QuadTextureResource *standalone[4] = {m->first, m->second, game.assets.route, game.assets.shadow};
    for (unsigned i = 0; i < 4; ++i) bytes(standalone[i], sizeof *standalone[i]);
}
static void boot_record(void)
{
    devices();
    for (unsigned i = 0; i < 32; ++i) word(Psyz_GteCtrlRead(i));
    bytes(game.host->display.display, sizeof game.host->display.display);
    const DRAWENV *envs[20];
    unsigned n = 0;
    for (unsigned i = 0; i < 2; ++i) envs[n++] = &game.host->display.overlay[i];
    for (unsigned i = 0; i < 2; ++i) envs[n++] = &game.host->display.background[i];
    for (unsigned i = 0; i < 12; ++i) envs[n++] = &game.host->display.strips_and_tiles[i];
    for (unsigned i = 0; i < 4; ++i) envs[n++] = &game.host->display.quadrants[i];
    for (unsigned i = 0; i < 20; ++i)
        draw_env((const uint8_t *)envs[i], (uint8_t)getlen(&envs[i]->dr_env), (const uint32_t *)envs[i]->dr_env.code);
    word((uint32_t)game.host->display.dither_enabled); word((uint32_t)game.host->display.dither_bits);
    sound_record(false);
    for (unsigned i = 0; i < 5; ++i) { word((uint32_t)game.movie_start[i]); word((uint32_t)game.movie_end[i]); }
    word((uint32_t)game.poll.delay); word((uint32_t)game.poll.counter);
    for (unsigned i = 0; i < 346; ++i) bytes(game.language.strings[i], strlen((char *)game.language.strings[i]) + 1);
}
static void frontend_record(void)
{
    _Static_assert(sizeof player_profile == PROFILE_BYTES && sizeof frontend_code_state == CODE_STATE_BYTES &&
                   sizeof race_cheat_flags == CHEAT_FLAG_BYTES, "frontend record sizes");
    bytes(&player_profile, PROFILE_BYTES);
    bytes(&frontend_code_state, CODE_STATE_BYTES);
    bytes(&race_cheat_flags, CHEAT_FLAG_BYTES);
    word(game.record_color);
}
static void assets_record(void)
{
    const ShipFrontendRuntime *front = &game.host->frontend;
    frontend_texture_vram();
    pad_state(front->pads, sizeof front->pads); pad_state(front->disconnected, sizeof front->disconnected);
    const uint32_t connected = front->connected;
    pad_state(&connected, 4); word((uint32_t)front->screen); word(game.race.base_textures);
    word((uint16_t)game.textures.count);
    for (unsigned i = 0; i < 218; ++i) bytes(front->textures[i], sizeof *front->textures[i]);
    bytes(front->icon, sizeof *front->icon);
    word((uint32_t)front->line_count);
    for (size_t i = 0; i < front->line_count; ++i) bytes(front->lines[i], strlen((const char *)front->lines[i]) + 1);
    for (unsigned i = 0; i < 6; ++i) bytes(front->controls + i * 18, 16);
    const Racer *racers[2] = {race_primary_racer, race_secondary_racer};
    for (unsigned i = 0; i < 2; ++i) {
        pad_state(racers[i]->pad_sample, 10); pad_state(&racers[i]->held_pad_buttons, 8);
    }
    for (unsigned i = 0; i < 15; ++i) bytes(&race_racers[i].local_view_slot, 1);
    roster_record(&game.entry);
}
static void init_record(void)
{
    const ShipFrontendRuntime *front = &game.host->frontend;
    const ShipFrontendCards *cards = &front->cards;
    bytes(&game.poll.calibration[0], 16); bytes(&game.poll.calibration[4], 16);
    word((uint32_t)front->presentation_mode); word(front->attract_phase); word(front->loaded);
    bytes(cards->previous, 8); bytes(cards->polls, 8);
    bytes(cards->scanned, 2); bytes(cards->overflow, 2);
    bytes(cards->flags, 4); bytes(cards->ready, 8);
    for (unsigned i = 0; i < 15; ++i) {
        const CardBlock *slot = &cards->slots[0][i];
        bytes(slot->code, 1); bytes(&slot->type, 1); bytes(slot->name, 1);
        bytes(slot->text, strlen(slot->text) + 1); bytes(&slot->flag, 1);
        word((uint32_t)race_racers[i].flags_0c); word((uint32_t)race_racers[i].previous_control_flags);
        bytes(&race_racers[i].held_pad_buttons, 6);
    }
    sound_record(true);
}
static void poll_record(void)
{
    const ShipFrontendRuntime *front = &game.host->frontend;
    frontend_record();
    bytes(game.session.player_names, sizeof game.session.player_names);
    word((uint32_t)race_primary_racer_index); word((uint32_t)racer_index(race_primary_racer));
    word((uint32_t)racer_index(race_secondary_racer));
    word(front->input_active); word(game.session.input_pending); word(game.session.input_latched); word(game.session.menu_input);
    for (unsigned i = 0; i < 15; ++i) {
        const Racer *racer = &race_racers[i];
        word((uint32_t)racer->flags_0c); word((uint32_t)racer->pressed_control_flags);
        word((uint32_t)racer->previous_control_flags); word((uint32_t)racer->recording_suppressed_actions);
        bytes(&racer->control_kind, 4); pad_state(racer->pad_sample, 10); pad_state(&racer->held_pad_buttons, 8);
    }
}
#include "frontend_music.inc"
#include "frontend_cards.inc"
#include "frontend_movies.inc"
#include "frontend_split.inc"

static void frontend_language_check(void)
{
    ShipPortSettings *s = &game.port_settings;
    ShipFrontendMenuPage *pages = game.host->frontend.pages;
    s->values.flags |= LINK_SETTINGS_LANGUAGE_OPTION | LINK_SETTINGS_FAST_MENU;
    s->values.input_devices |= LINK_INPUT_ACTION_MENU;
    s->page = SHIP_SETTINGS_GAME;
    ship_asset_put16(pages[11].title + 0x44, 39);
    pages[39].selected = 4;
    split_menu_frame(0, 0, 11);
    const LinkMenu *menu = &game.host->frame.menu_shown.menu;
    assert(menu->view == SHIP_MENU_SETTINGS + SHIP_SETTINGS_GAME);
    unsigned count = 0;
    while (count < LINK_MENU_TARGETS && menu->targets[count].w) ++count;
    assert(count >= 2);
    const unsigned tap = menu->view * 256 + count - 1; /* Language precedes Back. */
    split_menu_frame(0, tap, 11); /* Last menu row wraps to Deutsch. */
    assert(game.display_mode == 0 && s->game_row == count - 2);
    split_menu_frame(0, 0, 11);
    split_menu_frame(PAD_LEFT, 0, 11);
    assert(game.display_mode == SHIP_LANGUAGE_LIMIT - 1);

    for (unsigned i = 0; i < SHIP_LANGUAGE_ROWS; ++i) {
        s->changed = false;
        split_menu_frame(0, 0, 11);
        split_menu_frame(i ? PAD_RIGHT : PAD_CROSS, 0, 11);
        assert(s->page == SHIP_SETTINGS_GAME && s->game_row == count - 2 && s->changed);
        assert(game.display_mode == (int)(i < 5 ? i : i + 1));
        assert((s->values.flags & LINK_SETTINGS_LANGUAGE_MASK) == ((i + 1) << LINK_SETTINGS_LANGUAGE_SHIFT));
        assert(!strcmp((const char *)pages[3].items[0].retained, (const char *)game.language.strings[94]));
        assert(ship_asset_u16(pages[11].title + 0x44) == 39 && pages[39].selected == 4);
        /* Replays may resend the initial saved choice on the next frame. */
        s->values.flags &= ~LINK_SETTINGS_LANGUAGE_MASK;
        assert(!strcmp(ship_settings_title(&game, SHIP_SETTINGS_GAME), (const char *)game.language.strings[116]));
    }

    /* In pause only the two name rows precede Language. */
    ShipMenuInput input = {.selected = race_primary_racer, .analog = &game.session.input_pending,
                           .tap = (SHIP_MENU_PAUSE_SETTINGS + SHIP_SETTINGS_GAME) * 256 + 3};
    s->changed = false;
    ship_port_settings_input(&game, SHIP_SETTINGS_GAME, &input, true);
    assert(s->changed && game.display_mode == 0);
    assert((s->values.flags & LINK_SETTINGS_LANGUAGE_MASK) == (1u << LINK_SETTINGS_LANGUAGE_SHIFT));
    assert(game.host->loading.label == game.language.strings[168]);
}

static void frontend_video_check(void)
{
    ShipPortSettings *s = &game.port_settings;
    s->open = true;
    s->video_row = 0;
    s->changed = false;
    s->page = SHIP_SETTINGS_VIDEO;
    s->values = (LinkSettings){
        .flags = LINK_SETTINGS_ENABLED | LINK_SETTINGS_CATEGORIES | LINK_SETTINGS_VIDEO_V2 |
                 LINK_SETTINGS_SIM_RATE | LINK_SETTINGS_INPUT_LAG | LINK_SETTINGS_PRESENTATION |
                 LINK_SETTINGS_R_PROJECTION | LINK_SETTINGS_FAST_MENU,
        .input_devices = LINK_INPUT_MAPPINGS | LINK_INPUT_VIDEO_V3 | LINK_INPUT_ACTION_MENU,
        .draw_distance = 30000, .r_box_limit = 8, .video_preset = VIDEO_RIDICULOUS,
    };
    s->adapters.count = 1;
    split_menu_frame(0, 0, 11);
    const LinkMenu *menu = &game.host->frame.menu_shown.menu;
    const unsigned tap = menu->view << 8;
    assert(menu->view == SHIP_MENU_SETTINGS + SHIP_SETTINGS_VIDEO);
    assert(menu->targets[15].w && menu->targets[15].y + menu->targets[15].h < 213);
    split_menu_frame(0, LINK_MENU_CLICK | (tap + 12), 11);
    assert((s->values.flags & LINK_SETTINGS_SIM_MASK) == (2u << LINK_SETTINGS_SIM_SHIFT));
    split_menu_frame(0, LINK_MENU_REVERSE | (tap + 12), 11);
    assert(!(s->values.flags & LINK_SETTINGS_SIM_MASK));
    split_menu_frame(0, tap + 1, 11);
    split_menu_frame(PAD_RIGHT, 0, 11);
    assert(s->changed && s->values.video_preset == VIDEO_CLASSIC);
    split_menu_frame(0, 0, 11);
    s->values.video_preset |= VIDEO_HAS_CUSTOM;
    split_menu_frame(PAD_LEFT, 0, 11);
    assert(s->values.video_preset == (VIDEO_CUSTOM | VIDEO_HAS_CUSTOM));

    /* The focused simulation rate must survive F7 removing the R-only rows. */
    split_menu_frame(0, tap + 12, 11);
    s->values.flags &= ~LINK_SETTINGS_R_PROJECTION;
    s->values.flags |= LINK_SETTINGS_PRESENTATION_ORIGINAL;
    s->values.draw_distance = SCENE_DRAW_ORIGINAL;
    s->values.r_box_limit = 0;
    split_menu_frame(PAD_RIGHT, 0, 11);
    assert((s->values.flags & LINK_SETTINGS_SIM_MASK) == (2u << LINK_SETTINGS_SIM_SHIFT));
    split_menu_frame(0, 0, 11);
    split_menu_frame(PAD_LEFT, 0, 11);
    assert(!(s->values.flags & LINK_SETTINGS_SIM_MASK));
    split_menu_frame(0, 0, 11);
    split_menu_frame(PAD_RIGHT, 0, 11);
    assert(!menu->targets[4].w && !menu->targets[5].w && menu->targets[8].w && menu->targets[11].w);
    split_menu_frame(0, tap + 9, 11);
    s->changed = false;
    split_menu_frame(PAD_RIGHT, 0, 11);
    assert(s->changed && s->values.draw_distance == SCENE_DRAW_ALL);
    assert((s->values.flags & LINK_SETTINGS_SIM_MASK) == (2u << LINK_SETTINGS_SIM_SHIFT));
    /* Classic recordings from before the option keep their old navigation. */
    s->values.draw_distance = 0;
    split_menu_frame(0, tap + 12, 11);
    assert(!menu->targets[8].w);
    s->values.input_devices |= LINK_INPUT_SIM_LOCKED;
    s->changed = false;
    split_menu_frame(0, tap + 1, 11);
    assert(!menu->targets[0].w && !menu->targets[11].w && !s->changed);
    split_menu_frame(PAD_RIGHT, 0, 11);
    assert(s->values.flags & LINK_SETTINGS_INPUT_LAG_ORIGINAL); /* next enabled row */

    /* A single-renderer build must not offer presets requiring the other one. */
    s->values.input_devices &= ~LINK_INPUT_SIM_LOCKED;
    s->values.flags &= ~LINK_SETTINGS_PRESENTATION;
    s->values.video_preset = VIDEO_IMPROVED;
    split_menu_frame(0, tap + 1, 11);
    split_menu_frame(PAD_RIGHT, 0, 11);
    assert(!menu->targets[1].w && s->values.video_preset == VIDEO_CLASSIC);

    /* The old Game page keeps its last two adjustments before Back. */
    s->page = SHIP_SETTINGS_GAME;
    split_menu_frame(0, 0, 11);
    unsigned back = 0;
    while (back + 1 < LINK_MENU_TARGETS && menu->targets[back + 1].w) ++back;
    s->values.video_preset = 0;
    split_menu_frame(0, 0, 11);
    assert(back + 2 < LINK_MENU_TARGETS && menu->targets[back + 2].w);
    split_menu_frame(0, (menu->view << 8) + back + 2, 11);
    split_menu_frame(PAD_LEFT, 0, 11);
    assert(!(s->values.flags & LINK_SETTINGS_INPUT_LAG_ORIGINAL));

    s->page = SHIP_SETTINGS_MAP_1;
    s->row = 0;
    split_menu_frame(0, 0, 11);
    assert(menu->view & LINK_MENU_SCROLLABLE);
    const unsigned wheel = LINK_MENU_WHEEL | ((menu->view & 255) << 8);
    split_menu_frame(0, wheel | 1, 11);
    assert(menu->targets[0].w && !s->row);
    split_menu_frame(0, wheel | 2, 11);
    assert(!menu->targets[0].w && menu->targets[1].w && !s->input_command.op);
    split_menu_frame(0, wheel | 1, 11);
    assert(menu->targets[0].w && !s->input_command.op);
}

static void detached_action_step(unsigned phase, uint16_t held, uint32_t axes)
{
    ship_psyz_pad_input(0, true, held, axes, 0, false);
    if (phase) {
        ship_game_race_substep(&game, phase);
    } else {
        assert(ship_game_race_frame_input(&game));
        ship_game_race_frame_ships(&game);
    }
}

static void detached_actions_check(void)
{
    const unsigned index = race_primary_racer_index;
    Racer *racer = &race_racers[index];
    Ship *ship = &race_ships[index];
    CallbackRecord *weapons = game.assets.weapons;
    void (*const chase)(ViewCamera *, Racer *) = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_player;
    void (*const rear)(ViewCamera *, Racer *) = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_reverse;
    void (*const attached)(ViewCamera *, Racer *) = (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_attached;
    game.frontend_result = 0;
    game.entry.weapons_enabled = 0; /* only pickups set by the fixture */
    game.fixed_race = game.immediate_race_input = true;
    game.motion_step = (ShipMotionStep){4, 0};
    game.race.frame_clock = 8;
    race_countdown_state.halt = race_countdown_state.run_on = race_countdown_state.countdown_phase = 0;
    race_countdown_state.started = 2;
    racer->f39c = chase;
    ship->handler = ship_player_control;
    ship->flags = (ship->flags | 0x40) & ~0x10005u;
    ship->pickup = 13;
    for (unsigned i = 0; i < 15; ++i)
        if (i != index) race_ships[i].flags_ec |= 0x8000;

    ship_control_map_defaults(&game.controls);
    const uint16_t fire = game.controls.action[1][0][2];
    const uint16_t drop = game.controls.action[2][0][2];
    const uint16_t hyper = game.controls.action[6][0][2];
    const uint16_t reverse = game.controls.action[7][0][2];
    const uint32_t axes = 0x80808080u;
    const uint16_t view = PAD_SELECT;
    game.controls.action[0][0][2] = view; /* not the digital mapping */

    detached_action_step(0, 0, axes);
    const int32_t first_clock = game.race.frame_clock;
    detached_action_step(1, reverse, axes);
    assert(racer->f39c == rear);
    detached_action_step(2, 0, axes);
    assert(racer->f39c == chase);
    detached_action_step(3, fire | view, axes);
    assert(racer->f39c == attached && ship->pickup == 0);
    for (unsigned i = 0; i < 2; ++i)
        assert(weapons[i].callback == ship_missile_update && weapons[i].active > 0 && weapons[i].section);

    ship->pickup = 13;
    detached_action_step(0, fire | view, axes);
    assert(racer->f39c == attached && ship->pickup == 13);
    const int32_t second_clock = game.race.frame_clock;
    int32_t before = game.race.energy_fraction[index];
    detached_action_step(1, drop | hyper, axes);
    const int32_t boosted = game.race.energy_fraction[index];
    const int32_t boost_cost = boosted - before;
    assert(ship->pickup == 0 && boosted > before);
    ship->pickup = 13;
    detached_action_step(2, drop | hyper | PAD_START, axes);
    assert(ship->pickup == 13 && game.race.energy_fraction[index] == boosted);
    assert(race_countdown_state.halt == 1 && race_countdown_state.pause_owner == index && !race_countdown_state.run_on);
    detached_action_step(3, view | PAD_START, axes);
    assert(racer->f39c == attached);

    race_countdown_state.halt = 0; /* the menu resumed, with Start still held */
    detached_action_step(0, drop | hyper | PAD_START, axes);
    assert(!race_countdown_state.halt && ship->pickup == 13 && game.race.energy_fraction[index] == boosted);
    detached_action_step(1, drop | hyper | PAD_START, axes);
    assert(!race_countdown_state.halt && game.race.energy_fraction[index] - boosted == boost_cost);

    ship_weapons_reset(weapons, game.assets.entries, &game.race.four_reserved, game.race.targeted);
    game.immediate_race_input = false;
    game.race.playback_mode = 2;
    game.race.frame_clock = first_clock;
    game.race.replay.cursor = 0;
    racer->f39c = chase;
    ship->pickup = 13;
    detached_action_step(1, PAD_START, axes);
    detached_action_step(2, PAD_START, axes);
    detached_action_step(3, PAD_START, axes);
    assert(racer->f39c == chase && ship->pickup == 0 && weapons[0].callback == ship_missile_update);

    game.race.frame_clock = second_clock;
    ship->pickup = 13;
    before = game.race.energy_fraction[index];
    detached_action_step(1, PAD_START, axes);
    assert(ship->pickup == 0 && game.race.energy_fraction[index] - before == boost_cost);
    detached_action_step(2, PAD_START, axes);
    detached_action_step(3, PAD_START, axes);
    assert(!race_countdown_state.halt); /* recording a pause did not put it in the replay */

    race_countdown_state.halt = 1;
    ship_game_race_frame_ships(&game);
    const VECTOR paused = ship->pos;
    detached_action_step(1, 0, axes);
    assert(ship->pos.vx == paused.vx && ship->pos.vy == paused.vy && ship->pos.vz == paused.vz);

    /* The final Tournament fade switches to loading before the race loop
     * returns. Let the first loading frame submit on that same boundary. */
    race_phase = 6;
    race_countdown_state.exit_timer = 1;
    ShipRaceTick tick;
    assert(!ship_game_race_frame(&game, &tick));
    assert(race_phase == 99 && !game.fixed_race && game.host->resources.loading);
    game.host->resources.callback();
    ship_frame_wait(&game.host->frame);
}

/* The first view has a single queue flush. Retail cleared the dirty flag
 * in the model when resolving its transform. The port resolves into a
 * separate matrix, so capture validity from that cache instead. */
static void transform_status(const ShipModelQueue *queue, int flushed, const TransformObject *transform)
{
    int16_t dirty = transform->transform_dirty;
    for (int i = 0; i < flushed; ++i) {
        if (queue->nodes[i]->transform != transform) continue;
        const MATRIX *projected = &queue->projected[i];
        assert(memcmp(projected, &(MATRIX){0}, sizeof *projected) != 0);
        dirty = 0;
    }
    bytes(&dirty, sizeof dirty);
}

int main(int argc, char **argv)
{
    assert(argc == 3 || argc == 5);
    const bool updates = strcmp(argv[1], "updates") == 0;
    const bool split_eliminator = strcmp(argv[1], "split-eliminator") == 0;
    const bool split_legacy = strcmp(argv[1], "split-legacy") == 0;
    const bool split = split_eliminator || split_legacy || strcmp(argv[1], "split") == 0;
    if (argc == 3 && split)
        test_assets_require("check-game-boot-split", (const char *const[]){
            "manifest.txt", "files/SCES_028.45", "files/WIPEOUT3/NFE.PB",
            split_legacy ? NULL : "files/WIPEOUT3/TRACKM01.PBP", NULL});
    if (argc == 3 && !split)
        test_assets_require("check-game-boot", (const char *const[]){"manifest.txt", "files/SCES_028.45", NULL});
    assert((out = fopen(argv[2], "wb")));
    capture_path = argv[2];
    const bool startup = strcmp(argv[1], "startup") == 0, frontend = strcmp(argv[1], "frontend") == 0;
    const bool pages = strcmp(argv[1], "pages") == 0;
    const bool assets = strcmp(argv[1], "assets") == 0;
    const bool cards = strcmp(argv[1], "cards") == 0;
    const bool music = strcmp(argv[1], "music") == 0;
    const bool movies = strcmp(argv[1], "movies") == 0;
    entry_idle = strcmp(argv[1], "idle") == 0;
    menu_until = menu_target(argv[1]);
    entry_start = menu_until >= 0;
    const bool entry_menu = entry_idle || entry_start || strcmp(argv[1], "entry") == 0;
    pads_polled = entry_menu;
    const bool draw = entry_menu || strcmp(argv[1], "draw") == 0;
    const bool poll = draw || music || movies || strcmp(argv[1], "poll") == 0;
    const bool init = cards || poll || strcmp(argv[1], "init") == 0;
    if (entry_start) start_open();
    ship_psyz_pad_input(0, true, 0, 0, 0, false);
    ship_psyz_pad_input(1, split, 0, 0, 0, false);
#ifndef __EMSCRIPTEN__
    if (argc == 5 && strcmp(argv[3], "--image") == 0) {
        ShipDisc disc = {0};
        DiscImport job = {0};
        if (!disc_image_open(&job, argv[4], &disc)) {
            fprintf(stderr, "%s: %s\n", argv[4], job.error);
            return 1;
        }
        assert(ship_game_open_source(&game, &game_host, NULL, &disc));
    } else
#endif
    if (argc == 5) {
        assert(strcmp(argv[3], "--assets") == 0 && ship_game_open(&game, &game_host, argv[4]));
    } else {
        assert(ship_game_open(&game, &game_host, test_assets));
    }
    if (split) {
        game.port_settings.values.flags = LINK_SETTINGS_FAST_MENU | (3u << LINK_SETTINGS_LANGUAGE_SHIFT);
        game.port_settings.values.input_devices = LINK_INPUT_MAPPINGS;
        if (!split_legacy) {
            game.port_settings.values.flags |= LINK_SETTINGS_ENABLED | LINK_SETTINGS_GAME_MENU | LINK_SETTINGS_MENU_BACK;
            game.port_settings.values.input_devices |= LINK_INPUT_PLAYER_MENU;
        }
    }
    if (updates) game.port_settings.values.flags |= LINK_SETTINGS_GAME_MENU;
    if (music) frontend_music_disc(&game.playlist);
    ship_game_boot(&game, music ? 0x1234a5a5u : 0);
    if (split || updates) {
        ship_game_startup(&game);
        ship_game_frontend_open(&game);
        ship_game_frontend_begin(&game);
        ship_game_frontend_assets(&game);
        ship_game_frontend_finish(&game);
        if (updates) {
            ShipPortSettings *s = &game.port_settings;
            s->update = UPDATE_CONSENT;
            split_menu_frame(0, 0, 1); /* language selection still owns the first frame */
            assert(game.host->frame.menu_shown.menu.view != SHIP_MENU_UPDATE);
            split_menu_tap(SHIP_LANGUAGE_ROWS - 1, 0);
            assert(game.display_mode == SHIP_LANGUAGE_LIMIT - 1 && s->changed);
            assert((s->values.flags & LINK_SETTINGS_LANGUAGE_MASK) == (SHIP_LANGUAGE_ROWS << LINK_SETTINGS_LANGUAGE_SHIFT));
            s->changed = false;
            assert(game.host->frame.menu_shown.menu.view == SHIP_MENU_UPDATE);
            const int states[] = {UPDATE_CONSENT, UPDATE_CONSENT, UPDATE_DUE, 7, 7, UPDATE_FAILED};
            const unsigned choices[] = {0, 1, 0, 0, 1, 0};
            const unsigned commands[] = {LINK_UPDATE_DISABLE, LINK_UPDATE_ENABLE, LINK_UPDATE_CHECK,
                                         LINK_UPDATE_DISMISS, LINK_UPDATE_INSTALL, LINK_UPDATE_DISMISS};
            for (unsigned i = 0; i < sizeof states / sizeof *states; i++) {
                s->update = states[i];
                split_menu_frame(0, SHIP_MENU_UPDATE * 256 + choices[i] + 1, 0);
                assert(s->input_command.op == commands[i]);
            }
            s->update = 0;
            s->values.flags = LINK_SETTINGS_ENABLED | LINK_SETTINGS_CATEGORIES | LINK_SETTINGS_VIDEO_V2 |
                              LINK_SETTINGS_GAME_MENU | LINK_SETTINGS_UPDATE_OPTION;
            s->values.input_devices = LINK_INPUT_PLAYER_BRAKES;
            game.host->frontend.screen = 11;
            s->page = SHIP_SETTINGS_MISC;
            s->open = true;
            split_menu_frame(0, 0, 11);
            const LinkMenu *menu = &game.host->frame.menu_shown.menu;
            assert(menu->view == SHIP_MENU_SETTINGS + SHIP_SETTINGS_MISC);
            unsigned count = 0;
            while (count < LINK_MENU_TARGETS && menu->targets[count].w) ++count;
            assert(count >= 2);
            const unsigned toggle = menu->view * 256 + count - 1; /* row before Done */
            split_menu_frame(0, toggle, 11);
            assert(s->changed && (s->values.flags & LINK_SETTINGS_STARTUP_UPDATES));
            s->changed = false;
            split_menu_frame(0, toggle, 11);
            assert(s->changed && !(s->values.flags & LINK_SETTINGS_STARTUP_UPDATES));
            s->values.flags &= ~LINK_SETTINGS_UPDATE_OPTION;
            split_menu_frame(0, 0, 11);
            assert(menu->targets[count - 2].w && !menu->targets[count - 1].w);
            frontend_language_check();
            /* Rumble is the row before Done, and only for a gamepad with motors. */
            s->values.input_devices = LINK_INPUT_PLAYER_BRAKES | LINK_INPUT_MAPPINGS | LINK_INPUT_ADAPTIVE_PORTS;
            s->page = SHIP_SETTINGS_ACTION_PORT_2;
            s->open = true;
            s->input_menu.port_features = LINK_PORT_RUMBLE | LINK_PORT_RUMBLE_ON;
            split_menu_frame(0, 0, 11);
            assert(menu->view == SHIP_MENU_SETTINGS + SHIP_SETTINGS_ACTION_PORT_2);
            for (count = 0; count < LINK_MENU_TARGETS && menu->targets[count].w;) ++count;
            s->input_menu.port_features = LINK_PORT_RUMBLE << 1 | LINK_PORT_RUMBLE_ON << 1;
            split_menu_frame(0, 0, 11);
            assert(menu->targets[count].w && !menu->targets[count + 1].w);
            for (unsigned on = 0; on < 2; on++) {
                s->changed = false;
                split_menu_frame(0, menu->view * 256 + count, 11);
                assert(s->input_command.op == LINK_RUMBLE_SET && s->input_command.port == 1 &&
                       s->input_command.value == on && !s->changed);
                s->input_command = (LinkInputCommand){0};
                s->input_menu.port_features ^= LINK_PORT_RUMBLE_ON << 1;
            }
            frontend_video_check();
        } else if (split_legacy) split_menu_legacy_check();
        else split_menu_check(split_eliminator);
        ship_game_close(&game);
        return fclose(out) != 0;
    }
    if (startup || frontend || pages || assets || init) ship_game_startup(&game);
    if (frontend || pages || assets || init) ship_game_frontend_open(&game);
    if (pages || assets || init) {
        ship_game_frontend_begin(&game);
        if (assets || init) ship_game_frontend_assets(&game);
        if (init) ship_game_frontend_finish(&game);
        if (poll) ship_game_frontend_poll(&game);
        if (entry_menu) {
            unsigned count = 0;
            int32_t clocks[2] = {0, 0};
            assert((frames = tmpfile()) && (displays = tmpfile()));
            const int32_t until = entry_start ? menu_until : 0;
            while (game.host->frontend.screen != until && !game.session.quit) {
                assert(count < 1024 && start_frames < 1024);
                const ShipFrontendRuntime *front = &game.host->frontend;
                const int32_t screen = front->screen;
                FILE *final = out;
                out = frames;
                ship_game_frontend_draw(&game);
                const uint32_t cursor = (uint32_t)(game.host->frame.primitive_base + game.host->frame.primitive_count);
                uint16_t pad;
                if (screen == 1) {
                    if (!entry_start) {
                        word((uint16_t)front->pages[1].selected); word(front->fade); word(cursor);
                        bytes(front->splash_blink, 2); bytes(front->link_blink, 2);
                        word((uint32_t)front->scene_flags); word((uint32_t)front->card_flags);
                    }
                    clocks[0] = clocks[1]; clocks[1] = front->clock;
                    ++count;
                    pad = entry_start ? start_pad(1) : entry_pad(count, front->pages[1].selected);
                } else {
                    assert(entry_start);
                    start_record(screen, front->pages[screen].selected, front->fade, cursor, front->splash_blink,
                                 front->scene_flags, front->card_flags, front->dialog, front->clock,
                                 front->attract_deadline, game.host->frame.color);
                    pad = start_pad((uint32_t)screen);
                }
                ship_psyz_pad_input(0, true, pad, 0, 0, false);
                ship_game_frontend_input(&game);
                out = displays;
                ship_game_frontend_present(&game);
                if (screen != 1 || !entry_start) {
                    const RECT *shown = &game.host->presentation.display->display[game.host->presentation.page].disp;
                    buffer_record((const int16_t[4]){shown->x, shown->y, shown->w, shown->h});
                }
                out = final;
                if (!game.session.quit) ship_game_frontend_poll(&game);
            }
            if (entry_idle) idle_record(clocks, game.host->frontend.idle_deadline, count);
            printf("native %s: %u language frames, %u start-screen frames\n", argv[1], count, start_frames);
        }
        if (draw && menu_until < 44) {
            ship_game_frontend_draw(&game);
            ship_frame_draw(&game.host->presentation, -1);
            ship_frame_present(&game.host->presentation, &game.host->resources.loading);
        }
        const ShipFrontendRuntime *front = &game.host->frontend;
        if (menu_until >= 44) {
            uint32_t effect_scratch[3];
            int flushed = 0;
            if (menu_until >= 45) ship_game_frontend_end(&game);
            if (menu_until >= 46) ship_game_race_resources(&game);
            if (menu_until >= 47) {
                ship_game_race_build(&game);
                if (menu_until >= 48) {
                    ship_game_race_trails(&game);
                    ship_circuit_fix_visibility(&game.race.circuit);
                    ship_circuit_clear_marks(&game.race.circuit.circuit);
                    if (menu_until >= 49) ship_game_race_begin(&game);
                    if (menu_until >= 50) ship_game_race_scene(&game);
                    if (menu_until >= 51) ship_game_race_setup(&game);
                    if (menu_until >= 52) ship_game_race_restart(&game, game.frontend_result, ship_game_race_clock(&game));
                    if (!strcmp(argv[1], "detached-actions")) {
                        detached_actions_check();
                        ship_game_close(&game);
                        return fclose(out) != 0;
                    }
                    if (menu_until >= 53) ship_game_race_frame_input(&game);
                    if (menu_until >= 54) ship_game_race_frame_ships(&game);
                    if (menu_until >= 55) ship_game_race_frame_progress(&game, ship_game_race_clock(&game));
                    if (menu_until >= 56) {
                        if (ship_game_race_frame_finish(&game)) ship_game_trial_save(&game);
                        ship_game_race_event_time(&game, ship_game_race_clock(&game));
                    }
                    if (menu_until >= 57) ship_game_race_frame_post(&game);
                    if (menu_until >= 58) ship_game_race_frame_effects(&game);
                    if (menu_until >= 59) {
                        ship_game_race_frame_world(&game);
                        ship_game_race_publish_world(&game);
                    }
                    if (menu_until >= 60) {
                        if (ship_game_race_frame_feedback(&game, game.host->controller.actuators) != SHIP_RACE_STAY) abort();
                        for (int32_t i = 0; i < race_racer_count; ++i) {
                            if (race_racers[i].local_view_slot == 0) continue;
                            ship_game_race_view_begin(&game);
                            ShipRaceSnapshot snapshot;
                            if (menu_until >= 61) {
                                ship_game_race_view_menu(&game);
                                ship_game_race_select_view(&game, i);
                                ship_game_race_project_view(&game, i);
                            }
                            if (menu_until >= 62) {
                                ship_game_visit_world(&game.race.circuit, &game.race.visibility, race_racers[i].camera,
                                                      &ship_game_world_storage, &snapshot.world);
                                ship_game_draw_world(&game.host->game_renderer, &snapshot.world);
                            }
                            if (menu_until >= 63) {
                                ship_game_race_update_hud(&game, i, &snapshot.hud);
                                ship_game_race_draw_hud(&game, i, &snapshot.hud);
                            }
                            if (menu_until >= 64) {
                                const ShipEnginePair engines = ship_game_race_update_ships(&game, i, &snapshot.fleet);
                                ship_game_race_draw_ships(&game, i, &snapshot.fleet);
                                ship_game_race_engine_sound(&game, i, engines);
                            }
                            if (menu_until >= 65) ship_game_race_view_shadows(&game, &snapshot.fleet);
                            if (menu_until >= 66) {
                                ship_game_race_update_rings(&game, i, &snapshot.trails);
                                ship_game_race_draw_rings(&game, i, game.race.first_view, &snapshot.trails);
                            }
                            if (menu_until >= 67) {
                                snapshot.controller = ship_game_race_update_controller(&game, i);
                                ship_game_race_draw_controller(&game, i, snapshot.controller);
                                ship_game_race_update_birds(&game, &snapshot.effects);
                                ship_game_race_draw_birds(&game, &snapshot.effects);
                                ShipOutputSample outputs;
                                ship_output_sample(&outputs, &game.race.outputs, race_active_racer,
                                                   game.host->game_renderer.frame, NULL);
                                ship_output_render(&outputs, &game.race.visual->effects, game.race.active_camera);
                            }
                            if (menu_until >= 68) {
                                view_effects_rgb_untouched = game.race.visual->model_queue.count <= 49 &&
                                    (race_split_screen || (game.entry.track_id != 4 && game.entry.track_id != 6));
                                for (unsigned j = 0; j < 30; ++j)
                                    if (game.assets.weapons[j].active > 0) view_effects_rgb_untouched = false;
                                for (unsigned j = 0; j < 4; ++j)
                                    if (game.race.spawn.records[j].life > 0) view_effects_rgb_untouched = false;
                                for (unsigned j = 0; j < 255; ++j)
                                    if (game.race.event_records->records[j].active) view_effects_rgb_untouched = false;
                                for (unsigned j = 0; j < 31; ++j)
                                    if (game.race.particles.records[j].body.active) view_effects_rgb_untouched = false;
                                ship_game_race_update_droid(&game);
                                ship_game_race_draw_droid(&game);
                                ship_game_race_update_notifies(&game, &snapshot.notify);
                                ship_game_race_draw_notifies(&game, &snapshot.notify);
                                ship_game_race_update_effects(&game, &snapshot.effects);
                                ship_game_race_draw_effects(&game, &snapshot.effects);
                            }
                            if (menu_until >= 69) {
                                view_effects_rgb_untouched &= game.race.visual->model_queue.count <= 49;
                                ship_game_race_update_trails(&game, &snapshot.trails);
                                ship_game_race_draw_trails(&game, &snapshot.trails);
                            }
                            if (menu_until >= 70) {
                                const int32_t scripts = game.race.events.states && game.race.animations.count > 0
                                    ? game.race.animations.count : 0;
                                view_effects_rgb_untouched &=
                                    game.race.visual->model_queue.count + 3 + scripts <= 64;
                                ship_game_race_update_tail(&game, i, &snapshot.effects);
                                ship_game_race_draw_tail(&game, i, &snapshot.effects);
                            }
                            if (menu_until >= 71) {
                                /* Retail observes these shared words on entry to the
                                 * billboard pass, before queued models reuse them. */
                                memcpy(effect_scratch, game.race.visual->effects.scratch, sizeof effect_scratch);
                                /* Projection, CPU clipping colors and sky preserve RGB.
                                 * Any transient billboard fade remains strict. */
                                view_effects_rgb_untouched &=
                                    game.race.billboards.count <= game.race.billboards.loaded;
                                if (menu_until >= 72)
                                    view_effects_rgb_untouched &= !game.sound.voice_callbacks_enabled;
                                flushed = game.race.visual->model_queue.count;
                                ship_game_race_update_flush(&game, &snapshot.effects);
                                ship_game_race_draw_flush(&game, &snapshot.effects);
                            }
                            if (menu_until >= 72) {
                                const unsigned page = game.host->presentation.page;
                                const int draw = game.host->frame.head;
                                assert(game.race.first_view);
                                ship_game_race_view_submit(&game, i);
                                assert(!game.race.first_view);
                                /* The flip can retire on a later field. Check what
                                 * was submitted, not the preceding scanout. */
                                const int flip = game.host->frame.head;
                                assert(flip != draw && game.host->frame.commands[draw].draw == game.host->renderer.ot + 1073);
                                assert(!ship_game_race_frame_end(&game));
                                assert(game.host->presentation.page == (page ^ 1));
                                assert(game.host->frame.head != flip && game.host->frame.commands[flip].kind == -1);
                                assert(game.host->frame.commands[flip].display == &game.host->display.display[game.host->presentation.page]);
                            }
                            break;
                        }
                    }
                }
                const ShipGameRace *race = &game.race;
                const ShipCircuitResources *resources = &race->circuit;
                const Circuit *circuit = &resources->circuit;
                word((uint32_t)circuit->section_count); word((uint32_t)resources->route_count);
                word((uint32_t)resources->main_route_count); word((uint16_t)resources->lap_length);
                word((uint32_t)resources->origin_route);
                for (int i = 0; i < resources->route_count; ++i) {
                    bytes(&race->laps[i].pos, 2); bytes(&race->laps[i].x, 12);
                }
                bytes(circuit->faces, (size_t)circuit->face_count * sizeof *circuit->faces);
                for (int i = 0; i < circuit->section_count; ++i) {
                    bytes(&circuit->sections[i].route, 2); bytes(&circuit->sections[i].flags, 1);
                }
                for (int i = 0; i < 15; ++i) {
                    const Ship *ship = &race_ships[i];
                    grid_ship_record((const uint8_t *)ship, (const uint8_t *)&ship->flags,
                        ship->section ? (uint32_t)(ship->section - circuit->sections) : UINT32_MAX,
                        ship->last_section ? (uint32_t)(ship->last_section - circuit->sections) : UINT32_MAX);
                    const Racer *racer = &race_racers[i];
                    racer_prefix(racer); bytes(&racer->feedback, 0x18);
                }
                bytes(race->grid_order, (size_t)game.entry.entrant_count * 2);
                word((uint32_t)(race->camera.section - circuit->sections));
                bytes(race->camera.rot, 6); bytes(race->camera.lag, 6); bytes(&race->camera.flag_1c, 1);
                bytes(&race->camera.object->x, 12);
                if (menu_until >= 48) {
                    _Static_assert(sizeof(RacerResetBlock) == 508 && offsetof(RacerResetEntry, flag) == 68,
                        "trail reset scalar layout");
                    word((uint32_t)race->trail_count);
                    bytes(race->visual->glow.history, race_racer_count * sizeof *race->visual->glow.history);
                    bytes(race->trail_pairs, race_racer_count * sizeof *race->trail_pairs);
                    for (unsigned i = 0; i < race_racer_count; ++i) {
                        trail_reset_record(race_racers[i].wingtip_trail_0, (unsigned)race->trail_count);
                        trail_reset_record(race_racers[i].wingtip_trail_1, (unsigned)race->trail_count);
                    }
                    for (unsigned i = 0; i < 15; ++i)
                        trail_reset_record(&race_racers[race_primary_racer_index].engine_trail_bank[i], (unsigned)race->trail_count);
                    for (unsigned i = 0; i < 15; ++i) {
                        const ObjectHeader *model = &race->visual->trail_models[i];
                        bytes(model->list.name, sizeof "Trail"); word(model->list.vertex_count);
                        word((uint16_t)model->list.count); word((uint32_t)model->list.xz_radius);
                        const uint8_t *quad = (const uint8_t *)model->list.records;
                        for (int j = 0; j < model->list.count; ++j, quad += 24) {
                            bytes(quad, 2); bytes(quad + 4, 4);
                            for (unsigned v = 0; v < 4; ++v) bytes(quad + 8 + v * 4, 3);
                        }
                        word(model->transform->parent == (TransformObject *)(void *)race->camera.object);
                        word((uint32_t)model->transform->unknown_48); word((uint32_t)model->transform->unknown_4c);
                        word(model->next != NULL);
                    }
                    for (int i = 0; i < circuit->section_count; ++i) {
                        for (unsigned side = 0; side < 3; ++side)
                            word((uint32_t)(circuit->sections[i].visibility_lists[side] - resources->visibility));
                        bytes(&circuit->sections[i].wave_mark, 1);
                    }
                }
                if (menu_until >= 49) {
                    bytes(race->pickup_thresholds, sizeof race->pickup_thresholds); bytes(&race->pickup_profile, 1);
                    word((uint32_t)race_replay_target_index); word(game.random_master); word((uint32_t)game.random_pickup);
                    for (unsigned slot = 0; slot < 4; ++slot) {
                        bytes(&race->spawn.records[slot], 24);
                        for (unsigned bank = 0; bank < 3; ++bank)
                            for (unsigned buffer = 0; buffer < 3; ++buffer) {
                                const POLY_FT4 *packet = &race->spawn.packets[bank][slot][buffer];
                                spawn_packet_record(&packet->r0, (uint32_t)getlen(packet), bank);
                            }
                    }
                    for (unsigned i = 0; i < 15; ++i) {
                        const Racer *racer = &race_racers[i];
                        const ShipDroid *droid = &racer->droid;
                        racer_prefix(racer); bytes(&racer->remote, offsetof(Recording, bits));
                        word(droid->handler == (void (*)(void))ship_droid_update ? 1 : droid->handler ? 2 : 0);
                        bytes(&droid->state, 1);
                        if (!droid->handler) continue;
                        word(droid->section != NULL); bytes(&droid->pos.vx, 12);
                        bytes(droid->vel, 12); bytes(droid->push, 12); bytes(&droid->yaw, 8);
                        retired(4); bytes(&droid->height, 2);
                        bytes(&droid->timer, 2); retired(2);
                        const ObjectHeader *model = racer->droid_model;
                        bytes(model->list.name, 16); word(model->list.vertex_count); word((uint16_t)model->list.count);
                        word((uint32_t)model->list.xz_radius); word(model->next != NULL);
                        bytes(model->transform, 18); bytes(&model->transform->local_tx, 12);
                        word((uint32_t)model->transform->unknown_48); word((uint32_t)model->transform->unknown_4c);
                    }
                    bytes(game.droid.active, sizeof game.droid.active); bytes(game.droid.pos, sizeof game.droid.pos);
                    bytes(game.droid.last, sizeof game.droid.last); bytes(game.droid.counter, sizeof game.droid.counter);
                }
                if (menu_until >= 50) {
                    const ShipDebrisEffects *debris = &race->debris;
                    bytes(&game.entry.track_id, 1); word(debris->trails_enabled);
                    word((uint32_t)debris->debris.mask); word((uint32_t)debris->debris.index);
                    word(0); /* Retired retail +0x08, cleared by the debris init. */
                    for (unsigned i = 0; i < 127 * 3; ++i) {
                        word((uint32_t)getlen(&debris->lines[i])); bytes(&debris->lines[i].r0 + 3, 1);
                    }
                    for (unsigned i = 0; i < 128; ++i) {
                        bytes(&debris->debris.records[i].lifecycle[0], 1);
                        bytes(&debris->debris.records[i].lifecycle[2], 1);
                    }
                    word((uint32_t)debris->trails.mask); word((uint32_t)debris->trails.index);
                    for (unsigned i = 0; i < 31 * 3; ++i) {
                        word((uint32_t)getlen(&debris->trail_lines[i])); bytes(&debris->trail_lines[i].r0 + 3, 1);
                    }
                    for (unsigned i = 0; i < 31 * 2; ++i) {
                        bytes(&debris->trails.records[i].lifecycle[0], 1);
                        bytes(&debris->trails.records[i].lifecycle[2], 1);
                    }
                    word(race->event_records->index);
                    for (unsigned i = 0; i < 255; ++i) bytes(&race->event_records->records[i].active, 1);
                    word(race->particles.records[0].slot_prefix);
                    for (unsigned i = 0; i < 31; ++i) bytes(&race->particles.records[i].body.active, 1);
                    for (unsigned i = 0; i < 24; ++i)
                        ft4_texture_record(&race->particles.templates[i].r0, (uint32_t)getlen(&race->particles.templates[i]));
                    const unsigned count = race->models.slots[3 * race_primary_racer_index].model->list.vertex_count;
                    word(count); bytes(race->trail_order, count * 2); bytes(race->trail_spans, count);
                }
                if (menu_until >= 51) {
                    const ShipBirds *birds = &race->birds;
                    word((uint32_t)birds->gull_count); word((uint32_t)birds->bbird_count);
                    word((uint32_t)birds->count); word((uint32_t)cosmetic_random);
                    for (int32_t i = 0; i < birds->count; ++i) {
                        const BirdEntry *entry = &birds->entries[i];
                        _Static_assert(offsetof(BirdEntry, unknown_b8) + 4 - offsetof(BirdEntry, x) == 0x9c &&
                                       offsetof(BirdEntry, section) == 0x18, "bird scalar layout");
                        bird_record((const uint8_t *)entry,
                            entry->section ? (uint32_t)(entry->section - circuit->sections) : UINT32_MAX,
                            entry->face ? (uint32_t)(entry->face - circuit->faces) : UINT32_MAX,
                            (const uint8_t *)&entry->x,
                            entry->wing_frames == &birds->gull_frames ? 1 : entry->wing_frames == &birds->bbird_frames ? 2 : 0);
                    }
                    for (unsigned i = 0; i < SHIP_BIRD_SETUPS; ++i) {
                        const BirdSetup *setup = &birds->setups[i];
                        bytes(setup, 4); bytes(&setup->selector, 1);
                        word(setup->section ? (uint32_t)(setup->section - circuit->sections) : UINT32_MAX);
                    }
                    for (int32_t i = 0; i < birds->gull_count + birds->bbird_count; ++i) {
                        const ObjectHeader *model = i < birds->gull_count ? birds->gull_models[i]
                                                                           : birds->bbird_models[i - birds->gull_count];
                        name_record(model->list.name); word(model->list.vertex_count); word((uint16_t)model->list.count);
                    }
                    if (birds->gull_count) bytes(&birds->gull_frames, sizeof birds->gull_frames);
                    if (birds->bbird_count) bytes(&birds->bbird_frames, sizeof birds->bbird_frames);
                    for (unsigned i = 45; i < 92; ++i) {
                        const SceneNodeEntry *entry = &game.assets.entries[i];
                        word(entry->reserved); word((uint16_t)entry->unknown_06); word(entry->node != NULL);
                        if (!entry->node) continue;
                        bytes(entry->node->list.name, 16); word(entry->node->list.vertex_count);
                        word((uint16_t)entry->node->list.count);
                        word(entry->node->transform->parent == (TransformObject *)(void *)race->camera.object);
                    }
                    bytes(race->visual->banks, sizeof race->visual->banks);
                    word((uint32_t)game.host->frame.count);
                    for (unsigned b = 0; b < 2; ++b) {
                        for (unsigned i = 0; i < 750; ++i) {
                            word((uint32_t)getlen(&game.host->frame.buffers[b].quads[i])); bytes(&game.host->frame.buffers[b].quads[i].code, 1);
                        }
                        for (unsigned i = 0; i < 190; ++i) {
                            word((uint32_t)getlen(&game.host->frame.buffers[b].triangles[i])); bytes(&game.host->frame.buffers[b].triangles[i].code, 1);
                        }
                    }
                    word((uint32_t)race->outputs.count);
                    word(race->outputs.section ? (uint32_t)(race->outputs.section - circuit->sections) : UINT32_MAX);
                    bytes(&race_speed_class.camera_routes_enabled, 1);
                    uint32_t slots[CONFIG_SLOTS];
                    const ShipCircuitRoutes *routes = &race->routes;
                    slots[0] = routes->entry_index ? (uint32_t)(routes->entry_index - race->config) : UINT32_MAX;
                    slots[1] = routes->entry ? (uint32_t)((routes->entry - race->config_entries) / 0xe8) : UINT32_MAX;
                    Section *const *route_slots[66];
                    for (unsigned v = 0; v < 32; ++v)
                        for (unsigned j = 0; j < 2; ++j) route_slots[v * 2 + j] = &routes->routes[v][j];
                    route_slots[64] = &routes->start; route_slots[65] = &routes->current;
                    for (unsigned s = 0; s < 66; ++s) {
                        const unsigned offset = s < 64 ? 0x6c + s / 2 * 0x30 + s % 2 * 4 : 0x664 + (s - 64) * 4;
                        const Section *section = *route_slots[s];
                        if (section) slots[2 + s] = (uint32_t)(section - circuit->sections);
                        else memcpy(&slots[2 + s], race->config + offset, 4);
                    }
                    config_record(race->config, slots);
                    word((uint32_t)game.host->resources.loading);
                    for (unsigned i = 0; i < 3; ++i) bytes(game.host->frame.masks[i].code, 8);
                    word((uint32_t)game.clip_width); word((uint32_t)game.clip_height); word((uint32_t)game.random_query);
                    word((uint32_t)game.host->display.dither_enabled); word((uint32_t)game.host->display.dither_bits);
                }
                if (menu_until >= 52) {
                    const CountdownState *countdown = &race_countdown_state;
                    bytes(&countdown->countdown_phase, 1); bytes(&countdown->started, 3);
                    bytes(&countdown->run_on, 2); bytes(&countdown->countdown, 2);
                    bytes(&countdown->exit_timer, 1);
                    /* The poll clock's absolute baseline counts frontend/loading VBlanks
                     * (retail and native loads differ in timing); the race reads
                     * it relative to previous_clock. Devices at this point hold loading-screen
                     * frames and SPU playback/reverb advanced by load time, so race frames
                     * compare them instead. */
                    const ShipRaceTiming *timing = &race->timing;
                    word((uint32_t)(timing->clock - timing->previous_clock));
                    word((uint32_t)timing->ticks); word((uint32_t)timing->auxiliary_clock);
                    word((uint32_t)race->frame_clock); word((uint32_t)race->unknown_d75c0);
                    bytes(&game.entry.race_menu_state, 2);
                    bytes(game.challenge.unknown_02, 15); bytes(&game.challenge.result, 2);
                    bytes(game.challenge_scores, 15 * 4); bytes(game.challenge_tallies, 30);
                    const ShipSoundEngine *engine = &game.sound_engine;
                    bytes(engine->pulse, 4); bytes(&engine->active, 1); bytes(&engine->reverb_gate, 1);
                    word((uint32_t)engine->reverb_level);
                    sound_record(false);
                    for (unsigned i = 0; i < 30; ++i) {
                        bytes(&game.assets.weapons[i].active, 2); bytes(&game.assets.weapons[i].kind, 1);
                    }
                    for (unsigned i = 0; i < 92; ++i) bytes(&game.assets.entries[i].reserved, 2);
                    bytes(&race->four_reserved, 1); bytes(race->targeted, 16); bytes(&race->type8, 1);
                    word(race->active_camera == &race->camera);
                    for (unsigned i = 0; i < 15; ++i) {
                        const Racer *racer = &race_racers[i];
                        bytes(&racer->checkpoint_time_remaining, 2); bytes(racer->checkpoint_bonus_last_laps, 6); bytes(&racer->f34c, 4);
                        bytes(&racer->lap_mark_flash_timer, 4); bytes(&racer->final_lap_flash_timer, 4); bytes(&racer->lap_banner_timer, 2);
                        word(camera_id((void (*)(void))racer->f39c));
                    }
                    bytes(race->wrecks, 60); bytes(race->energy_fraction, 60);
                    bytes(race->previous_energy, 60); bytes(race->energy, 60);
                    word((uint32_t)race->unknown_8f0ac); word((uint32_t)race->menu_page);
                    word((uint32_t)race->dim_value); word((uint32_t)race->fade_step);
                    word((uint32_t)race->fade_value); word((uint32_t)race->menu_state);
                    bytes(&race->replay_override, 1); bytes(&race->exit_pending, 1); bytes(&race->attract_idle_ticks, 2);
                    word(game.random_master); word((uint32_t)game.random_pickup); word((uint32_t)game.random_query);
                    word((uint32_t)race->recording_pending); bytes(&race->grid.active_count, 2);
                    word((uint32_t)race_replay_target_index); word((uint32_t)race->playback_mode);
                    word((uint32_t)race->section_marker_count);
                    for (int32_t i = 0; i < race->section_marker_count; ++i) {
                        word((uint32_t)race->section_markers[i].value); word((uint32_t)race->section_markers[i].timer);
                    }
                    const ShipAnimationAssets *animations = &race->animations;
                    word((uint16_t)animations->count); bytes(&event_updates_active, 1); bytes(&animations->pending, 1);
                    for (int32_t i = 0; i < animations->count; ++i) {
                        const EventScript *script = &animations->scripts[i];
                        const MATRIX *matrices[3] = {&script->matrix[0], &script->matrix[1], &script->base};
                        for (unsigned m = 0; m < 3; ++m) { bytes(matrices[m]->m, 18); bytes(matrices[m]->t, 12); }
                        bytes(script->active, 12); bytes(script->pos, 12); bytes(script->counter, 6);
                        bytes(script->last, 24);
                        if (!event_updates_active) continue;
                        const TransformObject *transform = ((const ObjectHeader *)script->obj)->transform;
                        bytes(transform, 18); bytes(&transform->local_tx, 12);
                    }
                    word((uint32_t)race->collision_mode);
                }
                if (menu_until >= 53) {
                    for (unsigned i = 0; i < 15; ++i) {
                        const Racer *racer = &race_racers[i];
                        racer_prefix(racer); bytes(&racer->feedback, 24);
                        bytes(&racer->recording, offsetof(Recording, bits));
                        const int32_t cursor = racer->recording.cursor;
                        const size_t written = cursor > 0 ? ((size_t)cursor + 15) / 16 * 2 : 0;
                        word((uint32_t)written);
                        if (written) bytes(racer->recording.bits, written);
                        word(camera_id((void (*)(void))racer->f39c)); word(camera_id((void (*)(void))racer->saved_f39c));
                    }
                    word((uint32_t)race->frame_clock); word((uint32_t)(race_active_racer - race_racers));
                    bytes(&race->speed_class, 1);
                    word((uint32_t)race->outputs.free_count); word((uint32_t)race->outputs.reusable_count);
                    if (race->outputs.free_count) bytes(race->outputs.free_indices, (size_t)race->outputs.free_count * 4);
                    if (race->outputs.reusable_count)
                        bytes(race->outputs.reusable_indices, (size_t)race->outputs.reusable_count * 4);
                    word(race->particles.free_count);
                    if (race->particles.free_count) bytes(race->particles.free_indices, race->particles.free_count * 4);
                    word((uint32_t)game.race.visual->hud_packets.point_count);
                    word((uint32_t)race->visual->effect_banks.tile); word((uint32_t)race->visual->effect_banks.dot);
                    word((uint32_t)race->visual->effect_banks.quad);
                    word((uint32_t)race->speed_scale); word((uint32_t)race->timing.ticks);
                    word((uint32_t)race->link_timeout); bytes(&game.session.input_pending, 1);
                    bytes(&game.session.input_latched, 1); bytes(&race->attract_idle_ticks, 2);
                    word((uint32_t)race->fade_step); word((uint32_t)race->fade_value);
                    bytes(&game.session.attract_shown, 1);
                    /* Not compared: the controller ring's read/publish indices count
                     * load-timed VBlanks (their speed_scale count is overridden on this
                     * first frame since ticks was -1), and 80137be4's music selection:
                     * its own random/track-mask state (801e14f8/80176274/8) advances once
                     * per frontend track pick, and those picks follow CD playback timing
                     * (I: track 6 at restart, picks 4; native: 3, picks 10). */
                }
                if (menu_until >= 54) {
                    word((uint32_t)race->collision_probes); word((uint32_t)race->start_timer);
                    bytes(race->wander, sizeof race->wander);
                    bytes(&race->grid.active_count, 2);
                    if (race->grid.active_count) bytes(race->active, (size_t)race->grid.active_count * sizeof *race->active);
                    for (unsigned i = 0; i < 15; ++i) {
                        const Ship *ship = &race_ships[i];
                        word(controller_id((void (*)(void))ship->handler));
                        /* The first frame runs start controllers: only active ships'
                         * orientation basis and movement magnitude are newly written.
                         * Physics acceleration/history scratch is not yet initialized. */
                        if (!(ship->flags_ec & 0x8000)) {
                            bytes(&ship->lateral_x, 12); bytes(ship->up_axis, 12);
                            bytes(&ship->update_displacement, 2);
                        }
                        const Racer *racer = &race_racers[i];
                        if (!racer->local_view_slot) continue;
                        bytes(&racer->camera_left, 4);
                        word(camera_id((void (*)(void))racer->f39c));
                        const ViewCamera *camera = racer->camera;
                        word((uint32_t)(camera->section - circuit->sections));
                        bytes(camera->rot, 6); bytes(camera->lag, 6); bytes(&camera->flag_1c, 1);
                        const TransformObject *object = (const TransformObject *)(void *)camera->object;
                        const TransformObject *rotation = (const TransformObject *)(void *)camera->object->rotation;
                        bytes(&object->local_tx, 12); bytes(rotation, 18); bytes(&rotation->transform_dirty, 2);
                    }
                    for (unsigned i = 0; i < 8; ++i) word(Psyz_GteCtrlRead(i));
                }
                if (menu_until >= 55) {
                    word(race->visibility.frame);
                    bytes(&race->visibility.directions[0], 2);
                    for (int i = 0; i < circuit->section_count; ++i)
                        word(circuit->sections[i].visibility_stamp);
                    word((uint32_t)race->timing.delta);
                    /* Same load-dependent absolute clock exclusion as restart:
                     * compare the easing stamp's age, not its frontend baseline. */
                    word((uint32_t)(race->timing.clock - race->timing.pulse_clock));
                    bytes(&race->timing.last_place, 2);
                    word((uint32_t)race->energy_display[race_primary_racer_index]);
                    for (unsigned i = 0; i < 15; ++i) bytes(&race_racers[i].place, 1);
                    for (unsigned i = 0; i < game.entry.entrant_count; ++i)
                        word((uint32_t)race_ships[race->grid_order[i]].camera_distance_sq);
                }
                if (menu_until >= 56) {
                    word((uint32_t)race->event_clock.elapsed);
                    /* Event samples share the already documented load-dependent poll
                     * baseline; compare their age, while elapsed/step remain exact. */
                    word((uint32_t)(race->event_clock.sample - race->event_clock.previous));
                    word((uint32_t)race->event_clock.step);
                    word((uint32_t)race->animations.timer); bytes(&race->animations.pending, 1);
                    bytes(&race->elimination_active, 1);
                }
                /* The indexed font pool follows the still load-dependent display
                 * buffer; its raw selector is excluded until race presentation.
                 * Existing initialized droid/ship/sound captures remain exact. */
                if (menu_until >= 57) bytes(&race->droid_clock, 2);
                if (menu_until >= 58) {
                    word((uint32_t)race->effects_update.progress);
                    word((uint32_t)race->effects_update.lightning);
                    word((uint32_t)race->effects_update.lightning_remaining);
                    for (unsigned i = 21; i <= 23; ++i) word(Psyz_GteCtrlRead(i));
                }
                if (menu_until >= 59) {
                    word((uint32_t)race->glow_level); word((uint32_t)race->glow_step);
                    word((uint32_t)race->glow_count);
                    for (int32_t i = 0; i < race->glow_count; ++i) {
                        bytes(race->glow_faces[i]->tint_bytes, 3);
                        bytes(race->glow_faces[i]->tint_bytes + 4, 3);
                    }
                }
                if (menu_until >= 60) {
                    bytes(game.host->controller.actuators, sizeof game.host->controller.actuators);
                    word((uint32_t)game.host->frame.index);
                    word((uint32_t)game.host->frame.primitive_count); word((uint32_t)game.host->frame.primitive_base);
                    word((uint32_t)game.race.visual->hud_packets.point_count);
                }
                if (menu_until >= 61) {
                    word((uint32_t)race->dim_step); bytes(&race->pause_initial, 1);
                    word((uint32_t)game.host->game_renderer.screen); word((uint32_t)game.host->game_renderer.aspect);
                    word((uint32_t)game.host->game_renderer.distance);
                    word((uint32_t)game.host->renderer.screen); word((uint32_t)game.host->renderer.near);
                    word((uint32_t)game.host->renderer.horizontal); word((uint32_t)game.host->renderer.vertical);
                    word(Psyz_GteCtrlRead(24)); word(Psyz_GteCtrlRead(25));
                    const OT_TYPE *packet = game.host->renderer.ot + (menu_until >= 62 ? 1073 : 0);
                    const unsigned page = game.host->presentation.page ^ (menu_until >= 72);
                    const DRAWENV *view = (page ? race_active_racer->drawenv_page_1 : race_active_racer->drawenv_page_0)->draw;
                    FILE *raw = race_gp0_open(argv[2], view->clip.y / 256);
                    for (unsigned links = 0;; ++links) {
                        assert(links < 12254);
                        const uint32_t length = getlen(packet);
                        if (length) {
                            const DRAWENV *environment =
                                packet == (const OT_TYPE *)&game.host->display.overlay[page].dr_env
                                    ? &game.host->display.overlay[page]
                                    : packet == (const OT_TYPE *)&view->dr_env ? view : NULL;
                            race_gp0_packet(raw, packet + 1, length, environment ? environment->clip.y / 256 : -1);
                        }
                        if (isendprim(packet)) break;
                        packet = nextPrim(packet);
                    }
                    word(0); /* End of actual pointer-free GP0 payloads at OT[0]. */
                    assert(!fclose(raw));
                }
                if (menu_until >= 62) {
                    word((uint32_t)resources->object_count);
                    for (size_t i = 0; i < resources->object_count; ++i) {
                        const TrackObject *object = resources->objects[i];
                        word(ship_track_object_stamp(object));
                        bytes(&object->view->x, 12);
                    }
                    word(Psyz_GteCtrlRead(31));
                }
                if (menu_until >= 63) {
                    word((uint32_t)race->hud_mode); word((uint32_t)game.text_shade);
                    word(race->visual->text_index);
                    bytes(game.hud.route_icon_blinks, sizeof game.hud.route_icon_blinks);
                    bytes(game.hud.energy_icon_blinks, sizeof game.hud.energy_icon_blinks);
                    bytes(game.hud.standing_flash_timers, sizeof game.hud.standing_flash_timers);
                    const POLY_FT4 *banks[] = {game.hud.quads->pickup_narrow_quads, game.hud.quads->rival_arrow_quads,
                                               game.hud.quads->route_icon_quads};
                    for (unsigned bank = 0; bank < 3; ++bank)
                        for (unsigned slot = 0; slot < 3; ++slot) {
                            const POLY_FT4 *packet = &banks[bank][slot];
                            word((uint32_t)getlen(packet));
                            /* Retained owner bytes are exact, not GP0-masked. */
                            bytes(&packet->r0, 36);
                        }
                }
                if (menu_until >= 64) {
                    bytes(race->models.phases, 15 * 2);
                    ObjectHeader *nodes[106];
                    unsigned node_count = 73;
                    memcpy(nodes, race->models.models, 42 * sizeof *nodes);
                    memcpy(nodes + 42, race->models.markers, 15 * sizeof *nodes);
                    memcpy(nodes + 57, race->models.pulses, 15 * sizeof *nodes);
                    nodes[72] = race->models.cockpit;
                    if (menu_until >= 67) {
                        assert(race->birds.gull_count <= 17 && race->birds.bbird_count <= 16);
                        for (unsigned i = 0; i < (unsigned)race->birds.gull_count; ++i)
                            nodes[node_count++] = race->birds.gull_models[i];
                        for (unsigned i = 0; i < (unsigned)race->birds.bbird_count; ++i)
                            nodes[node_count++] = race->birds.bbird_models[i];
                        word(node_count - 73);
                    }
                    for (unsigned i = 0; i < node_count; ++i) {
                        word(nodes[i] != NULL);
                        if (!nodes[i]) continue;
                        const TransformObject *transform = nodes[i]->transform;
                        bool drawn = false;
                        if (i >= 73)
                            for (int32_t q = 0; q < race->visual->model_queue.count; ++q)
                                if (race->visual->model_queue.nodes[q] == nodes[i]) drawn = true;
                        /* Only gull zero generates wing frames; untouched
                         * gull transforms are not initialized by allocation. */
                        const bool rotated = i < 73 || i == 73 ||
                            i >= 73 + (unsigned)race->birds.gull_count || drawn;
                        if (i >= 73) word(drawn);
                        if (rotated) bytes(transform, 18);
                        if (i < 73 || drawn) bytes(&transform->local_tx, 12);
                        if (rotated) transform_status(&race->visual->model_queue, flushed, transform);
                        if (i >= 73) {
                            word(transform->parent == (TransformObject *)(void *)race->camera.object);
                            word((uint32_t)transform->unknown_48); word((uint32_t)transform->unknown_4c);
                            bytes(nodes[i]->list.table, 48);
                            const uint8_t *records = (const uint8_t *)nodes[i]->list.records;
                            for (unsigned q = 0; q < 3; ++q) {
                                bytes(records + q * 12, 2); bytes(records + q * 12 + 4, 7);
                            }
                        }
                    }
                    for (unsigned i = 0; i < 42; ++i) {
                        const ShipRaceSlot *slot = &race->models.slots[i];
                        const MATRIX *matrices[] = {&slot->composed, &slot->local, &slot->world};
                        for (unsigned j = 0; j < 3; ++j) {
                            bytes(matrices[j]->m, 18); bytes(matrices[j]->t, 12);
                        }
                    }
                    word((uint32_t)race->visual->model_queue.count);
                    bytes(race->visual->model_queue.modes, 64); bytes(race->visual->model_queue.colors, 64 * 4);
                    for (unsigned i = 0; i < 64; ++i) {
                        const ObjectHeader *node = race->visual->model_queue.nodes[i];
                        uint32_t identity = node ? UINT32_MAX : 0;
                        if (node) for (unsigned j = 0; j < node_count; ++j)
                            if (node == nodes[j]) identity = j + 1;
                        if (node && menu_until >= 69)
                            for (unsigned j = 0; j < 15; ++j)
                                if (node == &race->visual->trail_models[j]) identity = 107 + j;
                        if (node && menu_until >= 70) {
                            for (unsigned j = 0; j < 3; ++j)
                                if (node == &race->route_models[j]) identity = 122 + j;
                            for (int32_t j = 0; j < race->animations.count; ++j)
                                if (node == race->animations.scripts[j].obj) {
                                    identity = 125 + (unsigned)j; break;
                                }
                        }
                        assert(identity != UINT32_MAX);
                        word(identity);
                    }
                    for (unsigned side = 0; side < 2; ++side)
                        for (unsigned i = 0; i < 16; ++i)
                            bytes(&race->ship_tips[side][i].vx, 12);
                    bytes(race->cockpit_offsets, 24); bytes(race->cockpit_color, 3);
                    int32_t view = 0;
                    while (!race_racers[view].local_view_slot) ++view;
                    const Ship *ship = &race_ships[view];
                    const unsigned masks = race_racers[view].local_view_slot == 1 ? 3 : 48;
                    const bool hull = (ship->flags & 0x10000) && ship->cls != 5 &&
                        (ship->view_mask & masks) == masks &&
                        race_racers[view].f39c !=
                        (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_reverse;
                    const unsigned vertices = hull ? nodes[72]->list.vertex_count + 1 : 0;
                    word(vertices);
                    for (unsigned i = 0; i < vertices; ++i) bytes(&race->visual->hull_workspace[i].vx, 6);
                    unsigned mesh_fades = 0;
                    if (menu_until >= 69) {
                        mesh_fades = (unsigned)race->visual->trail_quads;
                        const Racer *active = race_active_racer;
                        const unsigned index = active->ship_index;
                        const Ship *ship = &race_ships[index];
                        const bool oriented = active->f39c ==
                            (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown ||
                            active->f39c == (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_player ||
                            race->camera_blend.blend_flag;
                        if (race_countdown_state.countdown <= 0 && !race_split_screen && race->wrecks[index] == -1 &&
                            !(ship->flags & 0x10004) && oriented &&
                            (ship->view_mask & (race_racers[index].local_view_slot == 1 ? 1 : 16)))
                            mesh_fades += (unsigned)race->trail_count;
                    }
                    race_gte_record(&game.gte, race_racers[race_primary_racer_index].engine_trail_bank,
                                     race->outputs.records, (unsigned)race->outputs.count, mesh_fades);
                }
                if (menu_until >= 65)
                    for (unsigned i = 0; i < 15; ++i) {
                        const ShipShadow *shadow = &race->visual->shadows[i];
                        word((uint32_t)shadow->intensity);
                        for (unsigned bank = 0; bank < 3; ++bank)
                            for (unsigned j = 0; j < 16; ++j) {
                                const POLY_FT4 *packet = &shadow->quads[bank][j];
                                bytes(&packet->r0, 3);
                                ft4_texture_record(&packet->r0, (uint32_t)getlen(packet));
                            }
                    }
                if (menu_until >= 66) {
                    word((uint32_t)race->trail_shade);
                    bytes(race->trail_pairs, sizeof race->trail_pairs);
                    for (unsigned i = 0; i < 15; ++i)
                        trail_written_record(&race_racers[race_primary_racer_index].engine_trail_bank[i],
                                             (unsigned)race->trail_count, true);
                    for (unsigned i = 0; i < race_racer_count; ++i) {
                        trail_written_record(race_racers[i].wingtip_trail_0, (unsigned)race->trail_count, false);
                        trail_written_record(race_racers[i].wingtip_trail_1, (unsigned)race->trail_count, false);
                    }
                }
                if (menu_until >= 67) {
                    bytes(race->menu_columns, sizeof race->menu_columns);
                    bytes(race->menu_rows, sizeof race->menu_rows);
                    word((uint32_t)game.race.visual->hud_packets.point_count);
                    for (int32_t i = 0; i < game.race.visual->hud_packets.point_count; ++i) {
                        const TILE_1 *point = &game.race.visual->hud_packets.points[i][game.race.visual->hud_packets.buffer];
                        word((uint32_t)getlen(point)); bytes(&point->r0, 8);
                    }
                }
                if (menu_until >= 68) {
                    word((uint32_t)race->effect_aspect);
                    bytes(game.droid.pending, sizeof game.droid.pending);
                    bytes(&game.droid.flags, 1); word(0); /* Retired retail +0x70, cleared by the loader. */
                    const MATRIX *matrices[] = {&game.droid.matrix[0], &game.droid.matrix[1], &game.droid.base};
                    for (unsigned i = 0; i < 3; ++i) {
                        bytes(matrices[i]->m, 18); bytes(matrices[i]->t, 12);
                    }
                    const ObjectHeader *droid = game.droid.obj;
                    bytes(droid->transform, 18); bytes(&droid->transform->local_tx, 12);
                    transform_status(&race->visual->model_queue, flushed, droid->transform);
                    bytes(menu_until >= 71 ? effect_scratch : race->visual->effects.scratch, sizeof effect_scratch);
                }
                if (menu_until >= 69) {
                    word(race->visual->gouraud_quad_bytes); word((uint32_t)race->visual->trail_quads);
                    bytes(race->visual->glow.pixels, sizeof race->visual->glow.pixels);
                    const Racer *active = race_active_racer;
                    const unsigned mask = race_racers[active->ship_index].local_view_slot == 1 ? 1 : 16;
                    const bool oriented = active->f39c ==
                        (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_countdown ||
                        active->f39c == (void (*)(ViewCamera *, Racer *))(void (*)(void))ship_camera_player ||
                        race->camera_blend.blend_flag;
                    for (unsigned i = 0; i < 15; ++i) {
                        const Ship *ship = &race_ships[i];
                        const bool self = i == active->ship_index;
                        const bool called = race_countdown_state.countdown <= 0 && !race_split_screen &&
                            race->wrecks[i] == -1 && (!(ship->flags_ec & 0x10000) || self) &&
                            (ship->view_mask & mask) &&
                            (self ? !(ship->flags & 0x10004) : (ship->view_mask & (mask << 1)));
                        const ObjectHeader *model = &race->visual->trail_models[i];
                        trail_mesh_record(&race_racers[race_primary_racer_index].engine_trail_bank[i],
                            (unsigned)race->trail_count, called, self && oriented,
                            model->list.table, model->transform, model->list.records);
                    }
                }
                if (menu_until >= 70) {
                    for (unsigned i = 0; i < 15; ++i) lock_on_record(&race->visual->locks[i]);
                    word(race->events.states != NULL);
                    if (race->events.states)
                        for (int32_t i = 0; i < race->animations.count; ++i) {
                            const ShipEventRenderState *state = &race->events.states[i];
                            bytes(&state->index, 4); word(state->flags);
                            if (state->flags & 2) {
                                word((uint32_t)(state->target.section - circuit->sections));
                                word(state->target.section->visibility_stamp);
                            } else {
                                word((uint16_t)state->index); word(ship_track_object_stamp(state->target.object));
                            }
                        }
                    word((uint16_t)race->billboards.loaded); word((uint16_t)race->billboards.count);
                    word(game.host->game_renderer.frame);
                    for (int32_t i = 0; i < race->billboards.count; ++i) bytes(&race->billboards.records[i], 24);
                    for (unsigned i = 0; i < race->route_marker_count; ++i) {
                        const TransformObject *matrix = race->route_models[i].transform;
                        bytes(matrix, 18); bytes(&matrix->local_tx, 12);
                        word(matrix->parent == (TransformObject *)(void *)race->active_camera->object);
                    }
                }
                if (menu_until >= 71) {
                    bytes(game.host->frame.color, 3);
                    if (race->billboards.count > 0) {
                        bytes(&race->billboards.matrix, 18); bytes(race->billboards.matrix.t, 12);
                    }
                    word(race->billboards.stamp);
                }
                if (menu_until >= 72) {
                    word(game.race.first_view);
                    for (unsigned i = 0; i < 2; ++i) {
                        const ShipSoundTracking *tracking = &game.sound_geometry.tracking[i];
                        bytes(&tracking->changed, 4);
                        word(camera_id((void (*)(void))tracking->previous_handler));
                        bytes(tracking->previous_position, 12); word(tracking->previous_position_tail);
                    }
                    const ShipViewport *drawn = (game.host->presentation.page ^ 1)
                        ? race_active_racer->drawenv_page_1 : race_active_racer->drawenv_page_0;
                    const RECT *shown = &game.host->display.display[game.host->presentation.page].disp;
                    assert(drawn->clip.x == shown->x && drawn->clip.y == shown->y &&
                           drawn->clip.w == shown->w && drawn->clip.h == shown->h);
                    const ShipSoundTracking *listener = &game.sound_geometry.tracking[0];
                    const ViewObject *camera = race_primary_racer->camera->object;
                    assert(listener->previous_handler == race_primary_racer->f39c);
                    assert(listener->previous_position[0] == camera->x && listener->previous_position[1] == camera->y &&
                           listener->previous_position[2] == camera->z);
                    const int16_t rectangle[4] = {drawn->clip.x, drawn->clip.y, drawn->clip.w, drawn->clip.h};
                    race_draw_record(rectangle);
                }
                if (trail_codes) assert(!fclose(trail_codes));
                ship_game_close(&game); assert(!fclose(out)); return 0;
            }
            if (menu_until == 46) {
                roster_fixture_write(out, &game.entry, 0, true, true);
                word((uint32_t)cosmetic_random); word(texture_slot_count); word(ship_archive.next);
                bytes(&race_speed_class, sizeof race_speed_class);
                bytes(game.race.config, sizeof game.race.config);
                bytes(game.race.config_entries, sizeof game.race.config_entries);
                Circuit *circuit = &game.race.circuit.circuit;
                word(circuit->point_count); word(circuit->face_count); word(circuit->section_count);
                bytes(circuit->points, circuit->point_count * sizeof *circuit->points);
                bytes(circuit->faces, circuit->face_count * sizeof *circuit->faces);
                frontend_texture_vram();
                ship_game_close(&game); assert(!fclose(out)); return 0;
            }
            roster_fixture_write(out, &game.entry, 0, true, true);
            word(game.session.quit); word(front->screen);
            word(race_roster_ready); word(race_phase); word(race_link_mode);
            word(race_primary_racer_index); word(race_split_screen); word(race_secondary_racer_index); word(racer_class_index);
            bytes(ship_executable_at(&game.executable, 0x8017be44, 4), 4);
            word(ship_asset_u16(ship_executable_at(&game.executable, 0x80175794, 2)));
            if (menu_until == 45) {
                word(game.session.menu_input); word(front->input_mode); word(front->menu_counter);
                word(front->race_mode); word(front->link_mode); bytes(game.host->frame.color, 3);
                bytes(&game.poll.calibration[0], 16); bytes(&game.poll.calibration[4], 16);
                word(game.host->resources.loading); word(game.host->resources.phase);
            }
            pages_record((const uint8_t *)front->pages, front->profile, front->classes, front->medals, front->packets);
            ship_game_close(&game);
            return fclose(out) != 0;
        }
        pages_record((const uint8_t *)front->pages, front->profile, front->classes, front->medals, front->packets);
        if (assets || init) assets_record();
        if (init && !poll) init_record();
        if (poll) poll_record();
        if (draw) {
            word((uint32_t)(game.host->frame.primitive_base + game.host->frame.primitive_count));
            bytes(front->splash_blink, 2);
            if (!entry_idle && !entry_start) bytes(front->link_blink, 2);
            if (entry_menu) {
                word(front->fade); bytes(game.host->frame.color, 3);
                word((uint32_t)front->scene_flags);
                final_counters(front->card_flags, front->dialog);
            }
            ship_frame_wait(&game.host->frame);
            draw_record(argv[2]);
        }
        if (music) frontend_music_check();
        if (cards) frontend_cards_check();
        if (movies) frontend_movies_check();
    } else if (frontend) frontend_record();
    else if (startup) startup_record();
    else boot_record();
    printf("native boot: %llu fields, %llu ticks, sound random %08x, poll clock %d, heap temp %u main %u\n",
           (unsigned long long)ship_psyz_clock()->fields, (unsigned long long)ship_psyz_clock()->ticks,
           game.sound_random, game.poll.clock, ship_temp_heap->size, ship_active_heap->size);
    ship_game_close(&game);
    if (music) assert(!cdda_playing());
    frames_append();
    return fclose(out) != 0;
}
