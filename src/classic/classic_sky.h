#ifndef SHIP_CLASSIC_SKY_H
#define SHIP_CLASSIC_SKY_H
#include "renderer.h"
#include "../scene/scene.h"

typedef struct {
    POLY_G4 grid[SCENE_SKY_ROWS][7];
    POLY_FT4 rim[SCENE_SKY_ROWS];
    uint64_t epoch;
    uint32_t generation;
    int cell;
} ClassicSky;
void classic_sky_submit(ClassicSky *out, const DecodedScene *scene, unsigned view, double blend, ShipOrderingTag *bucket);
#endif
