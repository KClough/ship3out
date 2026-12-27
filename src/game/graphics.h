#ifndef SHIP_GAME_GRAPHICS_H
#define SHIP_GAME_GRAPHICS_H

#include <libgte.h>
#include <libgpu.h>
#include "types/grid_primitive_set.h"
#include "renderer.h"
#include "speed_class.h"
#include "wipe/scene.h"


/* Original texture resource halfwords: [1] is tpage, [2] is clut.
 * This is a host pointer to that resource, never a PS1 integer address. */
void ship_grid_primitives_init(GridPrimitiveSet *record, const u16 *texture); /* Retail: FUN_8012dcb4. */
/* 8012da10: backdrop colour table and strip vertices from the 64x8 RGB
 * resource (column 0 rewritten with the clamped colour) and DAT_801d7450's
 * heights; modes 1, 13 and 14 also store the clamped primitive colour. */
void ship_backdrop_setup(uint8_t *data, int32_t mode);

/* Original scene BSS, with packet-bearing allocations resized for the native
 * ABI. SpeedClass is loaded by the game from an entire 0x5c-byte resource;
 * callers must populate that real configuration before building packets. */
extern GridPrimitiveSet scene_grid_primitives[SHIP_FRAME_PAGES]; /* Retail: DAT_801d7658. */
extern s32 scene_sky_row_spacing; /* Retail: DAT_801dde44. */
extern s32 scene_sky_center_y; /* Retail: DAT_801dde48. */
extern s32 scene_sky_edge_drop; /* Retail: DAT_801dde4c. */
extern SVECTOR scene_sky_vertices[26][10]; /* Retail: DAT_801dde50. */
extern SVECTOR ship_sky_extension[SCENE_SKY_SECTORS - SCENE_SKY_ROWS - 1][10];
extern u32 scene_sky_colors[64][8]; /* Retail: DAT_801de670. */
extern s32 scene_grid_azimuth_offset; /* Retail: DAT_801dee70. */
extern u8 scene_clear_red; /* Retail: DAT_801dee74. */
extern u8 scene_clear_blue; /* Retail: DAT_801dee78. */
extern u8 scene_clear_green; /* Retail: DAT_801dee7c. */

#endif
