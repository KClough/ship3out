/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"

static Section *route_section(Circuit *c,s32 route)
{
 for(s32 i=0;i<c->section_count;++i)if(c->sections[i].route==route)return &c->sections[i];
 abort();
}
s32 ship_circuit_routes(ShipCircuitRoutes *routes,Circuit *circuit,s32 mode)
{
 u8 *wire=routes->wire;
 if(routes->bytes<offsetof(CircuitConfigWire,route_mode))abort();
 u8 *table=wire+offsetof(CircuitConfigWire,routes);
 /* Camera views define range only for modes 0/1; retail's other modes reuse
  * leftover register state. No shipped track has one, so reject before fixups. */
 for(unsigned i=0;i<CIRCUIT_ROUTE_COUNT;++i)
     if(ship_asset_u32(table+i*sizeof(CircuitRouteWire)+offsetof(CircuitRouteWire,mode))>1)abort();
 routes->entry_index=NULL;routes->entry=NULL;
 u32 selector=ship_asset_u32(wire+offsetof(CircuitConfigWire,fixup_word_index));
 if(selector>(routes->bytes-16)/4)abort();
 u8 *entry_b_mode=wire+offsetof(CircuitConfigWire,entry_b_mode);
 ship_asset_put32(wire+selector*4+12,4);ship_asset_put32(entry_b_mode,0);
 if(mode==2){s32 view=(s32)ship_asset_u32(wire+offsetof(CircuitConfigWire,selected_view_index));
 if(view<0||view>=CIRCUIT_ROUTE_COUNT)abort();
 u8 *entries=table+view*sizeof(CircuitRouteWire)+offsetof(CircuitRouteWire,entry_number);
 for(unsigned j=0;j<2;++j){u8 *slot=entries+j*4;s32 index=(s32)ship_asset_u32(slot);
 if(index>=0){if((size_t)index>=routes->entry_count)abort();routes->entry=routes->entries+index*sizeof(CircuitEntry);
 /* Keep the mutable serialized selection as bytes, not an unaligned s32*. */
 routes->entry_index=slot;break;}}}
 for(unsigned i=0;i<CIRCUIT_ROUTE_COUNT;++i){u8 *p=table+i*sizeof(CircuitRouteWire)+offsetof(CircuitRouteWire,route_number);
 s32 a=(s32)ship_asset_u32(p),b=(s32)ship_asset_u32(p+4);
 if(a!=-1&&b!=-1){s32 diff=a-b,distance=diff<0?(s32)(0u-(u32)diff):diff;
 if((a<b&&(circuit->section_count>>1)<distance)||(a>=b&&distance<(circuit->section_count>>1))){ship_asset_put32(p,b);ship_asset_put32(p+4,a);s32 swap=a;a=b;b=swap;}}
 routes->routes[i][0]=a>=0?route_section(circuit,a):NULL;routes->routes[i][1]=b>=0?route_section(circuit,b):NULL;}
 routes->start=routes->current=route_section(circuit,(s16)ship_asset_u16(wire+offsetof(CircuitConfigWire,start_route)));
 ship_asset_put32(entry_b_mode,0);return 0;
}
