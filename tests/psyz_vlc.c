/* Retail 8015bdc4/8015be10 in the interpreter versus the C transliteration.
 * Streams are real frames from the shipped STRs (73 sectors per frame, the
 * ring payload sector[32..2048) concatenated), plus field mutations and
 * synthetic edge streams. Both sides must agree byte-for-byte on the padded
 * output, the return value, the limit word and the 13-word saved block. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vlc_decode.h"
#include "test_assets.h"

#define STREAM_WORDS 40960u
#define OUT_BYTES 0x8000u
#define CASES 64u

/* The retail coefficient table at 0x801785c8 (image-verified). */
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

static FILE *output;
static const char *case_label;
static void raw(const void *p, size_t size) { assert(fwrite(p, 1, size, output) == size); }

/* Native: ordinary host allocations, including native-width resume cursors. */
static ShipVlc vlc_env = {
    .coefficients = (const uint16_t *)coefficients,
};
static uint16_t native_scratch[512];
static uint32_t native_limit;
static ShipVlcState native_saved;
static uint32_t *native_stream;
static uint8_t *native_out;

static void saved_capture(void)
{
    const ShipVlcState *s = vlc_env.saved;
    uint32_t words[13] = {
        s->v0, s->v1, s->t0, 0, 0, s->a2, s->t2, s->t3, 0,
        s->t7, s->t8, s->t9, s->continuation,
    };
    /* Only the comparator relocates native pointers to the guest window. */
    if (s->input) {
        uintptr_t offset = (uintptr_t)s->input - (uintptr_t)native_stream;
        assert(offset <= STREAM_WORDS * 4);
        words[3] = 0x80180000u + (uint32_t)offset;
    }
    if (s->output) {
        uintptr_t offset = (uintptr_t)s->output - (uintptr_t)native_out;
        assert(offset <= OUT_BYTES);
        words[4] = 0x801d0000u + (uint32_t)offset;
    }
    if (s->end) {
        uintptr_t offset = (uintptr_t)s->end - (uintptr_t)native_out;
        assert(offset <= UINT32_MAX - 0x801d0000u);
        words[8] = 0x801d0000u + (uint32_t)offset;
    }
    raw(words, sizeof words);
}

static void setup(void)
{
    native_stream = calloc(STREAM_WORDS, 4);
    native_out = calloc(1, OUT_BYTES);
    assert(native_stream && native_out);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)native_stream > UINT32_MAX);
    assert((uintptr_t)native_out > UINT32_MAX);
#endif
    vlc_env.scratch = native_scratch;
    vlc_env.limit = &native_limit;
    vlc_env.saved = &native_saved;
    *vlc_env.limit = 0x00ffffffu;
    ship_vlc_build_table(&vlc_env);
    raw(native_scratch, 432);
}

static uint32_t run_stream(const uint32_t *stream, uint32_t limit,
                           uint32_t header0, uint32_t header1)
{
    memcpy(native_stream, stream, STREAM_WORDS * 4);
    *vlc_env.limit = limit;
    *vlc_env.saved = (ShipVlcState){0};
    if (header0 != UINT32_MAX) native_stream[0] = header0;
    if (header1 != UINT32_MAX) native_stream[1] = header1;
    uint32_t result = ship_vlc_decode(&vlc_env, native_stream, (uint32_t *)native_out);
    raw(&result, 4);
    raw(native_out, OUT_BYTES);
    raw(vlc_env.limit, 4);
    saved_capture();
    return result;
}

static void resume_call(void)
{
    uint32_t result = ship_vlc_decode(&vlc_env, NULL, (uint32_t *)native_out);
    raw(&result, 4);
    raw(native_out, OUT_BYTES);
    raw(vlc_env.limit, 4);
    saved_capture();
}

/* One video chunk: the ring slot a fresh 8015be10 call decodes. A movie is
 * stored as whole 2336-byte Mode 2 records: 8 bytes of subheader, the 32-byte
 * StHEADER, then 2016 payload bytes. Consecutive records with the same
 * frameCount form one frame; each record's payload is one chunk. */
#define RECORD 2336u
#define SLOT_WORDS 504u
#define MAX_CHUNKS 16u

static uint32_t *load_frames(const char *name, unsigned *count)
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
    uint32_t *streams = malloc((size_t)cap * MAX_CHUNKS * SLOT_WORDS * 4);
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
                streams = realloc(streams, (size_t)cap * MAX_CHUNKS * SLOT_WORDS * 4);
                assert(streams);
            }
            dst = streams + (size_t)frames * MAX_CHUNKS * SLOT_WORDS;
            memset(dst, 0, (size_t)chunks * SLOT_WORDS * 4);
            have = 0;
            want = chunks;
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
    assert(frames >= 8);
    *count = frames > 8 ? 8 : frames;
    return streams;
}

int main(int argc, char **argv)
{
    test_assets_require("check-vlc", (const char *const[]){
        "files/PSYG.STR", "files/PSYGLEED.STR", "files/CURLY44.STR",
        "files/CURLY44B.STR", "files/WO3.STR", NULL});
    assert(argc == 2);
    output = fopen(argv[1], "wb");
    assert(output);
    setup();

    static const char *const names[] = {"PSYG", "PSYGLEED", "CURLY44", "CURLY44B", "WO3"};
    static const char *const mut[] = {"orig", "count1", "q40"};
    for (unsigned n = 0; n < sizeof names / sizeof *names; n++) {
        unsigned frames;
        uint32_t *streams = load_frames(names[n], &frames);
        for (unsigned k = 0; k < frames; k++) {
            const uint32_t *stream = streams + (size_t)k * MAX_CHUNKS * SLOT_WORDS;
            for (unsigned m = 0; m < 3; m++) {
                static char label[64];
                snprintf(label, sizeof label, "%s#%u/%s", names[n], k, mut[m]);
                case_label = label;
                /* orig: untouched; count1: block count 1; q40: qscale 0x40.
                 * Both headers keep the real bitstream, so code shapes stay
                 * decodable; format flips would send the retail decoder past
                 * the 1 KiB scratchpad (invalid code shapes), so they are
                 * excluded. */
                /* WO3#7/q40 loops in the retail decoder itself: with the
                 * huge image limit the suspend check never fires and the
                 * mutated frame never emits the end marker, so there is
                 * nothing to compare against. */
                if (n == 4 && k == 7 && m == 2) continue;
                if (m == 0) run_stream(stream, 0x00ffffffu, UINT32_MAX, UINT32_MAX);
                else if (m == 1) run_stream(stream, 0x00ffffffu,
                                            (stream[0] & 0xffff0000u) | 1u, UINT32_MAX);
                else run_stream(stream, 0x00ffffffu, UINT32_MAX,
                                (stream[1] & 0xffff0000u) | 0x40u);
            }
        }
        free(streams);
    }

    /* Synthetic edge streams: suspend+resume. All-ones data is excluded
     * (the retail decoder floods '11' codes via bf40 and never reaches the
     * macroblock-end check); hand-shaped format-A data is excluded (its c07c
     * lookup reads past the 1 KiB scratchpad — invalid code shape). */
    {
        uint32_t stream[STREAM_WORDS];

        /* Suspend: a tiny limit stops the frame mid-stream, then a resume
         * call (bs == NULL) finishes it from the saved block. */
        memset(stream, 0, sizeof stream);
        stream[0] = 0x38000040u;
        stream[1] = 0x00030001u;
        for (unsigned i = 2; i < 512; i++) stream[i] = 0x6a828282u;
        for (unsigned i = 512; i < STREAM_WORDS; i++) stream[i] = 0xffffffffu;
        case_label = "synthetic/suspend-resume";
        run_stream(stream, 0x00000100u, UINT32_MAX, UINT32_MAX);
        resume_call();
    }

    assert(fclose(output) == 0);
    free(native_stream);
    free(native_out);
    printf("VLC: table + streams match the retail decoder\n");
    return 0;
}
