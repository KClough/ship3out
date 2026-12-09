/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include <stdlib.h>
#include <string.h>

void ship_circuit_load_triangles(ShipCircuitResources *resources)
{
 resources->triangle_source=ship_archive_entry(1);resources->triangle_bytes=ship_archive_entry_size();ship_archive_next();
}
