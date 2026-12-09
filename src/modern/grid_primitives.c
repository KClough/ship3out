/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <psyz/types.h>
#include <libgpu.h>
#include "game/grid_primitive_set.h"
#include "speed_class.h"

extern s32 scene_grid_azimuth_offset;

#define SET_UV(p, field, value) (*(u16 *)&(p)->field = (value))

void ship_grid_primitives_init(GridPrimitiveSet *record, const u16 *texture)
{
    POLY_G4 *g4;
    POLY_FT4 *ft4;
    void *pnext;
    s32 i, j;
    s32 v, left, width;

    scene_grid_azimuth_offset = race_speed_class.grid_azimuth_offset;
    for (i = 0; i < 25; i++) {
        for (j = 0; j < 7; j++) {
            g4 = &record->grid[i][j];
            SetPolyG4(g4);
            /* Index rows explicitly: walking grid[0] beyond seven elements
             * is not valid C pointer arithmetic on the native object. */
            if (j < 6) {
                setaddr(g4, &record->grid[i][j + 1]);
            } else if (i < 24) {
                setaddr(g4, &record->grid[i + 1][0]);
            } else {
                setaddr(g4, record->strip);
            }
        }
    }
    ft4 = record->strip;
    for (j = 0; j < 64; j++) {
        pnext = ft4 + 1;
        v = (63 - j) * 16;
        if (race_speed_class.grid_primitive_variant == 2) {
            if (v & 0x200) {
                goto other;
            }
            width = 0;
            left = 63;
        } else if (race_speed_class.grid_primitive_variant == 1) {
            left = 0;
            width = 127;
        } else {
        other:
            width = 63;
            left = ((v & 0x100) == 0) << 6;
        }
        v &= 0xff;
        ft4->u0 = left;
        ft4->v0 = v + 15;
        ft4->u3 = width + left;
        ft4->v3 = v;
        ft4->u1 = width + left;
        ft4->v1 = v + 15;
        ft4->u2 = left;
        ft4->v2 = v;
        SetPolyFT4(ft4);
        setaddr(ft4, pnext);
        ft4->r0 = 128;
        ft4->g0 = 128;
        ft4->b0 = 128;
        ft4->tpage = ((u16 *)texture)[1];
        ft4->clut = ((u16 *)texture)[2];
        ft4 = pnext;
    }
    record->strip_last = &record->strip[63];
    record->strip_first = record->strip;
    setaddr(&record->grid[24][6], record->strip);
}
