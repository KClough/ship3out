#ifndef SHIP_MODERN_HUD_CORNERS_H
#define SHIP_MODERN_HUD_CORNERS_H
#include "quad_texture.h"
#include <stdint.h>

/* Four (u,v) or (x,y) corner pairs in packet order 0..3. The retail helpers
 * take the eight halfwords as separate pointers; callers never alias them. */
typedef int16_t ShipHudCorners[4][2];

/* 80110198: the resource's eight UV halfwords at +0x16..+0x24, high bytes
 * included (packet stores keep the low byte). */
void ship_hud_corners_load(const QuadTextureResource *, ShipHudCorners);
/* 8011024c: exchange the first coordinates of corners 0/1 and 2/3. */
void ship_hud_corners_mirror(ShipHudCorners);
/* 801102b8: exchange the second coordinates of corners 0/2 and 1/3. */
void ship_hud_corners_flip(ShipHudCorners);
/* 80110324: corners 0,1,2,3 become the old 2,0,3,1. */
void ship_hud_corners_rotate(ShipHudCorners);
/* 80110390: corners 0,1,2,3 become the old 1,3,0,2. */
void ship_hud_corners_rotate_back(ShipHudCorners);
#endif
