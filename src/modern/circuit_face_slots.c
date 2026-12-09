/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

void ship_circuit_face_slots(ShipCircuitResources *resources,FaceSlot slots[24],s32 selected)
{
 for(unsigned i=0;i<24;++i){slots[i].count=0;slots[i].face=-1;}
 for(s32 n=0;n<4;++n){if(n!=selected){ship_archive_next();continue;}
 const u8 *wire=ship_archive_entry(0);u32 bytes=ship_archive_entry_size();if(bytes<144)abort();
 for(unsigned i=0;i<24;++i)slots[i]=(FaceSlot){(s16)ship_asset_u16(wire+i*6),(s16)ship_asset_u16(wire+i*6+2),(s16)ship_asset_u16(wire+i*6+4)};
 resources->face_animation=0;u32 offset=144;
 for(s32 i=0;i<resources->circuit.face_count;++i){TrackFace *f=&resources->circuit.faces[i];f->flags&=0x45;
 if(f->flags&1){if(offset==bytes)abort();f->flags|=wire[offset++]&0x7f;if(f->flags&0x20)f->texture_index=4;}}
 ship_archive_next();}
}
