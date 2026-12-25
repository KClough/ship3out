/* Native reconstruction of SCES_028.45 8015eb90/8015ee40. Behavior checked
 * against retail, including its immediate-vs-copied argument distinction.
 * Original recovered C: ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74;
 * see src/game/UPSTREAM_NOTICE for the reconstructed-code notice. */
#include "libgpu_private.h"
#include "pal.h"
#include "psyz_memory.h"
#include <libetc.h>
#include <assert.h>
#include <string.h>

extern int SetIntrMask(int);

typedef struct {
    int (*exec)(u_long, u_long);
    u_long data, argument;
    _Alignas(u_long) unsigned char copy[84];
} QueueEntry;

static QueueEntry queue[64];
static unsigned head, tail;

bool ship_psyz_queue_memory(ShipPsyzVisit visit, void *ctx)
{
    /* Queued race packets refer to the fixed race arenas or the entry's
     * own inline copy. Keep the DMA continuation, not just the FIFO. */
    return visit(ctx, &head, sizeof head) && visit(ctx, &tail, sizeof tail) &&
           visit(ctx, queue, sizeof queue);
}

static void DrainInterrupt(void)
{
    Psyz_GpuExeque();
}

int Psyz_GpuQueueCount(void) { return (int)((head - tail) & 63); }

void Psyz_GpuQueueReset(void)
{
    head = tail = 0;
    Psyz_GpuFront.busy = 0;
}

int Psyz_GpuDrainQueue(void)
{
    if (Psyz_GpuDmaBusy()) return 1;
    int mask = SetIntrMask(0);
    while (head != tail && !Psyz_GpuDmaBusy()) {
        if (((tail + 1) & 63) == head && !Psyz_GpuFront.drawSyncCb)
            DMACallback(2, NULL);
        QueueEntry *entry = &queue[tail];
        entry->exec(entry->data, entry->argument);
        tail = (tail + 1) & 63;
    }
    SetIntrMask(mask);
    if (head == tail && !Psyz_GpuDmaBusy() && Psyz_GpuFront.busy &&
        Psyz_GpuFront.drawSyncCb) {
        Psyz_GpuFront.busy = 0;
        Psyz_GpuFront.drawSyncCb();
    }
    return Psyz_GpuQueueCount();
}

int Psyz_GpuQueue(int (*exec)(u_long, u_long), u_long p1, int len, u_long p2)
{
    assert(len >= 0 && (size_t)len <= sizeof queue[0].copy);
    while (((head + 1) & 63) == tail) {
        Psyz_GpuDrainQueue();
        if (Psyz_GpuDmaBusy()) ship_psyz_advance_to(ship_psyz_clock()->next_field);
    }
    int mask = SetIntrMask(0);
    Psyz_GpuFront.busy = 1;
    if (!Psyz_GpuFront.queue_enabled ||
        (head == tail && !Psyz_GpuDmaBusy() && !Psyz_GpuFront.drawSyncCb)) {
        /* The real immediate path passes the caller's RECT directly. Only
         * queued arguments are copied; hiding this mutation breaks parity. */
        exec(p1, p2);
        SetIntrMask(mask);
        return 0;
    }
    DMACallback(2, DrainInterrupt);
    QueueEntry *entry = &queue[head];
    if (len) {
        memcpy(entry->copy, (const void*)p1, (size_t)len);
        entry->data = (u_long)entry->copy;
    } else {
        entry->data = p1;
    }
    entry->argument = p2;
    entry->exec = exec;
    head = (head + 1) & 63;
    SetIntrMask(mask);
    Psyz_GpuDrainQueue();
    return Psyz_GpuQueueCount();
}
