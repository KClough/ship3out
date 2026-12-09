/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "circuit_ops.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

void ship_circuit_load_faces(ShipCircuitResources *resources,bool mirror)
{
 /* Decoded in place in the persistent load block, as retail keeps it. */
 _Static_assert(sizeof(TrackFace)==24,"faces decode in place");
 u8 *wire=ship_archive_entry(1);u32 count=ship_archive_entry_size()/24;
 if(!wire)abort();
 Circuit *c=&resources->circuit;c->face_count=count;
 c->faces=(TrackFace *)(void *)wire;
 for(u32 i=0;i<count;++i){const u8 *p=wire+i*24;TrackFace f;
 for(unsigned j=0;j<4;++j)f.point[j]=(s16)ship_asset_u16(p+j*2);
 f.normal=(Normal){(s16)ship_asset_u16(p+8),(s16)ship_asset_u16(p+10),(s16)ship_asset_u16(p+12)};
 f.texture_index=p[14];f.flags=p[15];memcpy(f.tint_bytes,p+16,8);c->faces[i]=f;}
 if(mirror)ship_circuit_mirror_faces(c);
 ship_archive_next();
}
