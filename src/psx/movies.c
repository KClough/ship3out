#include "psx.h"
#include "heap.h"
#include "startup_loading.h"
#include "startup_services.h"
#include <libetc.h>
#include <libpress.h>
#include <libspu.h>

/* movies.py packs eight independently decodable pictures and two planar
 * SPU streams per group. The 2x drive is the 25 Hz clock on both TVs. */
enum {
    FRAMES = 8, SECTORS = FRAMES * 6, CHANNEL = FRAMES * 27 * 16,
    LEAD = SECTORS * 3 / 2, GROUPS = 3,
};
typedef union {
    struct {
        uint32_t frames, offsets[FRAMES];
        uint8_t audio[2][CHANNEL];
    };
    u_long words[SECTORS * 512];
} Group;

typedef struct {
    Group ring[GROUPS];
    u_long levels[0xf000 / 4];
    u_long column[2][24 * 192 / 2];
} Stream;

extern void psx_vlc_table(void);
extern int psx_mdec_wait(void);
static Stream *stream;
static volatile unsigned received;
static volatile bool error;

/* This SDK's CdGetSector waits for DMA3. Publish only complete sectors;
 * the foreground never disables interrupts across VLC or MDEC work. */
static void sector_ready(u_char status, u_char *result)
{
    if (status != CdlDataReady) {
        if (status == CdlDiskError || status == CdlDataEnd) error = true;
        return;
    }
    const unsigned n = received;
    Group *group = &stream->ring[n / SECTORS % GROUPS];
    if (!CdGetSector(group->words + n % SECTORS * 512, 512)) error = true;
    received = n + 1;
}

static bool upload(unsigned bank, unsigned index)
{
    Group *group = &stream->ring[index % GROUPS];
    for (unsigned side = 0; side < 2; ++side) {
        SpuSetTransferStartAddr(bank + (side * 2 + (index & 1)) * CHANNEL);
        if (SpuWrite(group->audio[side], CHANNEL) != CHANNEL || !SpuIsTransferCompleted(1)) return false;
    }
    return true;
}

static void volume(unsigned bank, unsigned level)
{
    /* Same attenuator and common volume as ship_sound_cd_volume. A direct
     * voice gain is Q14, whereas the CD input gain is Q15. */
    level = level * 255 >> 8;
    const int gain = level * (level * 25 >> 6) >> 2;
    for (unsigned side = 0; side < 2; ++side) {
        SpuVoiceAttr attr = {
            .voice = 1 << side, .mask = SPU_VOICE_VOLL | SPU_VOICE_VOLR,
            .volume = {side ? 0 : gain, side ? gain : 0},
        };
        if (bank) {
            attr.mask |= SPU_VOICE_WDSA | SPU_VOICE_PITCH;
            attr.addr = bank + side * 2 * CHANNEL;
            attr.pitch = 4096 * 18900 / 44100;
        }
        SpuSetVoiceAttr(&attr);
    }
}

static bool picture(u_long *bits, int page, int y, int height)
{
    if (DecDCTvlc(bits, stream->levels)) return false;
    DecDCTin(stream->levels, 3); /* RGB24, unsigned */
    /* STR macroblocks run down columns. Overlap DMA1 with the previous
     * column's GPU upload, cropping the padded final row of WO3. */
    const int words = 192 * ((height + 15) / 16);
    RECT rect = {0, page * 256 + y, 24, height};
    for (int i = 0; i < 20; ++i) {
        u_long *pixels = stream->column[i & 1];
        DecDCTout(pixels, words);
        DrawSync(0);
        if (psx_mdec_wait()) return false;
        rect.x = i * 24;
        LoadImage(&rect, pixels);
    }
    DrawSync(0);
    return true;
}

static void play(char *path, unsigned bank, DISPENV display[2], int height, unsigned tail)
{
    CdlFILE file;
    if (!CdSearchFile(&file, path)) return;
    ShipMovieInput pad = {&game.poll, &game.host->frame, height, &game.movie_buttons};
    int16_t x, y;
    ship_movie_input(&pad, 0, &x, &y);
    received = 0;
    error = false;
    CdlCB previous = CdReadyCallback(sector_ready);
    u_char mode = CdlModeSpeed | CdlModeRT;
    if (!CdControl(CdlSetmode, &mode, NULL) || !CdControl(CdlSetloc, (u_char *)&file.pos, NULL) ||
        !CdControl(CdlReadS, NULL, NULL)) goto stop;

    const unsigned start = VSync(-1);
    while (received < LEAD) {
        if (error || (unsigned)VSync(-1) - start >= 180 || ship_movie_input(&pad, 1, &x, &y)) goto stop;
        VSync(0);
    }
    const unsigned frames = stream->ring[0].frames;
    unsigned uploaded = 0, fade = 0;
    bool started = false;
    for (unsigned frame = 0; frame < frames; ++frame) {
        const unsigned limit = VSync(-1);
        while (received < LEAD + frame * 6) {
            if (error || (unsigned)VSync(-1) - limit >= 60) goto stop;
        }
        /* Drop a late picture rather than slowing the sound or reading an
         * old ring slot. Upload the next half-loop halfway through this one. */
        frame = (received - LEAD) / 6;
        if (error || frame >= frames) break;
        if (bank && uploaded * FRAMES < frames && received >= (uploaded + 1) * SECTORS) {
            if (!upload(bank, uploaded++)) break;
        }
        Group *group = &stream->ring[frame / FRAMES % GROUPS];
        const int page = game.host->presentation.page ^ 1;
        if (!picture(group->words + group->offsets[frame % FRAMES], page, y, height)) break;
        VSync(0);
        game.host->presentation.page = page;
        PutDispEnv(&display[page]);
        if (!started) {
            SetDispMask(1);
            if (bank) {
                volume(bank, 127);
                SpuSetKey(SPU_ON, 3);
            }
            started = true;
        }
        if (!fade && (ship_movie_input(&pad, frame + 1, &x, &y) || frame + tail + 8 >= frames)) fade = 1;
        if (fade) {
            if (bank && fade <= 4) volume(0, 127 * (4 - fade) / 4);
            if (fade++ == tail + 4) break;
        }
    }
stop:
    if (bank) SpuSetKey(SPU_OFF, 3);
    CdControlB(CdlPause, NULL, NULL);
    CdReadyCallback(previous);
    mode = CdlModeSpeed;
    CdControlB(CdlSetmode, &mode, NULL);
    const RECT pages[2] = {{0, 0, 480, 256}, {0, 256, 480, 256}};
    ship_movie_clear(pages);
}

void psx_startup_movies(void)
{
    stream = ship_heap_alloc_front(ship_temp_heap, sizeof *stream);
    if (!stream) return;
    DISPENV display[2];
    for (unsigned i = 0; i < 2; ++i) {
        DISPENV *normal = &game.host->display.display[i];
        SetDefDispEnv(&display[i], 0, normal->disp.y, 320, normal->disp.h);
        display[i].isrgb24 = 1;
        display[i].screen.x = normal->screen.x - 6;
        display[i].screen.y = normal->screen.y;
        display[i].screen.h = normal->screen.h;
    }
    const int bank = SpuMalloc(4 * CHANNEL);
    if (bank >= 0) {
        DecDCTReset(0);
        psx_vlc_table();
        play("\\PSYG.STR;1", bank, display, 192, 0);
        play("\\PSYGLEED.STR;1", 0, display, 192, 0);
        play("\\WO3.STR;1", bank, display, 155, 5);
        SpuFree(bank);
        PutDispEnv(&game.host->display.display[game.host->presentation.page]);
        SetDispMask(1);
    }
    ship_heap_free(ship_temp_heap, (uintptr_t)stream);
    stream = NULL;
}
