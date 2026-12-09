/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "gpu_packets.h"

/* Exact scalar initializers extracted from data/gpu_state_and_display_tables.c.
 * The host linker resolves the native footer link; no runtime patch/copy. */
const ShipGpuOtagFooter ship_gpu_otag_packet = {
    .header = {
        .tag = (uintptr_t)((uint32_t)(0x04ffffff) & UINT32_C(0xffffff)),
        .len = (uintptr_t)((uint32_t)(0x04ffffff) >> 24)
    },
    .words = { 0, 0, 0, 0 }
};
const ShipGpuOtagFooter ship_gpu_otag_link_packet = {
    .header = {
        .tag = (uintptr_t)&ship_gpu_otag_packet,
        .len = (uintptr_t)((uint32_t)(0x04ffffff) >> 24)
    },
    .words = { 0x80000000, 0, 0,
        (uint32_t)(2) | ((uint32_t)(1) << 16)
    }
};

const u16 gpu_horizontal_ranges[2][5][2] = {
    { { 0x24e, 0xc4e }, { 0x258, 0xc58 }, { 0x21b, 0xc9b },
      { 0x267, 0xc67 }, { 0x26c, 0xc6c } },
    { { 0x262, 0xc62 }, { 0x270, 0xc70 }, { 0x230, 0xcb0 },
      { 0x27b, 0xc7b }, { 0x280, 0xc80 } }
};
const u8 gpu_dot_clock_multipliers[8] = { 10, 8, 7, 5, 4, 0, 0, 0 };
