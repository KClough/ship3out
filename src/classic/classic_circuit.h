#ifndef SHIP_CLASSIC_CIRCUIT_H
#define SHIP_CLASSIC_CIRCUIT_H

#include "classic_track.h"

typedef struct ClassicCircuit ClassicCircuit;
ClassicCircuit *classic_circuit_create(void);
void classic_circuit_free(ClassicCircuit *c);
/* Retain the Classic draw inputs; a motion-only reply keeps them intact. */
bool classic_circuit_prepare(ClassicCircuit *c, const DecodedScene *scene);
/* Between these passes the caller submits the original trackside models. Both
 * append to the caller's OT and packet arenas using Classic clipping and LOD. */
void classic_circuit_strips(ClassicCircuit *c, const DecodedScene *scene, unsigned view, double blend, ShipRenderer *r);
void classic_circuit_batches(const ClassicCircuit *c, const DecodedScene *scene, unsigned view, double blend, ShipRenderer *r);

#endif
