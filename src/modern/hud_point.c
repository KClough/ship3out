/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_packets.h"
#include "ship_abort.h"
void ship_hud_point(ShipHudPackets *hud,s16 x,s16 y,u8 r,u8 g,u8 b,s32 z,u8 semi)
{
    if(hud->point_count>=32)return;
    if(hud->point_count<0 || hud->buffer<0 || hud->buffer>=3 || z<0 || (z>>6)>=1074)abort();
    TILE_1 *tile=&hud->points[hud->point_count][hud->buffer];
    tile->b0=b;tile->x0=x;tile->y0=y;tile->r0=r;tile->g0=g;setSemiTrans(tile,semi);
    ship_renderer_link(&hud->display->ot[hud->buffer][z>>6],tile);
    ++hud->point_count;
}
