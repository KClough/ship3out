/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "resources.h"
#ifndef SHIP_NO_DISPLAY
#include "frame.h"
#endif
#include "asset.h"
#include <assert.h>

#ifdef SHIP_DS3D
/* The DS can discard only index zero. World TIMs own both their palette and
 * their pixels, so move the cutout there once, before uploading either.
 * UI atlases instead share texels across incompatible masks (see ds3d.c). */
void ship_texture_ds_cutout(u8 *image, bool magenta)
{
    const unsigned type = ship_asset_u32(image + 4) & 7;
    if (type > 1) return;
    const unsigned colors = type ? 256 : 16;
    u8 *palette = image + 20, *rect = palette + colors * 2 + 4;
    unsigned clear = colors;
    u8 map[256];
    for (unsigned i = 0; i < colors; ++i) {
        const u16 c = ship_asset_u16(palette + 2 * i);
        if (!c || (magenta && !type && (c & 0x7fff) == 0x7c1f)) {
            if (clear == colors) clear = i;
            map[i] = 0;
        } else map[i] = i;
    }
    if (clear == colors) return;
    map[0] = clear;
    ship_asset_put16(palette + clear * 2, ship_asset_u16(palette));
    ship_asset_put16(palette, 0);
    if (!type)
        for (int i = 255; i >= 0; --i)
            map[i] = map[i & 15] | (map[i >> 4] << 4);
    const unsigned bytes = 2u * ship_asset_u16(rect + 4) * ship_asset_u16(rect + 6);
    u8 *pixels = rect + 8;
    for (unsigned i = 0; i < bytes; ++i) pixels[i] = map[pixels[i]];
}
#endif

void ship_texture_geometry(QuadTextureResource *texture, const u16 palette[4],
                           const u16 pixels[4], s32 scale)
{
    texture->palette_x = palette[0]; texture->palette_y = palette[1];
    texture->palette_width = palette[2]; texture->palette_height = palette[3];
    texture->pixel_x = pixels[0]; texture->pixel_y = pixels[1];
    texture->pixel_width = pixels[2]; texture->pixel_height = pixels[3];
    s32 x = (s16)pixels[0] - ((s16)pixels[0] & 0xffc0);
    s32 y = (s16)pixels[1] - (pixels[1] & 0x100);
    u16 left = x * scale, right = (pixels[2] + x) * scale - 1;
    u16 top = y, bottom = pixels[3] + y - 1;
    ship_asset_put16(texture->u_top_left, left); ship_asset_put16(texture->v_top_left, top);
    ship_asset_put16(texture->u_top_right, right); ship_asset_put16(texture->v_top_right, top);
    ship_asset_put16(texture->u_bottom_left, left); ship_asset_put16(texture->v_bottom_left, bottom);
    ship_asset_put16(texture->u_bottom_right, right); ship_asset_put16(texture->v_bottom_right, bottom);
}

QuadTextureResource *ship_texture_upload_indexed(void *data, s16 blend)
{
    u8 *bytes = data;
    u32 type = ship_asset_u32(bytes + 4) & 7;
    if (type > 1) return 0;
    u16 palette[4], pixels[4];
    unsigned pixel_rect = type ? 0x218 : 0x38;
    for (unsigned i = 0; i < 4; ++i) {
        palette[i] = ship_asset_u16(bytes + 12 + i * 2);
        pixels[i] = ship_asset_u16(bytes + pixel_rect + i * 2);
    }
#ifdef SHIP_PSX
    QuadTextureResource *texture = psx_alloc_texture();
#else
    QuadTextureResource *texture = ship_heap_alloc_rear(ship_active_heap, sizeof *texture);
#endif
    if (!type) {
        if (!palette[0] && !palette[1]) {
            palette[0] = texture_palette_cursor_x; palette[1] = texture_palette_cursor_y;
            palette[2] = 16; palette[3] = 1;
            texture_palette_cursor_x = (u16)(texture_palette_cursor_x + 16);
            if ((s16)texture_palette_cursor_x >= 1024) {
                texture_palette_cursor_x = 960; texture_palette_cursor_y = palette[1] + 1;
            }
            for (unsigned i = 0; i < 4; ++i) ship_asset_put16(bytes + 12 + i * 2, palette[i]);
        }
        if (!pixels[0] && !pixels[1]) {
            pixels[0] = texture_pixels_cursor_x; pixels[1] = texture_pixels_cursor_y;
            s32 next = (s32)texture_pixels_cursor_y + 32;
            texture_pixels_cursor_y = next;
            if ((s16)next >= 256 && ((s16)pixels[0] >= 576 || (s16)next >= 512)) {
                texture_pixels_cursor_x = pixels[0] + 8; texture_pixels_cursor_y = 0;
            }
            for (unsigned i = 0; i < 4; ++i) ship_asset_put16(bytes + pixel_rect + i * 2, pixels[i]);
        }
    } else assert((pixels[0] || pixels[1]) && "8bpp texture needs an explicit VRAM rectangle");
    texture->header.component_0_or_depth = type;
    u32 page = (u32)((s16)pixels[0] >> 6) + ((pixels[1] & 0x100) >> 4);
    if (type) page |= 0x80;
    texture->header.component_1_or_tpage = page | ((u32)(s32)blend << 5);
    texture->header.component_2_or_clut = ((u32)palette[1] << 6) | ((s16)palette[0] >> 4);
    ship_texture_geometry(texture, palette, pixels, type ? 2 : 4);
#ifndef SHIP_NO_DISPLAY
    if (!ship_texture_transfer) return texture;
    RECT clut = {(s16)palette[0], (s16)palette[1], (s16)palette[2], (s16)palette[3]};
    RECT image = {(s16)pixels[0], (s16)pixels[1], (s16)pixels[2], (s16)pixels[3]};
    ship_texture_transfer(&clut, bytes + 0x14);
    ship_texture_transfer(&image, bytes + pixel_rect + 8);
#endif
    return texture;
}
