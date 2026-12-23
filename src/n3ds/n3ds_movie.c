/* The intro and reward movies as ETC1 textures (tools/n3ds/movie_convert.py, from the user's own disc): the GPU
 * reads them as they are, so nothing is decoded. G says which picture is due; a reader thread stays ahead. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game/movie_host.h"
#include "n3ds.h"

ShipMovieHost ship_movie_host;

enum { AHEAD = 16 };
typedef struct { char magic[4]; uint32_t w, h, rows, count, bytes; } Header;

static LightLock lock;
static CondVar wake, loaded; /* waited on by the reader; by G (one thread each, see main_3ds.c) */
static FILE *file;
static Header head;
static uint8_t *slots[AHEAD];
static int held[AHEAD];              /* the picture in each slot (from 1), 0 none */
static int next_load, file_at, due, due_x, due_y;
static bool reading;
static bool native;                  /* the last movie came from the card, so VRAM has no picture of it */
static unsigned shown, late;
static int last_late;
static uint64_t first_tick;

static void reader(void *arg)
{
    (void)arg;
    LightLock_Lock(&lock);
    for (;;) {
        while (!file || next_load > (int)head.count || next_load >= (due ? due : 1) + AHEAD)
            CondVar_Wait(&wake, &lock);
        const int n = next_load++, s = n % AHEAD;
        const bool seek = file_at != n;
        held[s] = 0;
        reading = true;
        LightLock_Unlock(&lock);
        bool ok = !seek || !fseek(file, (long)(sizeof head + (size_t)(n - 1) * head.bytes), SEEK_SET);
        ok = ok && fread(slots[s], head.bytes, 1, file) == 1;
        LightLock_Lock(&lock);
        reading = false;
        file_at = ok ? n + 1 : -1;
        if (ok) held[s] = n;
        CondVar_Broadcast(&loaded);
    }
}

static void movie_close(void)
{
    LightLock_Lock(&lock);
    while (reading) CondVar_Wait(&loaded, &lock);
    if (file) {
        unsigned gaps, drops;
        n3ds_audio_stats(&gaps, &drops);
        n3ds_logf("movie: %u pictures in %.0f ms, %u late; sound gaps %u drops %u\n", shown,
                  first_tick ? (svcGetSystemTick() - first_tick) * 1000.0 / SYSCLOCK_ARM11 : 0.0, late, gaps, drops);
        fclose(file);
    }
    file = NULL;
    due = 0;
    LightLock_Unlock(&lock);
}

static bool movie_open(const char *name)
{
    native = false;
    char path[96];
    const int stem = (int)strcspn(name, ".");
    snprintf(path, sizeof path, "sdmc:/3ds/ship3out/movies/%.*s.etc", stem, name);
    FILE *f = fopen(path, "rb");
    if (!f) { n3ds_logf("movie: no %s, decoding the disc's\n", path); return false; }
    setvbuf(f, NULL, _IONBF, 0);
    Header h;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, "S3MV", 4) && h.w == 320 && h.rows <= 32 &&
              h.bytes == h.w / 8 * 32 * h.rows;
    for (int i = 0; ok && i < AHEAD; ++i)
        if (!slots[i]) ok = (slots[i] = malloc(320 / 8 * 32 * 32)) != NULL;
    if (!ok) { fclose(f); n3ds_logf("movie: %s unusable\n", path); return false; }
    movie_close();
    LightLock_Lock(&lock);
    file = f, head = h, native = true;
    memset(held, 0, sizeof held);
    next_load = file_at = 1, due = 0, shown = late = 0, last_late = 0, first_tick = 0;
    CondVar_Broadcast(&wake);
    while (held[4 % AHEAD] != 4 && file_at > 0) CondVar_Wait(&loaded, &lock); /* the first few before it starts */
    LightLock_Unlock(&lock);
    return true;
}

static void movie_show(int picture, int x, int y)
{
    LightLock_Lock(&lock);
    if (!first_tick) {
        unsigned g, d;
        n3ds_audio_stats(&g, &d); /* (count from here) */
        first_tick = svcGetSystemTick();
    }
    /* The stream started over, or pictures were passed over: load from here. */
    if (picture > next_load || picture < next_load - AHEAD) next_load = picture;
    due = picture, due_x = x, due_y = y;
    ++shown;
    if (shown % 250 == 0) n3ds_logf("movie: picture %d, %u late, loaded to %d, %.1f pictures/s\n", picture, late, next_load - 1,
                                    (shown - 1) * (double)SYSCLOCK_ARM11 / (double)(svcGetSystemTick() - first_tick));
    CondVar_Broadcast(&wake);
    LightLock_Unlock(&lock);
}

bool n3ds_movie_native(void) { return native; }

int n3ds_movie_due(int *x, int *y, int *w, int *h)
{
    LightLock_Lock(&lock);
    const int n = file ? due : 0;
    *x = due_x, *y = due_y, *w = (int)head.w, *h = (int)head.h;
    LightLock_Unlock(&lock);
    return n;
}

bool n3ds_movie_picture(int picture, uint8_t *texture)
{
    LightLock_Lock(&lock);
    const bool have = file && held[picture % AHEAD] == picture;
    if (have) {
        const size_t row = head.w / 8 * 32;
        for (uint32_t r = 0; r < head.rows; ++r) memcpy(texture + r * 64 * 32, slots[picture % AHEAD] + r * row, row);
    } else if (file && last_late != picture) {
        ++late, last_late = picture;
    }
    LightLock_Unlock(&lock);
    return have;
}

void n3ds_movie_init(int prio)
{
    LightLock_Init(&lock);
    CondVar_Init(&wake), CondVar_Init(&loaded);
    if (!n3ds_tune.native_movies || !threadCreate(reader, NULL, 16 << 10, prio, 0, true)) return;
    ship_movie_host = (ShipMovieHost){movie_open, movie_show, movie_close};
}
