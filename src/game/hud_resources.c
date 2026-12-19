/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_resources.h"
#include "ship_abort.h"
#include <string.h>

static void hud_group(ShipTextureStore *store, ShipTextureBatch *batch, const void *data,
                      QuadTextureResource **destination, size_t count)
{
    s16 base = store->count;
    ship_texture_unpack(batch, data); ship_texture_publish(store, batch);
    if (base < 0 || count > (size_t)(store->count - base)) abort();
    memcpy(destination, store->textures + base, count * sizeof *destination);
}
static void hud_icon(POLY_FT4 *poly, const QuadTextureResource *texture)
{
    SetPolyFT4(poly); poly->r0 = poly->g0 = poly->b0 = 128;
    poly->clut = texture->header.component_2_or_clut;
    poly->u0 = texture->u_top_left[0]; poly->v0 = texture->v_top_left[0];
    poly->u1 = texture->u_top_right[0] + 1; poly->v1 = texture->v_top_right[0];
    poly->u2 = texture->u_bottom_left[0]; poly->v2 = texture->v_bottom_left[0] + 1;
    poly->u3 = texture->u_bottom_right[0] + 1; poly->v3 = texture->v_bottom_right[0] + 1;
    poly->tpage = GetTPage(0, 1, texture->pixel_x, texture->pixel_y);
    SetSemiTrans(poly, 1);
}
void ship_hud_decode(ShipTextureStore *store, ShipTextureBatch *batch,
                     const void *const banks[14], ShipHudResources *hud)
{
    hud_group(store, batch, banks[0], hud->pickup_and_rival_textures, 6);
    hud_group(store, batch, banks[1], hud->frame_textures, 6);
    hud_group(store, batch, banks[2], hud->split_frame_textures, 3);
    hud_group(store, batch, banks[3], hud->full_energy_textures, 3);
    hud_group(store, batch, banks[4], hud->full_bar_textures, 2);
    hud_group(store, batch, banks[5], hud->full_thrust_textures, 2);
    hud_group(store, batch, banks[6], hud->compact_bar_textures, 2);
    hud_group(store, batch, banks[7], hud->compact_thrust_textures, 1);
    hud_group(store, batch, banks[8], hud->compact_energy_textures, 3);
    hud_group(store, batch, banks[9], hud->lap_time_marker_textures, 3);
    hud->compact_hud_icon_texture_base = store->count;
    hud_group(store, batch, banks[10], hud->pickup_icon_textures, 14);
    hud->full_hud_icon_texture_base = store->count;
    ship_texture_unpack(batch, banks[11]); ship_texture_publish_opaque(store, batch);
    ship_texture_unpack(batch, banks[12]); ship_texture_publish(store, batch);
    if (store->count <= 0) abort();
    hud->split_border_texture = store->textures[store->count - 1];
    hud_group(store, batch, banks[13], hud->direction_icon_textures, 5);
    for (unsigned i = 0; i < 15; ++i) {
        hud->route_icon_blinks[i] = (HudBlink){-1, 0};
        hud->energy_icon_blinks[i] = (HudBlink){-1, 0};
        hud->standing_flash_timers[i] = 0;
    }
}

void ship_hud_load(ShipTextureStore *store, ShipTextureBatch *batch,
                   const void *const banks[14], ShipHudResources *hud)
{
    ship_hud_decode(store, batch, banks, hud);
    for (unsigned i = 0; i < 3; ++i) {
        POLY_FT4 *poly = &hud->quads->pickup_narrow_quads[i];
        SetPolyFT4(poly); poly->r0 = poly->g0 = poly->b0 = 128;
        hud_icon(&hud->quads->rival_arrow_quads[i], hud->direction_icon_textures[0]);
        hud_icon(&hud->quads->route_icon_quads[i], hud->direction_icon_textures[0]);
    }
}
