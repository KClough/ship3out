#ifndef SHIP_CLASSIC_MODELS_H
#define SHIP_CLASSIC_MODELS_H
#include "renderer.h"
#include "../scene/scene.h"

/* Classic draws trackside objects between strips and batch triangles;
 * the model queue (ships, weapons, scenery) follows the circuit. */
void classic_models_submit(const DecodedScene *scene, unsigned view, double blend, bool trackside, ShipRenderer *renderer);
#endif
