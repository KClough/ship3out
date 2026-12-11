#ifndef SHIP_MR_CIRCUIT_H
#define SHIP_MR_CIRCUIT_H

#include "mr_track.h"

typedef struct MrCircuit MrCircuit;
MrCircuit *mr_circuit_create(void);
void mr_circuit_free(MrCircuit *c);
/* Retain the native draw inputs; a motion-only reply keeps them intact. */
bool mr_circuit_prepare(MrCircuit *c, const RScene *scene);
/* Between these passes the caller submits the original trackside models. Both
 * append to the caller's OT and packet arenas using Classic clipping and LOD. */
void mr_circuit_strips(MrCircuit *c, const RScene *scene, unsigned view, double blend, ShipRenderer *r);
void mr_circuit_batches(const MrCircuit *c, const RScene *scene, unsigned view, double blend, ShipRenderer *r);

#endif
