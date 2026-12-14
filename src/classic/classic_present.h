#ifndef SHIP_CLASSIC_PRESENT_H
#define SHIP_CLASSIC_PRESENT_H
#include "../scene/scene.h"
#include "wipe/gpu.h"
typedef struct ClassicPresent ClassicPresent;
bool classic_present_picture(ClassicPresent **state, const DecodedScene *scene, double blend, bool pal, ColourMode mode, uint8_t *rgb, int width, int height);
void classic_present_free(ClassicPresent *state);
#endif
