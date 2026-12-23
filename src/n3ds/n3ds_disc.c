/* CD audio off G's thread (after the WipEout XL port's DiscAudioSector).
 * The disc image's PCM reads went to the SD card on G's thread, 32 sectors
 * at a time, and an SD latency spike stalled the field. Here a reader
 * thread keeps a ring of decoded sectors ahead of the playing position; G
 * copies from memory, and a sector not there yet plays as silence. Data
 * and audio reads share the image's file handle, so both take one lock. */
#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "game/disc.h"
#include "n3ds.h"

enum { SAMPLES = 588, RING = 256, CHUNK = 16, SYNC_FIRST = 8 };

static ShipDisc wrapped;
static LightLock io_lock, state_lock;
static LightEvent wake;
static int16_t ring[RING][SAMPLES * 2];
static unsigned ring_track;            /* 0: none */
static uint32_t ring_first, ring_count; /* sectors held: [first, first + count) */
static uint32_t track_end = UINT32_MAX; /* the playing track's last frame + 1, once a read came back short */
static uint32_t generation;
static unsigned misses, waits;
static volatile bool quit;
static volatile int data_waiting; /* game data reads waiting for io_lock: the reader steps aside */

static bool locked_extent(void *image, uint32_t lba, size_t bytes, bool stream, void *out)
{
    __atomic_add_fetch(&data_waiting, 1, __ATOMIC_SEQ_CST);
    LightLock_Lock(&io_lock);
    __atomic_sub_fetch(&data_waiting, 1, __ATOMIC_SEQ_CST);
    const bool ok = wrapped.read_extent(image, lba, bytes, stream, out);
    LightLock_Unlock(&io_lock);
    return ok;
}

/* Sectors [sector, sector + n) of the track into the ring; false at the track's end. */
static bool fill(unsigned track, uint32_t sector, unsigned n, uint32_t gen, bool yield)
{
    static int16_t chunk[CHUNK * SAMPLES * 2];
    /* LightLock does not queue: without this the reader re-took the lock between chunks and a game data read
     * waited for whole SD reads (the WipEout XL port lost 15% of its main thread that way). */
    for (int i = 0; yield && i < 100 && __atomic_load_n(&data_waiting, __ATOMIC_SEQ_CST); ++i)
        svcSleepThread(200 * 1000);
    LightLock_Lock(&io_lock);
    const size_t got = wrapped.read_pcm(wrapped.image, track, sector * SAMPLES, (size_t)n * SAMPLES, chunk);
    LightLock_Unlock(&io_lock);
    LightLock_Lock(&state_lock);
    if (gen == generation && ring_track == track && sector == ring_first + ring_count) {
        const unsigned whole = (unsigned)(got / SAMPLES), part = (unsigned)(got % SAMPLES);
        for (unsigned i = 0; i < whole; ++i) memcpy(ring[(sector + i) % RING], chunk + i * SAMPLES * 2, sizeof ring[0]);
        if (part) {
            memcpy(ring[(sector + whole) % RING], chunk + whole * SAMPLES * 2, part * 4);
            memset(ring[(sector + whole) % RING] + part * 2, 0, (SAMPLES - part) * 4);
        }
        ring_count += whole + (part ? 1 : 0);
        if (got < (size_t)n * SAMPLES) track_end = sector * SAMPLES + (uint32_t)got;
    }
    LightLock_Unlock(&state_lock);
    return got == (size_t)n * SAMPLES;
}

static void reader(void *arg)
{
    (void)arg;
    while (!quit) {
        LightLock_Lock(&state_lock);
        const unsigned track = ring_track;
        const uint32_t next = ring_first + ring_count, gen = generation;
        const bool room = track && ring_count + CHUNK <= RING && track_end == UINT32_MAX;
        LightLock_Unlock(&state_lock);
        if (!room) {
            LightEvent_WaitTimeout(&wake, 20 * 1000000LL);
            continue;
        }
        fill(track, next, CHUNK, gen, true);
    }
}

static size_t ring_read_pcm(void *image, unsigned track, uint32_t frame, size_t frames, int16_t *out)
{
    (void)image;
    const uint32_t sector = frame / SAMPLES;
    LightLock_Lock(&state_lock);
    const bool held = ring_track == track && sector >= ring_first && sector <= ring_first + ring_count;
    if (!held) {
        /* A new track or a seek: start the ring there, with its first sectors read now. */
        ring_track = track;
        ring_first = sector;
        ring_count = 0;
        track_end = UINT32_MAX;
        const uint32_t gen = ++generation;
        LightLock_Unlock(&state_lock);
        fill(track, sector, SYNC_FIRST, gen, false);
        ++waits;
        LightLock_Lock(&state_lock);
    }
    size_t done = 0;
    while (done < frames) {
        const uint32_t at = frame + (uint32_t)done;
        if (at >= track_end) break;
        const uint32_t s = at / SAMPLES;
        const unsigned offset = at % SAMPLES;
        size_t n = SAMPLES - offset;
        if (n > frames - done) n = frames - done;
        if (at + n > track_end) n = track_end - at;
        if (s >= ring_first && s < ring_first + ring_count) {
            memcpy(out + done * 2, ring[s % RING] + offset * 2, n * 4);
        } else {
            memset(out + done * 2, 0, n * 4); /* not read yet: silence, never a stall */
            ++misses;
        }
        done += n;
    }
    /* Sectors before the playing one are done with (a few kept for a small step back). */
    const uint32_t now = (frame + (uint32_t)done) / SAMPLES;
    if (now > ring_first + 4 && now <= ring_first + ring_count) {
        ring_count -= now - 4 - ring_first;
        ring_first = now - 4;
    }
    LightLock_Unlock(&state_lock);
    LightEvent_Signal(&wake);
    return done;
}

void n3ds_disc_wrap(ShipDisc *disc)
{
    if (!disc->image || !disc->read_pcm || !disc->read_extent) return;
    wrapped = *disc;
    LightLock_Init(&io_lock);
    LightLock_Init(&state_lock);
    LightEvent_Init(&wake, RESET_ONESHOT);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    /* Core 0, below the host's thread (it mostly waits for the SD card). */
    if (!threadCreate(reader, NULL, 32 * 1024, prio < 0x3E ? prio + 1 : prio, 0, true)) {
        fprintf(stderr, "disc: no reader thread; CD audio stays on G's thread\n");
        return;
    }
    disc->read_extent = locked_extent;
    disc->read_pcm = ring_read_pcm;
}

void n3ds_disc_stats(unsigned *miss, unsigned *seek)
{
    *miss = misses;
    *seek = waits;
    misses = waits = 0;
}
