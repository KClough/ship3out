/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>
#include "circuit_ops.h"

void ship_circuit_load_sections(ShipCircuitResources *resources,bool mirror)
{
 u32 count=ship_archive_entry_size()/64;Circuit *c=&resources->circuit;c->section_count=count;
 if(count>UINT32_MAX/sizeof(*c->sections))abort();
 _Static_assert(sizeof(Section)>=64,"native sections retain all wire fields");
 u8 *wire=ship_archive_entry_capacity(1, count*sizeof(*c->sections));if(!wire)abort();
 c->sections=(Section *)(void *)wire;
 /* Backward decoding permits pointer-width expansion in the same owner. */
 for(u32 i=count;i--!=0;){u8 record[64];memcpy(record,wire+i*64,sizeof record);const u8 *p=record;Section *s=&c->sections[i];memset(s,0,sizeof *s);
 s->visibility_stamp=ship_asset_u32(p);s32 branch=(s32)ship_asset_u32(p+4);u32 prev=ship_asset_u32(p+8),next=ship_asset_u32(p+12);
 if((branch!=-1&&(branch<0||(u32)branch>=count))||prev>=count||next>=count)abort();
 s->branch=branch==-1?NULL:&c->sections[branch];s->prev=&c->sections[prev];s->next=&c->sections[next];
 for(unsigned j=0;j<3;++j){s->pos[j]=(s32)ship_asset_u32(p+16+j*4);s->visibility_counts[j]=(s16)ship_asset_u16(p+44+j*2);}
 s->object_count=(s16)ship_asset_u16(p+50);s->face=(s16)ship_asset_u16(p+52);s->face_count=(s16)ship_asset_u16(p+54);s->route=(s16)ship_asset_u16(p+56);
 s->flags=p[58];memcpy(s->overlap_bounds,p+59,4);s->wave_mark=(s8)p[63];
 /* Serialized object/visibility slots are allocator filler and stale offsets.
  * Real owners are installed by ship_circuit_objects/fix_visibility. */
 if(mirror&&(s->face<0||s->face_count<0||s->face>c->face_count-s->face_count))abort();}
 ship_archive_next();resources->axis_section=NULL;
 if(mirror)ship_circuit_mirror_sections(c);
}
