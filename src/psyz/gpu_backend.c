/* G's SDK uses the classic rasterizer, without a CPU or MMIO. */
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

void Psyz_GpuBackendGP0Words(const unsigned char *bytes, unsigned long count)
{
    gpu_gp0_words(bytes, count);
}

void Psyz_GpuBackendGP0List(const unsigned int *words, int count)
{
    gpu_gp0_list(words, count);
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
