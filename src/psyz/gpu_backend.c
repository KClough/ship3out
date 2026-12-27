/* G's SDK uses the classic rasterizer, without a CPU or MMIO. */
#include <stdint.h>
#include <psyz.h>
#include <libgpu.h>
#include "wipe/gpu.h"
#include "pal.h"
#include "gpu_packets.h"

const void *Psyz_GpuBackendOtagFooter(void)
{
    return &ship_gpu_otag_link_packet.header;
}

_Static_assert(sizeof(PsyzGpuWord) == 4, "GP0 payload words stay 32-bit");
_Static_assert(sizeof(OT_TYPE) == 2 * sizeof(void *), "OT links use the host ABI");

void Psyz_GpuBackendGP0(unsigned int word)
{
    gpu_gp0(word);
}

#if defined(SHIP_DS3D) && defined(DS3D_TIMING)
uint32_t ds3d_now(void);
extern uint32_t ds3d_t_dispatch, ds3d_t_dispatch_words;
#endif
void Psyz_GpuBackendGP0List(const unsigned int *words, int count)
{
#if defined(SHIP_DS3D) && defined(DS3D_TIMING)
    const uint32_t t = ds3d_now();
    gpu_gp0_list(words, count);
    ds3d_t_dispatch += ds3d_now() - t;
    ds3d_t_dispatch_words += (uint32_t)count;
#else
    gpu_gp0_list(words, count);
#endif
}

void Psyz_GpuBackendGP1(unsigned int word)
{
    gpu_gp1(word);
    ship_psyz_video_changed();
}

unsigned int Psyz_GpuBackendRead(void)
{
    return gpu_read();
}

unsigned int Psyz_GpuBackendStatus(void)
{
    /* Synchronous classic backend. */
    return 0x1C000000u | gpu_status_bits() |
           ((ship_psyz_clock()->fields & 1) ? 0x80000000u : 0);
}

#ifdef SHIP_DS3D
/* The ordering table being drawn, for the DS renderer's depth placement. */
static const void *ot_base;
static int ot_count;

void ship_gpu_ot_range(const void *base, int count)
{
    ot_base = base;
    ot_count = count;
}

/* A whole ordering table has been drawn: the DS can show it now rather
 * than at the next display change, so the geometry engine is free sooner. */
void ds3d_list_done(void);
void Psyz_GpuBackendListDone(void)
{
    ds3d_list_done();
}

void gpu_gp0_packet(const uint32_t *words, int count);
void ds3d_slot(unsigned index);
/* The DS walk: each packet's commands go straight to the GPU, and the
 * ordering-table entry before it straight to the DS renderer. */
#ifdef DS3D_TIMING
uint32_t ds3d_now(void);
uint32_t ds3d_t_packets, ds3d_n_packets;
void Psyz_GpuBackendPacket(const unsigned int *words, int count)
{
    const uint32_t t = ds3d_now();
    gpu_gp0_packet(words, count);
    ds3d_t_packets += ds3d_now() - t;
    ++ds3d_n_packets;
}
#else
void Psyz_GpuBackendPacket(const unsigned int *words, int count) { gpu_gp0_packet(words, count); }
#endif
void Psyz_GpuBackendSlot(int slot) { ds3d_slot((unsigned)slot); }
void Psyz_GpuBackendOtRange(const void **base, int *count) { *base = ot_base; *count = ot_count; }

int Psyz_GpuBackendOtSlot(const void *header)
{
    const uintptr_t at = (uintptr_t)header - (uintptr_t)ot_base;
    if (!ot_base || at % sizeof(OT_TYPE) || at / sizeof(OT_TYPE) >= (uintptr_t)ot_count) return -1;
    return (int)(at / sizeof(OT_TYPE));
}
#endif
