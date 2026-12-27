/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "resources.h"
#include "graphics.h"
#include "asset.h"

void ship_scene_load_resources(u8 track_id)
{
    u8 *data = (u8 *)ship_archive_entry(0);
    GridPrimitiveSet *record;
    QuadTextureResource *texture;
    s32 i;
    /* Background colour: RGB555 expanded to 8-bit channels, +4 above 8. */
    u16 color = ship_asset_u16(data + 20 + (data[0x40] & 15) * 2);
    u32 red = (color & 31) * 8;
    u8 green = (color >> 2) & 0xf8;
    u8 blue = (color >> 7) & 0xf8;

    scene_clear_red = red;
    scene_clear_green = green;
    scene_clear_blue = blue;
    if (red >= 9U) scene_clear_red = red + 4;
    if (green >= 9U) scene_clear_green = green + 4;
    if (blue >= 9U) scene_clear_blue = blue + 4;
#ifdef SHIP_DS3D
    ship_texture_ds_cutout(data, false);
#endif
    texture = ship_texture_upload_indexed(data, 0);
    ship_archive_next();
    ship_backdrop_setup(ship_archive_entry(0), track_id);
    ship_archive_next();
    record = scene_grid_primitives;
    for (i = 0; i < SHIP_FRAME_PAGES; ++i) {
        ship_grid_primitives_init(record, (const u16 *)texture);
        record++;
    }
}
