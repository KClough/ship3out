#ifndef SHIP_MR_MODELS_H
#define SHIP_MR_MODELS_H
#include "renderer.h"
#include "../r/r_scene.h"

/* Classic draws trackside objects between strips and batch triangles;
 * the model queue (ships, weapons, scenery) follows the circuit. */
void mr_models_submit(const RScene *scene, unsigned view, double blend, bool trackside, ShipRenderer *renderer);
#endif
