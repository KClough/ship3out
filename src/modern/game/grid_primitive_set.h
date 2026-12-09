#ifndef GRID_PRIMITIVE_SET_H
#define GRID_PRIMITIVE_SET_H

#include <psyz/types.h>
#include <libgpu.h>


/* One of three primitive sets: a 25x7 Gouraud quad grid chained into 64
   textured quads. */
typedef struct {
    POLY_G4 grid[25][7];
    POLY_FT4 strip[64];
    POLY_FT4 *strip_last;
    POLY_FT4 *strip_first;
} GridPrimitiveSet;

#endif
