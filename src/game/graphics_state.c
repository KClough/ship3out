#include "graphics.h"

/* Recovered scene_state BSS views, not the guest's packed address layout.
 * FUN_8012268c loads the complete SpeedClass resource with memcpy(...,0x5c).
 * Its interior guest symbols are not separate native allocations: future
 * consumers of DAT_801d7458 and DAT_801d7498 must use pickup_enabled and route. */
_Static_assert(sizeof(SpeedClass) == 0x5c, "Speed-class resource size");
_Static_assert(offsetof(SpeedClass, pickup_enabled) == 8, "Pickup table view");
_Static_assert(offsetof(SpeedClass, route) == 0x48, "Route view");
_Static_assert(offsetof(SpeedClass, grid_azimuth_offset) == 0x52, "Grid rotation config");
_Static_assert(offsetof(SpeedClass, grid_primitive_variant) == 0x5b, "Strip UV config");
SpeedClass race_speed_class;

/* FUN_80110894 initializes exactly three records. The original allocation is
 * 0x67ec bytes: three times (175 * 36 + 64 * 40 + 2 * 4). Its host allocation
 * follows sizeof(GridPrimitiveSet), including widened links and packet alignment. */
GridPrimitiveSet scene_grid_primitives[SHIP_FRAME_PAGES];
s32 scene_sky_row_spacing;
s32 scene_sky_center_y;
s32 scene_sky_edge_drop;
SVECTOR scene_sky_vertices[26][10];
SVECTOR ship_sky_extension[SCENE_SKY_SECTORS - SCENE_SKY_ROWS - 1][10];
u32 scene_sky_colors[64][8];
s32 scene_grid_azimuth_offset;
u8 scene_clear_red;
u8 scene_clear_blue;
u8 scene_clear_green;

/* Live scalar texture allocator state; image rectangles stay fixed-width. */
u16 texture_palette_cursor_x, texture_palette_cursor_y, texture_pixels_cursor_x, texture_pixels_cursor_y;
u8 frame_clear_red, frame_clear_green, frame_clear_blue;
