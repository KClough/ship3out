#ifndef SHIP_MR_PRESENT_H
#define SHIP_MR_PRESENT_H
#include "r/r_scene.h"
#include "wipe/gpu.h"
typedef struct MrPresent MrPresent;
bool mr_present_picture(MrPresent **state, const RScene *scene, double blend, ColourMode mode, uint8_t *rgb, int width, int height);
void mr_present_free(MrPresent *state);
#endif
