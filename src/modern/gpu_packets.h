#ifndef SHIP_MODERN_GPU_PACKETS_H
#define SHIP_MODERN_GPU_PACKETS_H

#include <libgpu.h>
#include <stdint.h>

/* The retail OT footer includes four GP0 words per packet. Its second
 * template originally spans the following display-constant halfwords. */
typedef struct {
    OT_TYPE header;
    uint32_t words[4];
} ShipGpuOtagFooter;

extern const ShipGpuOtagFooter ship_gpu_otag_packet;
extern const ShipGpuOtagFooter ship_gpu_otag_link_packet;
extern const uint16_t gpu_horizontal_ranges[2][5][2];
extern const uint8_t gpu_dot_clock_multipliers[8];

#endif
