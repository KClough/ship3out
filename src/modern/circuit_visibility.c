/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

void ship_circuit_load_visibility(ShipCircuitResources *resources)
{
 /* Decoded in place in the persistent load block, as retail keeps it. */
 u8 *wire=ship_archive_entry(1);u32 count=ship_archive_entry_size()/2;
 if(!wire)abort();
 resources->visibility=(u16 *)(void *)wire;resources->visibility_count=count;
 for(u32 i=0;i<count;++i)resources->visibility[i]=ship_asset_u16(wire+i*2);
 ship_archive_next();
}
void ship_circuit_fix_visibility(ShipCircuitResources *resources)
{
 size_t offset=0;
 for(s32 i=0;i<resources->circuit.section_count;++i){Section *s=&resources->circuit.sections[i];
 if(s->visibility_counts[2]<0||s->visibility_counts[1]<0||s->visibility_counts[0]<0||offset>resources->visibility_count||(size_t)s->visibility_counts[2]>resources->visibility_count-offset)abort();
 size_t end=offset+s->visibility_counts[2];
 if((size_t)s->visibility_counts[1]>end||(size_t)s->visibility_counts[0]>resources->visibility_count-offset)abort();
 s->visibility_lists[0]=s->visibility_lists[2]=resources->visibility+offset;
 s->visibility_lists[1]=resources->visibility+end-s->visibility_counts[1];offset=end;
 }
}
