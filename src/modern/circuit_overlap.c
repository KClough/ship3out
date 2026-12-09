/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include <stdlib.h>
#include <string.h>
#include <libgte.h>
s32 ship_circuit_overlap(ShipCircuitResources *resources, Section *section, TrackObject *object)
{
    VECTOR corner[4];
    s32 ox = section->overlap_bounds[0];
    s32 oz = section->overlap_bounds[1];
    s32 width = section->overlap_bounds[2];
    s32 depth = section->overlap_bounds[3];
    s32 xoff = object->view->x - section->pos[0];
    s32 zoff = object->view->z - section->pos[2];
    s32 ux, uz, face;
    s32 along, across;

    if ((xoff < 0 ? (s32)(0u - (u32)xoff) : xoff) >= 25000) return 0;
    if ((zoff < 0 ? (s32)(0u - (u32)zoff) : zoff) >= 25000) return 0;
    ox -= 128;
    oz -= 128;
    if (resources->axis_section == section) {
        ux = resources->axis_x;
        uz = resources->axis_z;
    } else {
        face = section->face;
        while (!((&resources->circuit)->faces[face].flags & 1)) face++;
        ux = (&resources->circuit)->points[(&resources->circuit)->faces[face].point[0]].vx
           - (&resources->circuit)->points[(&resources->circuit)->faces[face].point[1]].vx;
        uz = (&resources->circuit)->points[(&resources->circuit)->faces[face].point[0]].vz
           - (&resources->circuit)->points[(&resources->circuit)->faces[face].point[1]].vz;
        face = SquareRoot0(ux * ux + uz * uz);
        ux *= 250;
        uz *= 250;
        ux /= face;
        uz /= face;
        resources->axis_section = section;
        resources->axis_x = ux;
        resources->axis_z = uz;
    }

    /* Object position relative to the rotated rectangle centre. */
    xoff = section->pos[0];
    zoff = section->pos[2];
    xoff += ox * uz + oz * ux;
    zoff += oz * uz - ox * ux;
    xoff = object->view->x - xoff;
    zoff = object->view->z - zoff;

    corner[0].vx = depth * ux - width * uz;
    corner[0].vz = width * ux + depth * uz;
    corner[1] = corner[0];
    corner[1].vx = width * uz + depth * ux;
    corner[1].vz = depth * uz - width * ux;
    corner[2] = corner[0];
    corner[2].vx = -corner[1].vx;
    corner[2].vz = -corner[1].vz;
    corner[3] = corner[0];
    corner[3].vx = -corner[0].vx;
    corner[3].vz = -corner[0].vz;

    /* Inside the rectangle. */
    along = (corner[1].vx - corner[0].vx) * (xoff - corner[0].vx)
          + (corner[1].vz - corner[0].vz) * (zoff - corner[0].vz);
    across = (corner[2].vx - corner[0].vx) * (xoff - corner[0].vx)
           + (corner[2].vz - corner[0].vz) * (zoff - corner[0].vz);
    if (along >= 0 && along <= (width * 250000) * width
        && across >= 0 && across <= (depth * 250000) * depth) {
        return 1;
    }

    /* Within radius of a corner. */
#define CORNER(i)                                                        \
    if (SquareRoot0((xoff - corner[i].vx) * (xoff - corner[i].vx)        \
                    + (zoff - corner[i].vz) * (zoff - corner[i].vz))     \
        - object->list.xz_radius <= 0) {                                         \
        return 1;                                                        \
    }
    CORNER(0)
    CORNER(1)
    CORNER(2)
    CORNER(3)
#undef CORNER

    /* Within radius of an edge, between its end points. */
#define EDGE(i, j, size)                                                         \
    if ((corner[j].vx - corner[i].vx) * (xoff - corner[i].vx)                    \
            + (corner[j].vz - corner[i].vz) * (zoff - corner[i].vz) > 0          \
        && (corner[j].vx - corner[i].vx) * (xoff - corner[j].vx)                 \
            + (corner[j].vz - corner[i].vz) * (zoff - corner[j].vz) < 0) {       \
        along = (corner[i].vz - corner[j].vz) * (xoff - corner[i].vx)            \
              + (corner[j].vx - corner[i].vx) * (zoff - corner[i].vz);           \
        along = along / (size * 500) + object->list.xz_radius;                    \
        if (along > 0 && along < object->list.xz_radius * 2) return 1;             \
    }
    EDGE(0, 1, width)
    EDGE(1, 3, depth)
    EDGE(3, 2, width)
    EDGE(2, 0, depth)
#undef EDGE

    return 0;
}
