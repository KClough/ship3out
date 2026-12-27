#ifndef SHIP_PSYZ_PAL_H
#define SHIP_PSYZ_PAL_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t ticks;
    uint64_t fields;
    uint64_t next_field;
    uint64_t frame_base;
} ShipPsyzClock;

/* One machine thread owns the clock and SDK. No host timer or worker thread
 * can inject events. AdvanceTo services every intervening PAL boundary and
 * enabled timer deadline, even during a long host stall or turbo run. */
void ship_psyz_clock_reset(void);
/* Host boundary after audio, before pad/DMA/IRQ callbacks. Takes ownership
 * of scanout and may yield this thread, but never advances the clock.
 * NULL restores the default scanout; survives clock reset. */
void ship_psyz_field_boundary(void (*boundary)(void));
void ship_psyz_advance_to(uint64_t ticks);
/* Retire native game/SDK work from the current clock. The platform services
 * the same deadlines as AdvanceTo; no guest image or host timer is involved. */
#ifdef SHIP_PSX
/* Hardware advances while the CPU works. Keep shared stores on the
 * correct side of boundaries visible to interrupt callbacks. */
static inline void ship_psyz_advance_by(uint32_t ticks) { __asm__ volatile ("" ::: "memory"); }
#define ship_psyz_advance_atomic ship_psyz_advance_by
#else
void ship_psyz_advance_by(uint32_t ticks);
/* Indivisible work (for example a call/return with its delay slot). Devices
 * still advance; pending callbacks run only when the bounded span finishes. */
void ship_psyz_advance_atomic(uint32_t ticks);
#endif
/* Bound a pair containing a bus operation in its delay slot. These scopes
 * defer dispatch only; devices and the caller's real work still advance. */
void ship_psyz_atomic_begin(void);
void ship_psyz_atomic_end(void);
/* SPU output on this clock: `run` mixes that many 44.1 kHz frames (spu_run,
 * or the game's mixer with CD input). A field's frames mint when the next
 * field begins, before timers, field work or callbacks run, so every register
 * access inside a field sees the SPU as the previous field left it (E's
 * GOOSE_AUDIO_LOCK order). NULL stops production; reset also stops it. */
void ship_psyz_audio_start(void (*run)(unsigned frames));
const ShipPsyzClock *ship_psyz_clock(void);
/* Fractional PAL ticks at the current field boundary (in PSX_FRAME_PAL_DEN
 * units). Direct race entry restores this once at the boundary, without
 * shifting the clock, timers, or field number. */
uint32_t ship_psyz_field_phase(void);
void ship_psyz_field_phase_set(uint32_t phase);
/* GP1 changes only supply clock inputs; counter state remains G-owned. */
void ship_psyz_video_changed(void);
/* Instantaneous G-owned device value at the current clock. GetRCnt is the
 * timed SDK front end; register-boundary checks use this device interface. */
uint16_t ship_psyz_counter_read(unsigned index);
/* CP0 IE equivalent for native game nesting; includes IRQ-handler masking. */
bool ship_psyz_interrupts_enabled(void);

/* Retail DMA2 completion is latched at the next PAL field. */
const void *Psyz_GpuBackendOtagFooter(void);
/* The GPU DMA in flight completes before this field ends, ahead of the next
 * field's VSync, rather than after it. */
void ship_psyz_gpu_finish_in_field(void);
/* Retire native GPU DMA now, only for live menus that own their field. */
void Psyz_GpuField(void);
/* PutDispEnv calls so far. Observation only: tells a display the frame
 * queue flipped to from one put since by other code (boot, movies). */
uint32_t ship_psyz_display_puts(void);

#endif
