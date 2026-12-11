#ifndef SHIP_MR_SKY_H
#define SHIP_MR_SKY_H
#include "renderer.h"
#include "../r/r_scene.h"

typedef struct {
    POLY_G4 grid[SCENE_SKY_ROWS][7];
    POLY_FT4 rim[SCENE_SKY_ROWS];
    uint64_t epoch;
    uint32_t generation;
    int cell;
} MrSky;
void mr_sky_submit(MrSky *out, const RScene *scene, unsigned view, double blend, ShipOrderingTag *bucket);
#endif
