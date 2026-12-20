/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "texture_store.h"
#ifndef SHIP_NO_DISPLAY
#include "frame.h"
#endif
#include "asset.h"
#include "ship_abort.h"
#include <stdio.h>

QuadTextureResource *ship_texture_load(ShipTextureStore *store, void *data, s16 blend, s16 alternate)
{
    u8 *bytes = data;
    u32 flags = ship_asset_u32(bytes + 4), type = flags & 7;
    if (type > 1) return NULL;
    unsigned pixel_offset = type ? 0x218 : 0x38;
    u16 palette[4], pixels[4];
    for (unsigned i = 0; i < 4; ++i) {
        palette[i] = ship_asset_u16(bytes + 12 + i * 2);
        pixels[i] = ship_asset_u16(bytes + pixel_offset + i * 2);
    }
#ifdef SHIP_PSX
    QuadTextureResource *texture = psx_alloc_texture();
#else
    QuadTextureResource *texture = ship_heap_alloc_rear(ship_active_heap, sizeof *texture);
#endif
    if (!texture) abort();
    texture->header.component_0_or_depth = type;
    if (!type && (u32)(pixels[0] - 1) < 2) {
        texture->header.component_0_or_depth = 2; texture->header.component_2_or_clut = 0;
        texture->header.component_1_or_tpage = pixels[0] == 1 ? 0x120 : 0x124;
        if (pixels[0] == 1) store->current_a = store->count; else store->current_b = store->count;
        ship_asset_put16(texture->u_top_left, 0); ship_asset_put16(texture->v_top_left, 0);
        return texture;
    }
    if (!type) {
        if (!palette[0] && !palette[1]) {
            palette[0] = texture_palette_cursor_x; palette[1] = texture_palette_cursor_y; palette[2] = 16; palette[3] = 1;
            texture_palette_cursor_x = (u16)(texture_palette_cursor_x + 16);
            if ((s16)texture_palette_cursor_x >= 1024) { texture_palette_cursor_x = 960; texture_palette_cursor_y = palette[1] + 1; }
        }
        if (!pixels[0] && !pixels[1]) {
            pixels[0] = texture_pixels_cursor_x; pixels[1] = texture_pixels_cursor_y;
            texture_pixels_cursor_y = (u16)(texture_pixels_cursor_y + 32);
            if ((s16)texture_pixels_cursor_y >= 256 && ((s16)pixels[0] >= 576 || (s16)texture_pixels_cursor_y >= 512)) {
                texture_pixels_cursor_x = pixels[0] + 8; texture_pixels_cursor_y = 0;
            }
        } else {
            s32 bank = -1;
            for (unsigned region = 0; region < 2; ++region) {
                const s16 *bounds = store->palette_bounds + region * 4;
                if ((s16)pixels[0] >= bounds[0] && (s16)pixels[0] <= bounds[2] &&
                    (s16)pixels[1] >= bounds[1] && (s16)pixels[1] <= bounds[3]) { bank = (s32)region; break; }
            }
            if (bank >= 0) {
                if (store->palette_bank >= 4) abort();
                const s16 *clut_shift = store->palette_rects[store->palette_bank];
                const s16 *pixel_shift = store->palette_rects[store->palette_bank + bank * 4];
                palette[0] = (u16)(palette[0] + clut_shift[0]); palette[1] = (u16)(palette[1] + clut_shift[1]);
                pixels[0] = (u16)(pixels[0] + pixel_shift[0]); pixels[1] = (u16)(pixels[1] + pixel_shift[1]);
            }
        }
#ifndef SHIP_NO_DISPLAY
        for (unsigned i = 0; i < 16; ++i) {
            u16 color = ship_asset_u16(bytes + 20 + i * 2);
            if ((color & 0x7c00) >= 0x7b81 && !(color & 0x3e0) && ((color & 31) << 3) >= 248)
                ship_asset_put16(bytes + 20 + i * 2, 0);
        }
#endif
    } else if (!pixels[0] && !pixels[1]) {
        fputs("texture: cannot auto-place an 8bpp image\n", stderr); abort();
    }
    for (unsigned i = 0; i < 4; ++i) {
        ship_asset_put16(bytes + 12 + i * 2, palette[i]);
        ship_asset_put16(bytes + pixel_offset + i * 2, pixels[i]);
    }
    u32 page = (u32)((s16)pixels[0] >> 6) + ((pixels[1] & 0x100) >> 4);
    texture->header.component_1_or_tpage = (u16)(page | (type ? 0x80 : 0) | ((u32)(s32)blend << 5));
    texture->header.component_2_or_clut = (u16)(((u32)palette[1] << 6) | ((s16)palette[0] >> 4));
    ship_texture_geometry(texture, palette, pixels, type ? 2 : 4);
#ifndef SHIP_NO_DISPLAY
    RECT rect = {(s16)palette[0], (s16)palette[1], (s16)palette[2], (s16)palette[3]};
    if (ship_texture_transfer) ship_texture_transfer(&rect, bytes + 20);
#endif
    if (!type && alternate == 1) {
        if (store->alternate_count < 0 || (size_t)store->alternate_count >= store->alternate_capacity) abort();
#ifndef SHIP_NO_DISPLAY
        for (unsigned i = 0; i < 16; ++i)
            ship_asset_put16(bytes + 20 + i * 2, ship_asset_u16(bytes + 20 + i * 2) | 0x8000);
#endif
        TexturePositionPair *position = &store->alternate_palettes[store->alternate_count];
        position->palette_x = texture_palette_cursor_x; position->palette_y = texture_palette_cursor_y;
#ifndef SHIP_NO_DISPLAY
        rect.x = texture_palette_cursor_x; rect.y = texture_palette_cursor_y;
#endif
        texture_palette_cursor_x = (u16)(texture_palette_cursor_x + 16);
        if ((s16)texture_palette_cursor_x >= 1024) { texture_palette_cursor_x = 960; texture_palette_cursor_y = position->palette_y + 1; }
#ifndef SHIP_NO_DISPLAY
        if (ship_texture_transfer) ship_texture_transfer(&rect, bytes + 20);
#endif
        ++store->alternate_count;
    }
#ifndef SHIP_NO_DISPLAY
    if (!ship_texture_transfer) return texture;
    u8 *image = bytes + pixel_offset + 8;
    if ((flags >> 31) && store->mirror) {
        for (s32 y = 0; y < (s16)pixels[3]; ++y) {
            u8 *row = image + y * (s32)(s16)pixels[2] * 2;
            for (s32 x = 0; x < (s16)pixels[2]; ++x) {
                u8 *right = row + (s32)(s16)pixels[2] * 2 - x - 1;
                u8 a = row[x], b = *right;
                row[x] = type ? b : (u8)((b >> 4) | (b << 4));
                *right = type ? a : (u8)((a >> 4) | (a << 4));
            }
        }
    }
    rect = (RECT){(s16)pixels[0], (s16)pixels[1], (s16)pixels[2], (s16)pixels[3]};
    ship_texture_transfer(&rect, image);
#endif
    return texture;
}
