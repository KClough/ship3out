/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_packets.h"
#include "scene_overlay.h"
#include "ship_abort.h"
void ship_hud_flash(ShipHudPackets *hud)
{
    if(hud->buffer<0 || hud->buffer>=3)abort();
    for(unsigned i=0;i<15;++i){
        if(i!=hud->active->ship_index)continue;
        if(hud->amounts[i]<=0 && !hud->force_flash)continue;
        hud->amounts[i]=hud->amounts[i]>=16?hud->amounts[i]-16:0;
        TILE *tile=&hud->flashes[hud->buffer];DR_MODE *mode=&hud->flash_modes[hud->buffer];
        SetTile(tile);SetSemiTrans(tile,1);SetDrawMode(mode,1,1,GetTPage(0,1,0,0),NULL);
        s32 red=hud->flash_rgb[0]+hud->amounts[i],green=hud->flash_rgb[1]+hud->amounts[i],blue=hud->flash_rgb[2]+hud->amounts[i];
        tile->r0=red>=256?255:red;tile->g0=green>=256?255:green;tile->b0=blue>=256?255:blue;
        tile->x0=tile->y0=0;
        tile->w=hud->racers[i].drawenv_page_0->clip.w;tile->h=(u16)hud->racers[i].drawenv_page_0->clip.h-1;
        ship_renderer_link(hud->display->ot[hud->buffer],tile);
        ship_renderer_link(hud->display->ot[hud->buffer],mode);
        if (ship_scene_on) {
            const int16_t xy[4][2] = {{0, 0}, {tile->w, 0}, {0, tile->h}, {tile->w, tile->h}};
            ship_overlay_flat(xy, (CVECTOR){tile->r0, tile->g0, tile->b0, 0}, 1, true);
        }
    }
    hud->force_flash=0;
}
