/* The MDEC contracts: the retail DecDCT entry points served in the
 * interpreter versus the callable core the
 * native64 movie playback uses. Real frames from the shipped STRs run
 * VLC-decoded payloads through both; pixels, slice reads, buf_size and the
 * out-callback ordering must agree byte-for-byte. Compile twice (reference
 * with the interpreter, plain with the core) and compare the outputs. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mdec.h"
#include "vlc_decode.h"
#include "test_assets.h"

#define STREAM_WORDS 40960u
#define SLOT_WORDS 504u
#define MAX_CHUNKS 16u
#define RECORD 2336u
#define FRAME_WORDS (MAX_CHUNKS * SLOT_WORDS)
#define VLC_OUT_WORDS (0x8000u / 4)

static const uint8_t coefficients[216] = {
    0x07, 0x01, 0x06, 0x01, 0x01, 0x02, 0x05, 0x01, 0x02, 0x02, 0x09, 0x01, 0x00, 0x04, 0x08, 0x01,
    0x10, 0x01, 0x05, 0x02, 0x00, 0x07, 0x02, 0x03, 0x01, 0x04, 0x0f, 0x01, 0x0e, 0x01, 0x04, 0x02,
    0x00, 0x0b, 0x08, 0x02, 0x04, 0x03, 0x00, 0x0a, 0x02, 0x04, 0x07, 0x02, 0x15, 0x01, 0x14, 0x01,
    0x00, 0x09, 0x13, 0x01, 0x12, 0x01, 0x01, 0x05, 0x03, 0x03, 0x00, 0x08, 0x06, 0x02, 0x11, 0x01,
    0x0a, 0x02, 0x09, 0x02, 0x05, 0x03, 0x03, 0x04, 0x02, 0x05, 0x01, 0x07, 0x01, 0x06, 0x00, 0x0f,
    0x00, 0x0e, 0x00, 0x0d, 0x00, 0x0c, 0x1a, 0x01, 0x19, 0x01, 0x18, 0x01, 0x17, 0x01, 0x16, 0x01,
    0x00, 0x1f, 0x00, 0x1e, 0x00, 0x1d, 0x00, 0x1c, 0x00, 0x1b, 0x00, 0x1a, 0x00, 0x19, 0x00, 0x18,
    0x00, 0x17, 0x00, 0x16, 0x00, 0x15, 0x00, 0x14, 0x00, 0x13, 0x00, 0x12, 0x00, 0x11, 0x00, 0x10,
    0x00, 0x28, 0x00, 0x27, 0x00, 0x26, 0x00, 0x25, 0x00, 0x24, 0x00, 0x23, 0x00, 0x22, 0x00, 0x21,
    0x00, 0x20, 0x01, 0x0e, 0x01, 0x0d, 0x01, 0x0c, 0x01, 0x0b, 0x01, 0x0a, 0x01, 0x09, 0x01, 0x08,
    0x01, 0x12, 0x01, 0x11, 0x01, 0x10, 0x01, 0x0f, 0x06, 0x03, 0x10, 0x02, 0x0f, 0x02, 0x0e, 0x02,
    0x0d, 0x02, 0x0c, 0x02, 0x0b, 0x02, 0x1f, 0x01, 0x1e, 0x01, 0x1d, 0x01, 0x1c, 0x01, 0x1b, 0x01,
    0x0d, 0x01, 0x00, 0x06, 0x0c, 0x01, 0x0b, 0x01, 0x03, 0x02, 0x01, 0x03, 0x00, 0x05, 0x0a, 0x01,
    0x00, 0x03, 0x04, 0x01, 0x03, 0x01, 0x00, 0x00,
};

static const char *const names[] = {"PSYG", "PSYGLEED", "CURLY44", "CURLY44B", "WO3"};

static FILE *output;
static void raw(const void *p, size_t size) { assert(fwrite(p, 1, size, output) == size); }

/* Frames with their chunk counts (slots after the used ones stay zero).
 * Both returned arrays are malloc'd; chunk_counts has *count entries. */
static uint32_t *load_frames(const char *name, unsigned *count, unsigned **chunk_counts)
{
    char path[64];
    snprintf(path, sizeof path, "files/%s.STR", name);
    FILE *f = test_asset_open(path);
    assert(fseek(f, 0, SEEK_END) == 0);
    long bytes = ftell(f);
    assert(bytes > 0 && fseek(f, 0, SEEK_SET) == 0);
    uint8_t *data = malloc((size_t)bytes);
    assert(data && fread(data, 1, (size_t)bytes, f) == (size_t)bytes && fclose(f) == 0);
    unsigned records = (unsigned)(bytes / RECORD);
    unsigned frames = 0, cap = 8;
    uint32_t *streams = malloc((size_t)cap * FRAME_WORDS * 4);
    unsigned *counts = malloc(cap * sizeof *counts);
    unsigned have = 0, want = 0;
    uint32_t *dst = NULL;
    for (unsigned r = 0; r < records; r++) {
        const uint8_t *rec = data + (size_t)r * RECORD;
        if (rec[2] & 0x04) continue;                       /* XA audio */
        unsigned chunk = rec[12] | (rec[13] << 8);
        unsigned chunks = rec[14] | (rec[15] << 8);
        if (chunk == 0) {
            if (chunks == 0 || chunks > MAX_CHUNKS) continue;
            if (frames == cap) {
                cap *= 2;
                streams = realloc(streams, (size_t)cap * FRAME_WORDS * 4);
                counts = realloc(counts, cap * sizeof *counts);
                assert(streams && counts);
            }
            dst = streams + (size_t)frames * FRAME_WORDS;
            memset(dst, 0, (size_t)chunks * SLOT_WORDS * 4);
            have = 0;
            want = chunks;
            counts[frames] = chunks;
            frames++;
        } else if (have == 0) {
            continue;                                      /* joined mid-frame */
        }
        if (chunk != have) { have = want = 0; continue; }  /* resync */
        memcpy(dst + (size_t)chunk * SLOT_WORDS, rec + 40, 2016);
        have++;
        if (have == want) have = want = 0;
    }
    free(data);
    assert(frames >= 4);
    *count = frames > 4 ? 4 : frames;
    *chunk_counts = counts;
    return streams;
}

/* Movie mode 2: 15-bit output with STP, retaining the VLC word count. */
#define MDEC_DECODE_CMD 0x3a000000u
#define PIXEL_WORDS ((1u << 20) / 4 + 16)
static const unsigned slices[] = {128, 192, 511, 8192};


/* Callable core with ordinary host buffers. */
static uint16_t vlc_scratch[512];
static uint32_t vlc_limit;
static ShipVlcState vlc_saved;
static ShipVlc vlc_env;
static uint32_t vlc_stream[STREAM_WORDS];
static uint32_t vlc_out[VLC_OUT_WORDS];

static void core_setup(void)
{
    vlc_env = (ShipVlc){
        .scratch = vlc_scratch,
        .coefficients = (const uint16_t *)coefficients,
        .limit = &vlc_limit,
        .saved = &vlc_saved,
    };
    ship_vlc_build_table(&vlc_env);
    FILE *image = test_asset_open("files/SCES_028.45");
    for (unsigned i = 0; i < 2; i++) {
        uint32_t block[33];
        unsigned address = i ? 0x8017a600u : 0x8017a57cu;
        assert(fseek(image, 0x800 + address - 0x80010000u, SEEK_SET) == 0);
        assert(fread(block, sizeof block, 1, image) == 1);
        ship_mdec_in(block[0], (const uint16_t *)(block + 1), 64);
    }
    assert(fclose(image) == 0);
    const uint16_t neutral[] = {
        0, 0xfe00, 0, 0xfe00, 0, 0xfe00,
        0, 0xfe00, 0, 0xfe00, 0, 0xfe00,
    };
    uint32_t pixels[129];
    ship_mdec_in(MDEC_DECODE_CMD | 6, neutral, 12);
    ship_mdec_out(pixels, 129);
    for (unsigned i = 0; i < 128; i++) assert(pixels[i] == 0xc210c210u);
    assert(pixels[128] == 0);
    /* A new decode resets the read cursor after the previous over-read. */
    ship_mdec_in(MDEC_DECODE_CMD | 6, neutral, 12);
    ship_mdec_out(pixels, 1);
    assert(pixels[0] == 0xc210c210u);
}

static void run_frame(const uint32_t *stream, unsigned chunks)
{
    *vlc_env.limit = 0x00ffffffu;
    *vlc_env.saved = (ShipVlcState){0};

    memcpy(vlc_stream, stream, (size_t)chunks * SLOT_WORDS * 4);
    assert(ship_vlc_decode(&vlc_env, vlc_stream, vlc_out) == 0);

    uint32_t words = ship_mdec_buf_size((const uint16_t *)vlc_out);
    assert(words < VLC_OUT_WORDS);
    raw(&words, sizeof words);
    ship_mdec_out_callback(0x80001000u);
    assert(ship_mdec_out_callback_get() == 0x80001000u);
    ship_mdec_in(MDEC_DECODE_CMD | words,
                 (const uint16_t *)(vlc_out + 1), words * 2);
    static uint32_t pixels[8192];
    for (unsigned at = 0, i = 0; at < PIXEL_WORDS; i++) {
        unsigned size = slices[i % 4];
        if (size > PIXEL_WORDS - at) size = PIXEL_WORDS - at;
        ship_mdec_out(pixels, size);
        raw(pixels, size * 4);
        at += size;
    }
}


int main(int argc, char **argv)
{
    test_assets_require("check-mdec", (const char *const[]){
        "files/SCES_028.45", "files/PSYG.STR", "files/PSYGLEED.STR",
        "files/CURLY44.STR", "files/CURLY44B.STR", "files/WO3.STR", NULL});
    assert(argc == 2);
    output = fopen(argv[1], "wb");
    assert(output);
    core_setup();
    for (unsigned n = 0; n < sizeof names / sizeof *names; n++) {
        unsigned frames;
        unsigned *chunk_counts;
        uint32_t *streams = load_frames(names[n], &frames, &chunk_counts);
        for (unsigned k = 0; k < frames; k++) {
            char label[12] = {0};
            snprintf(label, sizeof label, "%s", names[n]);
            raw(label, sizeof label);
            raw(&k, 4);
            run_frame(streams + (size_t)k * FRAME_WORDS, chunk_counts[k]);
        }
        free(streams);
        free(chunk_counts);
    }
    assert(!fclose(output));
    return 0;
}
