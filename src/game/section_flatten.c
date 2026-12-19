/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_ops.h"
#include "scene_record.h"

void ship_section_flatten(Circuit *circuit, Section *section)
{
    if (!section || section->wave_mark <= 0) {
        return;
    }
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1))
        ++face;
    TrackPoint *points = circuit->points;
    do {
        points[face->point[0]].vy = (int32_t)((uint32_t)points[face->point[0]].vy + 0xc8u);
        points[face->point[0]].vy = (int32_t)((uint32_t)points[face->point[0]].vy + 0x32u);
        points[face->point[3]].vy = (int32_t)((uint32_t)points[face->point[3]].vy + 0xc8u);
        points[face[1].point[0]].vy = (int32_t)((uint32_t)points[face[1].point[0]].vy + 0xc8u);
        --section->wave_mark;
    } while (section->wave_mark > 0);
    if (SHIP_SCENE_AVAILABLE) ship_scene_geometry_changed(face);
}
