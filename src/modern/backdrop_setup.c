/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "graphics.h"
#include <libgte.h>

extern s32 scene_sky_row_spacing;
extern s32 scene_sky_center_y;
extern s32 scene_sky_edge_drop;
extern SVECTOR scene_sky_vertices[26][10];
extern u32 scene_sky_colors[64][8];
extern u8 scene_clear_red;
extern u8 scene_clear_blue;
extern u8 scene_clear_green;

static uint8_t backdrop_channel(uint8_t value)
{
    value &= 0xf8;
    return value >= 9 ? (uint8_t)(value | 4) : value;
}

void ship_backdrop_setup(uint8_t *data, int32_t mode)
{
    scene_sky_center_y = race_speed_class.sky_center_y;
    scene_sky_edge_drop = race_speed_class.sky_edge_drop;
    scene_sky_row_spacing = race_speed_class.sky_row_spacing;
    const uint8_t red = backdrop_channel(data[0]), green = backdrop_channel(data[1]),
                  blue = backdrop_channel(data[2]);
    if (mode == 1 || mode == 14 || mode == 13) {
        scene_clear_red = red;
        scene_clear_green = green;
        scene_clear_blue = blue;
    }
    /* Column 0 of every row takes the clamped colour, written back to data. */
    for (unsigned column = 0; column < 8; ++column) {
        for (unsigned row = 0; row < 64; ++row, data += 3) {
            if (column == 0) {
                data[0] = red;
                data[1] = green;
                data[2] = blue;
            }
            scene_sky_colors[row][column] =
                (uint32_t)data[0] + ((uint32_t)data[1] << 8) + ((uint32_t)data[2] << 16) + 0x38000000u;
        }
    }
    /* Retail uses the first patch; R uses the whole cylinder. */
    for (int strip = 0; strip < SCENE_SKY_SECTORS; ++strip) {
        const int32_t angle = ((strip + 4) & 63) << 6;
        const int32_t c = -rcos(angle), s = rsin(angle);
        SVECTOR *v = strip <= SCENE_SKY_ROWS ? scene_sky_vertices[strip] :
            ship_sky_extension[strip - SCENE_SKY_ROWS - 1];
        for (int32_t row = 0; row < 8; ++row) {
            int32_t y = (row - 7) * scene_sky_row_spacing + scene_sky_center_y;
            if (row == 0)
                y -= 5000;
            v[row].vx = (int16_t)(row == 0 ? c * 2 : c);
            v[row].vz = (int16_t)s;
            v[row].vy = (int16_t)y;
        }
        v[8].vx = v[7].vx;
        v[8].vy = v[7].vy;
        v[8].vz = v[7].vz;
        v[9].vx = v[8].vx;
        v[9].vy = (int16_t)(scene_sky_center_y - scene_sky_edge_drop);
        v[9].vz = v[8].vz;
    }
}
