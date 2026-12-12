#include "link_pipe.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/threading.h>

/* The browser's main thread may not block: the window waits for the next
 * change in the browser's event loop, where M's calls to the page run. */
EM_ASYNC_JS(void, wait_change, (int *changes, int seen), {
    const waiting = Atomics.waitAsync(HEAP32, changes >> 2, seen);
    if (waiting.async) await waiting.value;
});
#endif

/* Asks are small; a reply's usual picture, sound and scene records fit whole,
 * so M rarely waits for the window to read. Larger replies stream through. */
enum { TO_MACHINE_BYTES = 64 << 10, TO_WINDOW_BYTES = 4 << 20 };

typedef struct {
    uint8_t *data;
    size_t size, head, used;
} Ring;

struct LinkPipe {
    SDL_Mutex *lock;
    SDL_Condition *changed;
    Ring ring[2]; /* to the machine, to the window */
    bool closed;
    unsigned waiters; /* sides in SDL_WaitCondition; changed only under lock */
#ifdef __EMSCRIPTEN__
    _Atomic int changes; /* counts the broadcasts, for the window's wait */
#endif
};

LinkPipe *link_pipe_create(void)
{
    LinkPipe *pipe = calloc(1, sizeof *pipe);
    if (!pipe) return NULL;
    pipe->ring[0].size = TO_MACHINE_BYTES;
    pipe->ring[1].size = TO_WINDOW_BYTES;
    pipe->ring[0].data = malloc(pipe->ring[0].size);
    pipe->ring[1].data = malloc(pipe->ring[1].size);
    pipe->lock = SDL_CreateMutex();
    pipe->changed = SDL_CreateCondition();
    if (!pipe->ring[0].data || !pipe->ring[1].data || !pipe->lock || !pipe->changed) {
        link_pipe_destroy(pipe);
        return NULL;
    }
    return pipe;
}

/* Called with the lock held. A side counts itself under the lock, after
 * finding it must wait and before waiting, so with no waiter counted nobody
 * can miss this change: whoever waits next first sees it under the lock.
 * Skipping the broadcast saves a system call per transfer chunk. */
static void changed(LinkPipe *pipe)
{
    if (pipe->waiters) SDL_BroadcastCondition(pipe->changed);
#ifdef __EMSCRIPTEN__
    ++pipe->changes;
    emscripten_futex_wake(&pipe->changes, INT32_MAX);
#endif
}

bool link_pipe_transfer(LinkPipe *pipe, bool machine, void *data, size_t bytes, bool writing)
{
    Ring *r = &pipe->ring[machine == writing];
    uint8_t *cursor = data;
    SDL_LockMutex(pipe->lock);
    while (bytes) {
        while (!pipe->closed && (writing ? r->used == r->size : r->used == 0)) {
#ifdef __EMSCRIPTEN__
            if (!machine) {
                const int seen = pipe->changes;
                SDL_UnlockMutex(pipe->lock);
                wait_change((int *)&pipe->changes, seen);
                SDL_LockMutex(pipe->lock);
                continue;
            }
#endif
            ++pipe->waiters;
            SDL_WaitCondition(pipe->changed, pipe->lock);
            --pipe->waiters;
        }
        if (writing ? pipe->closed : r->used == 0) break;
        const size_t n = SDL_min(bytes, writing ? r->size - r->used : r->used);
        size_t at = writing ? (r->head + r->used) % r->size : r->head;
        const size_t first = SDL_min(n, r->size - at);
        if (writing) {
            memcpy(r->data + at, cursor, first);
            memcpy(r->data, cursor + first, n - first);
            r->used += n;
        } else {
            memcpy(cursor, r->data + at, first);
            memcpy(cursor + first, r->data, n - first);
            r->head = (r->head + n) % r->size;
            r->used -= n;
        }
        cursor += n;
        bytes -= n;
        changed(pipe);
    }
    SDL_UnlockMutex(pipe->lock);
    return bytes == 0;
}

void link_pipe_close(LinkPipe *pipe)
{
    SDL_LockMutex(pipe->lock);
    pipe->closed = true;
    changed(pipe);
    SDL_UnlockMutex(pipe->lock);
}

void link_pipe_destroy(LinkPipe *pipe)
{
    if (!pipe) return;
    SDL_DestroyCondition(pipe->changed);
    SDL_DestroyMutex(pipe->lock);
    free(pipe->ring[0].data);
    free(pipe->ring[1].data);
    free(pipe);
}
