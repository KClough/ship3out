/* Stress the window-machine link pipe from two threads: ping-pong of tiny
 * messages (every transfer waits for the other side), streams larger than a
 * ring (writers wait on a full ring), checked byte for byte, and a close
 * while the other side waits. A lost wakeup hangs; the alarm fails it. */
#include "link_pipe.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { ROUNDS = 100000, STREAMS = 40, STREAM_BYTES = 9 << 20 };

static LinkPipe *pipe_;

static uint8_t pattern(uint64_t n) { return (uint8_t)((n * 0x9e3779b97f4a7c15u) >> 56); }

static void expect(bool ok, const char *what)
{
    if (ok) return;
    fprintf(stderr, "link pipe: %s\n", what);
    exit(1);
}

/* Moves STREAM_BYTES in chunks of varying sizes, so a side sometimes fills
 * a ring and sometimes drains it mid-message. */
static void stream(bool machine, bool writing, uint64_t seed)
{
    static _Thread_local uint8_t chunk[300000];
    uint64_t at = 0, random = seed;
    while (at < STREAM_BYTES) {
        random = random * 6364136223846793005u + 1442695040888963407u;
        size_t n = (size_t)(random >> 33) % sizeof chunk + 1;
        if (n > STREAM_BYTES - at) n = STREAM_BYTES - at;
        if (writing)
            for (size_t i = 0; i < n; ++i) chunk[i] = pattern(at + i);
        expect(link_pipe_transfer(pipe_, machine, chunk, n, writing), "stream transfer failed");
        if (!writing)
            for (size_t i = 0; i < n; ++i) expect(chunk[i] == pattern(at + i), "stream bytes differ");
        at += n;
    }
}

static int machine(void *unused)
{
    (void)unused;
    for (uint32_t i = 0; i < ROUNDS; ++i) {
        uint32_t ask;
        expect(link_pipe_transfer(pipe_, true, &ask, sizeof ask, false), "ask lost");
        expect(ask == i, "ask out of order");
        ask = ~ask;
        expect(link_pipe_transfer(pipe_, true, &ask, sizeof ask, true), "reply lost");
    }
    for (unsigned s = 0; s < STREAMS; ++s) {
        stream(true, s % 2 == 0, s * 7 + 1);
        stream(true, s % 2 != 0, s * 7 + 2);
    }
    /* The window is now waiting to read: the close must wake it. */
    SDL_Delay(50);
    link_pipe_close(pipe_);
    return 0;
}

int main(void)
{
    alarm(120);
    pipe_ = link_pipe_create();
    expect(pipe_ != NULL, "create failed");
    SDL_Thread *thread = SDL_CreateThread(machine, "machine", NULL);
    expect(thread != NULL, "thread failed");
    for (uint32_t i = 0; i < ROUNDS; ++i) {
        uint32_t ask = i;
        expect(link_pipe_transfer(pipe_, false, &ask, sizeof ask, true), "ask not sent");
        expect(link_pipe_transfer(pipe_, false, &ask, sizeof ask, false), "reply not read");
        expect(ask == ~i, "reply out of order");
    }
    for (unsigned s = 0; s < STREAMS; ++s) {
        stream(false, s % 2 != 0, s * 7 + 1);
        stream(false, s % 2 == 0, s * 7 + 2);
    }
    uint8_t byte;
    expect(!link_pipe_transfer(pipe_, false, &byte, 1, false), "read past a close");
    expect(!link_pipe_transfer(pipe_, false, &byte, 1, true), "write after a close");
    SDL_WaitThread(thread, NULL);
    link_pipe_destroy(pipe_);
    puts("link pipe: ok");
    return 0;
}
