/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_packets.h"
#include "scene_overlay.h"
#include "ship_abort.h"

int32_t ship_hud_flash_advance(ShipHudFlash *flash, unsigned index)
{
    const bool forced = flash->force_flash != 0;
    flash->force_flash = 0;
    if (index >= 15 || (flash->amounts[index] <= 0 && !forced))
        return -1;
    flash->amounts[index] = flash->amounts[index] >= 16 ? flash->amounts[index] - 16 : 0;
    return (int32_t)index;
}

void ship_hud_flash_emit(ShipHudPackets *hud, const ShipHudFlash *flash, int32_t index)
{
    if (hud->buffer < 0 || hud->buffer >= 3)
        abort();
    if (index == -1)
        return;
    TILE *tile = &hud->flashes[hud->buffer];
    DR_MODE *mode = &hud->flash_modes[hud->buffer];
    SetTile(tile);
    SetSemiTrans(tile, 1);
    SetDrawMode(mode, 1, 1, GetTPage(0, 1, 0, 0), NULL);
    const int32_t amount = flash->amounts[index];
    const int32_t red = flash->flash_rgb[0] + amount, green = flash->flash_rgb[1] + amount,
                  blue = flash->flash_rgb[2] + amount;
    tile->r0 = red >= 256 ? 255 : red;
    tile->g0 = green >= 256 ? 255 : green;
    tile->b0 = blue >= 256 ? 255 : blue;
    tile->x0 = tile->y0 = 0;
    tile->w = hud->racers[index].drawenv_page_0->clip.w;
    tile->h = (u16)hud->racers[index].drawenv_page_0->clip.h - 1;
    ship_renderer_link(hud->display->ot[hud->buffer], tile);
    ship_renderer_link(hud->display->ot[hud->buffer], mode);
    if (ship_scene_on) {
        const int16_t xy[4][2] = {{0, 0}, {tile->w, 0}, {0, tile->h}, {tile->w, tile->h}};
        ship_overlay_flat(xy, (CVECTOR){tile->r0, tile->g0, tile->b0, 0}, 1, true);
    }
}
