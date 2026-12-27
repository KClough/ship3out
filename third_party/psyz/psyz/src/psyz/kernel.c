// SPDX-License-Identifier: MPL-2.0
// M's single-machine-thread PSY-Z kernel. Time is explicit PAL clock ticks;
// callbacks never come from host timers, worker threads or catch-up limits.
#include <psyz.h>
#include <kernel.h>
#include <libapi.h>
#include <libetc.h>
#include "pal.h"
#include "psyz_memory.h"
#include "tick_scale.h"
#include "pad_native.h"
#include "wipe/pal.h"
#include "wipe/gpu.h"
#include "libgpu_private.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

#define EVENT_COUNT 16
#define IRQ_COUNT 11
#define IRQ_DMA 3
#define IRQ_COUNTER0 4
#define IRQ_ALL ((1u << IRQ_COUNT) - 1)

typedef struct {
    unsigned status, desc, spec;
    long mode;
    long (*handler)();
} Event;

typedef struct {
    uint64_t elapsed, emitted, next;
    uint32_t target;
    unsigned index;
    int configured, interrupt, system, gate;
} Counter;

typedef struct { unsigned desc, spec; } PendingEvent;
static void DispatchVSync(void);
static void DispatchDMA(void);

static void (*host_field_boundary)(void);
static int gpu_finish_in_field;
static struct {
    uint32_t field_fraction;
    ShipPsyzClock clock;
    uint64_t timer_cpu, timer_gpu;
    uint32_t timer_fraction;
    GpuTiming timer_video;
    int timer_video_ready;
    Event events[EVENT_COUNT];
    Counter counters[3];
    unsigned irq_mask, saved_mask, latched, dma_pending;
    int running, critical, in_interrupt;
    unsigned atomic_work;
    void (*irq[IRQ_COUNT])(void);
    void (*dma[7])(void);
    void (*vsync[8])(void);
    PendingEvent pending[32];
    unsigned pending_head, pending_count;
    void (*posted[16])(void);
    unsigned posted_head, posted_count;
    long auto_ack[4];
    long video_mode;
    struct {
        void (*run)(unsigned frames);
        uint64_t first, field, boundary, remainder, produced;
    } audio;
} state = {
    .irq_mask = 1 | (1u << IRQ_DMA), .running = 1,
    .irq = {[0] = DispatchVSync, [IRQ_DMA] = DispatchDMA},
    .auto_ack = {1, 1, 1, 1},
};

bool ship_psyz_kernel_memory(ShipPsyzVisit visit, void *ctx)
{
    /* IRQ registrations and pending callbacks belong to the emulated
     * kernel. The host's field-boundary hook is not a kernel registration. */
    return visit(ctx, &state, sizeof state) &&
           visit(ctx, &gpu_finish_in_field, sizeof gpu_finish_in_field);
}

/* One SPU sample per 768 master ticks on I's rational PAL timeline
 * (hal.c): every boundary after the anchor adds exactly NUM/DEN ticks. The
 * remainder is kept below one sample in DEN units, so no uptime overflows. */
#define AUDIO_UNIT (768u * PSX_FRAME_PAL_DEN)

static uint64_t AudioBoundary(void)
{
    while (state.audio.field < state.clock.fields) {
        ++state.audio.field;
        state.audio.remainder += PSX_FRAME_PAL_NUM;
        state.audio.boundary += state.audio.remainder / AUDIO_UNIT;
        state.audio.remainder %= AUDIO_UNIT;
    }
    return state.audio.boundary;
}

/* Field-locked, as E runs GooseStation (GOOSE_AUDIO_LOCK): a field's samples
 * mint when the next field begins, after every register access the field
 * made, so those accesses see the SPU as the previous field left it. */
static void AudioMint(void)
{
    if (!state.audio.run || state.clock.fields < state.audio.first) return;
    uint64_t target = AudioBoundary();
    if (target <= state.audio.produced) return;
    uint64_t frames = target - state.audio.produced;
    state.audio.produced = target;
    state.audio.run((unsigned)frames);
}

static Event *EventAt(long id)
{
    unsigned slot = (unsigned long)id & 0xffff;
    return slot < EVENT_COUNT ? &state.events[slot] : NULL;
}

static void Deliver(unsigned desc, unsigned spec)
{
    for (unsigned i = 0; i < EVENT_COUNT; ++i) {
        Event *event = &state.events[i];
        if (event->status != EvStACTIVE || event->desc != desc || event->spec != spec)
            continue;
        if (event->mode == EvMdNOINTR)
            event->status = EvStALREADY;
        else if (event->mode == EvMdINTR && event->handler)
            event->handler();
    }
}

static void ServiceLine(unsigned line)
{
    state.latched &= ~(1u << line);
    if (line == 0) {
        Deliver(RCntCNT3, EvSpINT);
        Deliver(HwVBLANK, EvSpTRAP);
    } else if (line >= IRQ_COUNTER0 && line < IRQ_COUNTER0 + 3) {
        Deliver(RCntCNT0 + line - IRQ_COUNTER0, EvSpINT);
    }
    if (state.irq[line]) state.irq[line]();
}

static void ServicePending(void)
{
    if (state.in_interrupt || state.critical || state.atomic_work) return;
    state.in_interrupt = 1;
    for (;;) {
        unsigned ready = state.latched & state.irq_mask;
        if (ready) {
            ServiceLine((unsigned)__builtin_ctz(ready));
        } else if (state.pending_count) {
            PendingEvent event = state.pending[state.pending_head];
            state.pending_head = (state.pending_head + 1) % 32;
            --state.pending_count;
            Deliver(event.desc, event.spec);
        } else if (state.posted_count) {
            void (*callback)(void) = state.posted[state.posted_head];
            state.posted_head = (state.posted_head + 1) % 16;
            --state.posted_count;
            callback();
        } else break;
    }
    state.in_interrupt = 0;
}

/* SDK counters use elapsed source-clock phase, not I's register upcounter.
 * Retail SetRCnt writes 0x48/0x148/0x248 (+ IRQ and optional gate): target is
 * visible, then reset holds zero twice. See psx-spx's target=1 waveform. */
static uint64_t CounterSource(const Counter *counter, uint64_t cpu, uint64_t gpu)
{
    if (counter->system) return cpu;
    if (counter->index == 2) return cpu / 8;
    uint32_t line = state.timer_video.pal ? 3406 : 3413;
    uint64_t lines = gpu / line;
    if (counter->index == 1) return lines;
    uint32_t divider = state.timer_video.dot_divider;
    uint32_t per_line = line == 3406 && divider == 8 ? 426 : line / divider;
    return lines * per_line + (gpu - lines * line) / divider;
}

static uint32_t CounterWindow(const Counter *counter, uint32_t *period)
{
    const GpuTiming *v = &state.timer_video;
    uint32_t line = v->pal ? 3406 : 3413;
    if (counter->index == 0) {
        *period = line;
        return v->horizontal_end > v->horizontal_start
            ? v->horizontal_end - v->horizontal_start : 0;
    }
    *period = line * (v->pal ? 314 : 263);
    return v->vertical_end > v->vertical_start
        ? (v->vertical_end - v->vertical_start) * line : 0;
}

static uint64_t CounterGpuDeadline(uint64_t gpu)
{
    uint64_t delta = (gpu - state.timer_gpu) * 451584u - state.timer_fraction;
    uint32_t rate = 709379 /* Fixed PAL console oscillator, even in NTSC output mode. */;
    return state.timer_cpu + delta / rate + (delta % rate != 0);
}

static uint64_t CounterGateDeadline(const Counter *counter)
{
    uint32_t period;
    uint32_t width = CounterWindow(counter, &period);
    if (!width || width >= period) return UINT64_MAX;
    uint32_t phase = state.timer_gpu % period;
    uint32_t edge = phase < period - width ? period - width : period;
    return CounterGpuDeadline(state.timer_gpu + edge - phase);
}

static int CounterRunning(const Counter *counter)
{
    if (!counter->gate) return 1;
    uint32_t period;
    uint32_t width = CounterWindow(counter, &period);
    return width && state.timer_gpu % period >= period - width;
}

static void AdvanceCounters(uint64_t ticks)
{
    if (!state.timer_video_ready) {
        gpu_timing(&state.timer_video);
        state.timer_video_ready = 1;
    }
    while (state.timer_cpu < ticks) {
        uint64_t end = ticks;
        for (unsigned i = 0; i < 2; ++i) {
            const Counter *c = &state.counters[i];
            if (c->configured && c->gate) {
                uint64_t edge = CounterGateDeadline(c);
                if (edge < end) end = edge;
            }
        }
        uint64_t delta = end - state.timer_cpu;
        uint32_t rate = 709379 /* Fixed PAL console oscillator, even in NTSC output mode. */;
        uint64_t tail = delta % 451584u * rate;
        uint64_t gpu = state.timer_gpu + ship_tick_scale(delta, rate, 451584, false)
            + (tail + state.timer_fraction) / 451584u - tail / 451584u;
        for (unsigned i = 0; i < 3; ++i) {
            Counter *c = &state.counters[i];
            if (c->configured && CounterRunning(c))
                c->elapsed += CounterSource(c, end, gpu) -
                              CounterSource(c, state.timer_cpu, state.timer_gpu);
        }
        state.timer_fraction = (tail + state.timer_fraction) % 451584u;
        state.timer_gpu = gpu;
        state.timer_cpu = end;
    }
}

static void CounterNext(Counter *counter)
{
    uint32_t period = counter->target + 2;
    uint64_t phase = counter->elapsed % period;
    uint64_t left = (counter->target + 1u + period - phase) % period;
    if (!left) left = period;
    counter->next = UINT64_MAX;
    if (CounterRunning(counter)) {
        uint64_t source = CounterSource(counter, state.timer_cpu, state.timer_gpu) + left;
        if (counter->system) counter->next = source;
        else if (counter->index == 2) counter->next = source * 8;
        else {
            uint32_t line = state.timer_video.pal ? 3406 : 3413;
            uint64_t gpu;
            if (counter->index == 1) gpu = source * line;
            else {
                uint32_t divider = state.timer_video.dot_divider;
                uint32_t per_line = line == 3406 && divider == 8 ? 426 : line / divider;
                uint64_t lines = (source - 1) / per_line;
                uint32_t edge = (source - lines * per_line) * divider;
                gpu = lines * line + (edge < line ? edge : line);
            }
            counter->next = CounterGpuDeadline(gpu);
        }
    }
    if (counter->gate) {
        uint64_t edge = CounterGateDeadline(counter);
        if (edge < counter->next) counter->next = edge;
    }
}

static void LatchTimers(void)
{
    for (unsigned i = 0; i < 3; ++i) {
        Counter *counter = &state.counters[i];
        if (!counter->configured || !counter->interrupt) continue;
        uint64_t events = counter->elapsed < counter->target + 1u ? 0
            : 1 + (counter->elapsed - counter->target - 1u) / (counter->target + 2u);
        if (events != counter->emitted) {
            state.latched |= 1u << (IRQ_COUNTER0 + i);
            counter->emitted = events;
        }
        CounterNext(counter);
    }
}

void ship_psyz_video_changed(void)
{
    AdvanceCounters(state.clock.ticks);
    gpu_timing(&state.timer_video);
    for (unsigned i = 0; i < 3; ++i)
        if (state.counters[i].configured) CounterNext(&state.counters[i]);
}

static uint64_t NextDeadline(void)
{
    uint64_t next = state.clock.next_field;
    if (!state.critical) {
        for (unsigned i = 0; i < 3; ++i) {
            const Counter *counter = &state.counters[i];
            if (counter->configured && counter->interrupt &&
                (state.irq_mask & (1u << (IRQ_COUNTER0 + i))) && counter->next < next)
                next = counter->next;
        }
    }
    return next;
}

const ShipPsyzClock *ship_psyz_clock(void) { return &state.clock; }

static void ScheduleField(void)
{
    const uint64_t fraction = state.field_fraction + PSX_FRAME_PAL_NUM % PSX_FRAME_PAL_DEN;
    state.clock.next_field = state.clock.ticks + PSX_FRAME_PAL + (fraction >= PSX_FRAME_PAL_DEN);
    state.clock.frame_base = state.clock.next_field - (gpu_pal() ? PSX_FRAME_PAL : PSX_FRAME_NTSC);
}

uint32_t ship_psyz_field_phase(void) { return state.field_fraction; }

void ship_psyz_field_phase_set(uint32_t phase)
{
    assert(state.clock.fields && phase < PSX_FRAME_PAL_DEN &&
           state.clock.next_field - state.clock.ticks >= PSX_FRAME_PAL);
    state.field_fraction = phase;
    ScheduleField();
}

bool ship_psyz_interrupts_enabled(void)
{
    return !state.critical && !state.in_interrupt;
}

void ship_psyz_clock_reset(void)
{
    memset(&state, 0, sizeof state);
    state.irq_mask = 1 | (1u << IRQ_DMA);
    state.running = 1;
    state.irq[0] = DispatchVSync;
    state.irq[IRQ_DMA] = DispatchDMA;
    for (unsigned i = 0; i < 4; ++i) state.auto_ack[i] = 1;
    gpu_finish_in_field = 0;
}

void ship_psyz_field_boundary(void (*boundary)(void))
{
    host_field_boundary = boundary;
}

void ship_psyz_gpu_finish_in_field(void)
{
    gpu_finish_in_field = 1;
}

void ship_psyz_audio_start(void (*run)(unsigned frames))
{
    memset(&state.audio, 0, sizeof state.audio);
    state.audio.run = run;
    // The anchor is this field's boundary, or tick 0's before any field;
    // the elapsed part of a running field (capped at one field) is never
    // minted retroactively.
    state.audio.first = state.audio.field = state.clock.fields ? state.clock.fields : 1;
    if (state.clock.fields) {
        uint64_t elapsed = state.clock.ticks > state.clock.frame_base
            ? state.clock.ticks - state.clock.frame_base : 0;
        uint64_t part = elapsed * PSX_FRAME_PAL_DEN;
        if (part > PSX_FRAME_PAL_NUM) part = PSX_FRAME_PAL_NUM;
        state.audio.produced = AudioBoundary() + (state.audio.remainder + part) / AUDIO_UNIT;
    }
}

#ifdef DS3D_TIMING
#define ship_psyz_advance_to ship_psyz_advance_to_
#define ship_psyz_advance_by ship_psyz_advance_by_
void ship_psyz_advance_to_(uint64_t ticks);
#endif
void ship_psyz_advance_to(uint64_t ticks)
{
    assert(ticks >= state.clock.ticks);
    for (;;) {
        uint64_t next = NextDeadline();
        if (next > ticks) break;
        AdvanceCounters(next);
        state.clock.ticks = next;
        int field = next == state.clock.next_field;
        if (field && gpu_finish_in_field) {
            gpu_finish_in_field = 0;
            Psyz_GpuField();
        }
        if (field) {
            // Zero is I's tick_clock bootstrap boundary.
            if (state.clock.fields++)
                state.field_fraction = (state.field_fraction + PSX_FRAME_PAL_NUM % PSX_FRAME_PAL_DEN) %
                    PSX_FRAME_PAL_DEN;
            ScheduleField();
            if (!host_field_boundary) gpu_scanout();
            state.latched |= 1;
        }
        AudioMint();
        LatchTimers();
        if (field && host_field_boundary) host_field_boundary();
        if (field) {
            Psyz_PadField();
            Psyz_GpuField();
        }
        ServicePending();
    }
    // A blocking SDK transfer inside an IRQ may advance past its caller's
    // target. Never rewind the clock when the interrupted advance resumes.
    if (state.clock.ticks < ticks) {
        AdvanceCounters(ticks);
        state.clock.ticks = ticks;
    }
    AudioMint();
    LatchTimers();
    ServicePending();
}

void ship_psyz_advance_by(uint32_t ticks)
{
    do {
        uint64_t target = state.clock.ticks + ticks;
        const uint64_t next = NextDeadline();
        if (next < target) target = next;
        const uint32_t retired = (uint32_t)(target - state.clock.ticks);
        ship_psyz_advance_to(target);
        /* Callback work is additional, never credit toward the caller's
         * remaining budget. AdvanceTo remains the absolute-wait interface. */
        ticks -= retired;
    } while (ticks);
}

#ifdef DS3D_TIMING
#undef ship_psyz_advance_to
#undef ship_psyz_advance_by
extern uint32_t ds3d_now(void);
uint32_t psyz_t_advance, psyz_n_advance;
static unsigned psyz_depth;
void ship_psyz_advance_to(uint64_t ticks)
{
    const uint32_t t0 = psyz_depth++ ? 0 : ds3d_now();
    ship_psyz_advance_to_(ticks);
    if (!--psyz_depth) { psyz_t_advance += ds3d_now() - t0; ++psyz_n_advance; }
}
void ship_psyz_advance_by(uint32_t ticks)
{
    const uint32_t t0 = psyz_depth++ ? 0 : ds3d_now();
    ship_psyz_advance_by_(ticks);
    if (!--psyz_depth) { psyz_t_advance += ds3d_now() - t0; ++psyz_n_advance; }
}
#endif

void ship_psyz_atomic_begin(void)
{
    ++state.atomic_work;
}

void ship_psyz_atomic_end(void)
{
    assert(state.atomic_work);
    --state.atomic_work;
    ServicePending();
}

void ship_psyz_advance_atomic(uint32_t ticks)
{
    ship_psyz_atomic_begin();
    ship_psyz_advance_by(ticks);
    ship_psyz_atomic_end();
}

void Psyz_KernelPoll(void) { ServicePending(); }

void Psyz_KernelVBlank(void)
{
    Psyz_PadField();
    state.latched |= 1;
    ServicePending();
}

void Psyz_KernelDmaComplete(int channel)
{
    if (channel < 0 || channel >= 7 || !state.dma[channel]) return;
    state.dma_pending |= 1u << channel;
    state.latched |= 1u << IRQ_DMA;
    ServicePending();
}

void Psyz_KernelRaise(unsigned desc, unsigned spec)
{
    assert(state.pending_count < sizeof state.pending / sizeof *state.pending);
    state.pending[(state.pending_head + state.pending_count) % 32] = (PendingEvent){desc, spec};
    ++state.pending_count;
    ServicePending();
}

void Psyz_KernelPost(void (*callback)(void))
{
    if (!callback) return;
    assert(state.posted_count < sizeof state.posted / sizeof *state.posted);
    state.posted[(state.posted_head + state.posted_count) % 16] = callback;
    ++state.posted_count;
    ServicePending();
}

void PS1_EnterCriticalSection(void) { state.critical = 1; }

void SwEnterCriticalSection(void)
{
    /* Retail clears SR.IEc and SR.IM2 together. Native pending IRQs remain
     * latched; the game owns its separate nesting counter. */
    state.critical = 1;
}

void SwExitCriticalSection(void)
{
    /* Like the retail OR 0x401, this enables rather than restoring an old
     * mask. Deliver pending work only after the native gate is open. */
    state.critical = 0;
    ServicePending();
}

void PS1_ExitCriticalSection(void)
{
    state.critical = 0;
    ServicePending();
}

long OpenEvent(unsigned long desc, long spec, long mode, long (*handler)())
{
    for (unsigned i = 0; i < EVENT_COUNT; ++i) {
        Event *event = &state.events[i];
        if (event->status == EvStUNUSED) {
            *event = (Event){EvStWAIT, (unsigned)desc, (unsigned)spec, mode, handler};
            return (long)(DescEV | i);
        }
    }
    return -1;
}

long CloseEvent(long id)
{
    Event *event = EventAt(id);
    if (!event) return 0;
    event->status = EvStUNUSED;
    return 1;
}

long EnableEvent(long id)
{
    Event *event = EventAt(id);
    if (!event) return 0;
    if (event->status != EvStUNUSED) event->status = EvStACTIVE;
    return 1;
}

long DisableEvent(long id)
{
    Event *event = EventAt(id);
    if (!event) return 0;
    if (event->status != EvStUNUSED) event->status = EvStWAIT;
    return 1;
}

long TestEvent(long id)
{
    Event *event = EventAt(id);
    ServicePending();
    if (!event || event->status != EvStALREADY) return 0;
    event->status = EvStACTIVE;
    return 1;
}

long WaitEvent(long id)
{
    Event *event = EventAt(id);
    if (!event) return 0;
    int critical = state.critical;
    if (critical) PS1_ExitCriticalSection();
    while (event->status == EvStACTIVE) ship_psyz_advance_to(NextDeadline());
    long result = TestEvent(id);
    if (critical) PS1_EnterCriticalSection();
    return result;
}

void DeliverEvent(unsigned desc, unsigned spec)
{
    int interrupted = state.in_interrupt;
    state.in_interrupt = 1;
    Deliver(desc, spec);
    state.in_interrupt = interrupted;
    ServicePending();
}

void UnDeliverEvent(unsigned desc, unsigned spec)
{
    for (unsigned i = 0; i < EVENT_COUNT; ++i) {
        Event *event = &state.events[i];
        if (event->desc == desc && event->spec == spec && event->mode == EvMdNOINTR &&
            event->status == EvStALREADY) event->status = EvStACTIVE;
    }
}

long SetRCnt(long spec, unsigned short target, long mode)
{
    unsigned i = (unsigned)spec & 0xffff;
    if (i >= 3) return 0;
    Counter *counter = &state.counters[i];
    AdvanceCounters(state.clock.ticks);
    *counter = (Counter){.target = target, .index = i, .configured = 1,
        .interrupt = (mode & RCntMdINTR) != 0, .system = (mode & RCntMdSC) != 0,
        .gate = i < 2 && (mode & RCntMdGATE) != 0};
    CounterNext(counter);
    return 1;
}

uint16_t ship_psyz_counter_read(unsigned index)
{
    if (index >= 3 || !state.counters[index].configured) return 0;
    const Counter *counter = &state.counters[index];
    uint64_t phase = counter->elapsed % (counter->target + 2u);
    return phase < 2 ? 0 : (uint16_t)(phase - 1);
}

long GetRCnt(long spec)
{
    unsigned index = (unsigned)spec & 0xffff;
    if (index >= 3) {
        /* Retail 80162c80: taken rejection branch, including delay slots. */
        ship_psyz_advance_to(state.clock.ticks + 7);
        return 0;
    }
    /* Retail 80162ca0 samples after eight instructions. Five more retire
     * the load and return. These are I's instruction-policy ticks, not
     * measured CPU cycles or a host delay. Service crossed deadlines. */
    ship_psyz_advance_to(state.clock.ticks + 8);
    long value = ship_psyz_counter_read(index);
    ship_psyz_advance_to(state.clock.ticks + 5);
    return value;
}

long ResetRCnt(long spec)
{
    unsigned i = (unsigned)spec & 0xffff;
    if (i >= 3) return 0;
    Counter *counter = &state.counters[i];
    counter->elapsed = counter->emitted = 0;
    if (counter->configured) CounterNext(counter);
    return 1;
}

long StartRCnt(long spec)
{
    unsigned i = (unsigned)spec & 0xffff;
    if (i > 3) return 0;
    state.irq_mask |= 1u << (i == 3 ? 0 : IRQ_COUNTER0 + i);
    ServicePending();
    return i != 3;
}

long StopRCnt(long spec)
{
    unsigned i = (unsigned)spec & 0xffff;
    if (i > 3) return 0;
    state.irq_mask &= ~(1u << (i == 3 ? 0 : IRQ_COUNTER0 + i));
    return 1;
}

long ChangeClearRCnt(long timer, long flag)
{
    if (timer < 0 || timer >= 4) return 0;
    long previous = state.auto_ack[timer];
    state.auto_ack[timer] = flag;
    return previous;
}

static void DispatchDMA(void)
{
    unsigned completed = state.dma_pending;
    state.dma_pending = 0;
    for (unsigned i = 0; i < 7; ++i)
        if ((completed & (1u << i)) && state.dma[i]) state.dma[i]();
}

static void DispatchVSync(void)
{
    for (unsigned i = 0; i < 8; ++i)
        if (state.vsync[i]) state.vsync[i]();
}

intptr_t VSyncCallbacks(int channel, void (*callback)())
{
    if (channel < 0 || channel >= 8) return 0;
    void (*previous)(void) = state.vsync[channel];
    state.vsync[channel] = callback;
    return (intptr_t)previous;
}

intptr_t VSyncCallback(void (*callback)()) { return VSyncCallbacks(4, callback); }

void *DMACallback(int channel, void (*callback)())
{
    if (channel < 0 || channel >= 7) return NULL;
    void (*previous)(void) = state.dma[channel];
    state.dma[channel] = callback;
    if (!callback) state.dma_pending &= ~(1u << channel);
    // startIntrDMA installs IRQ3 once. DMACallback only changes a DICR
    // channel, never I_MASK; registering while a queue borrows I_MASK=0
    // must not lose completion when that temporary mask is restored.
    ServicePending();
    return (void *)previous;
}

void *InterruptCallback(int irq, void (*callback)())
{
    if (irq < 0 || irq >= IRQ_COUNT) return NULL;
    void (*previous)(void) = state.irq[irq];
    state.irq[irq] = callback;
    if (callback) state.irq_mask |= 1u << irq;
    else state.irq_mask &= ~(1u << irq);
    ServicePending();
    return (void *)previous;
}

int SetIntrMask(int mask)
{
    unsigned previous = state.irq_mask;
    state.irq_mask = (unsigned)mask & IRQ_ALL;
    ServicePending();
    return (int)previous;
}

int GetIntrMask(void) { return (int)state.irq_mask; }

int ResetCallback(void)
{
    if (state.running) return 0;
    memset(state.irq, 0, sizeof state.irq);
    memset(state.vsync, 0, sizeof state.vsync);
    memset(state.dma, 0, sizeof state.dma);
    state.dma_pending = 0;
    state.irq[0] = DispatchVSync;
    state.irq[IRQ_DMA] = DispatchDMA;
    state.irq_mask = 1 | (1u << IRQ_DMA);
    state.latched = 0;
    state.running = 1;
    return 1;
}

int StopCallback(void)
{
    if (!state.running) return 0;
    state.saved_mask = state.irq_mask;
    state.irq_mask = state.latched = state.dma_pending = 0;
    state.running = 0;
    return 1;
}

int RestartCallback(void)
{
    if (state.running) return 0;
    state.irq_mask = state.saved_mask;
    state.running = 1;
    ServicePending();
    return 1;
}

int CheckCallback(void) { return state.in_interrupt; }

long GetVideoMode(void) { return state.video_mode; }
long SetVideoMode(long mode)
{
    long previous = state.video_mode;
    state.video_mode = mode;
    return previous;
}

int VSync(int mode)
{
    if (!state.in_interrupt) ship_psyz_advance_to(state.clock.ticks);
    if (mode == -1) return (int)(uint32_t)state.clock.fields;
    // I's hal_vsync defines callback CPU duration as uncharged (zero),
    // including waits. Preserve that SDK contract, not host elapsed time.
    if (mode == -2) return 0;
    if (mode == 1) return (int)((state.clock.ticks - state.clock.frame_base) >> 3) & 0xffff;
    uint64_t target = state.clock.fields + (mode <= 0 ? 1u : (unsigned)mode);
    if (!state.in_interrupt)
        while (state.clock.fields < target) ship_psyz_advance_to(state.clock.next_field);
    return (int)(uint32_t)target;
}
