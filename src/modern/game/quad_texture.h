#ifndef QUAD_TEXTURE_H
#define QUAD_TEXTURE_H

#include <psyz/types.h>
#include "variable_records.h"

typedef struct {
    VariableRecordTableEntry header;
    u16 palette_x;
    u16 palette_y;
    u16 palette_width;
    u16 palette_height;
    s16 pixel_x;
    s16 pixel_y;
    u16 pixel_width;
    u16 pixel_height;
    u8 u_top_left[2];
    u8 v_top_left[2];
    u8 u_top_right[2];
    u8 v_top_right[2];
    u8 u_bottom_left[2];
    u8 v_bottom_left[2];
    u8 u_bottom_right[2];
    u8 v_bottom_right[2];
} QuadTextureResource;

/* Indexed TIM input to FUN_80110df0: palette at +0x14, 4bpp pixel
 * rectangle/data at +0x38/+0x40, 8bpp rectangle/data at +0x218/+0x220.
 * The trailing pixels[] marker is followed by the complete image payload. */
typedef struct {
    u32 magic;
    s32 flags;
    u32 palette_size;
    u16 palette_rect[4];
    union {
        struct {
            u16 colors[16];
            u32 size;
            u16 rect[4];
            u8 pixels[1];
        } four;
        struct {
            u16 colors[256];
            u32 size;
            u16 rect[4];
            u8 pixels[1];
        } eight;
    } image;
} IndexedTexture;

typedef struct {
    u16 page;
    u16 palette;
    u8 u0, v0;
    u8 u1, v1;
    u8 u2, v2;
    u8 u3, v3;
} QuadTextureCoordinates;

/* base: the resource's own page/palette/UVs, written by FUN_80145230
 * (mirrored corner pairs in a row's second bank). */
typedef struct {
    QuadTextureCoordinates base;
    QuadTextureCoordinates coordinates[20];
} QuadTextureBank;

/* 4-byte record of the texture-position table at DAT_801cf6dc, indexed by
 * (record index - DAT_8017621c). palette_x is the coarse value (shifted
 * <<16>>20) and palette_y the fine one (shifted <<6); naming the pair keeps
 * a single `sll 2` index and one base register, where two separate u16
 * accesses from `DAT + 2` fold into a single lui and reverse load order. */
typedef struct {
    u16 palette_x;
    u16 palette_y;
} TexturePositionPair;

#endif
