#include "heap.h"

/* Native storage for the heap aliases in race_state/scene_state and main's
 * startup assignments (FUN_80116128). */
heap_blk *ship_temp_heap;
heap_blk *ship_main_heap;
heap_blk *ship_active_heap;
u8 *ship_heap_temp_end;
u8 *ship_heap_main_end;

/* loading_screen_and_stream_state's mutable stream threshold. */
s32 stream_threshold = 0x00800000;

void ship_heap_init(void *temp, u32 temp_bytes, void *main, u32 main_bytes)
{
    ship_temp_heap = temp;
    ship_main_heap = main;
    ship_active_heap = main;
    ship_heap_temp_end = (u8 *)temp + temp_bytes;
    ship_heap_main_end = (u8 *)main + main_bytes;
    stream_threshold = 0x00800000;
    ship_heap_reset(main, 0);
    ship_heap_reset(temp, 0);
}
