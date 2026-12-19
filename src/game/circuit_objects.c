/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

void ship_circuit_objects(ShipCircuitResources *resources,TrackObject *head)
{
 size_t total=0;for(TrackObject *node=head;node;node=node->next)++total;
 if(total>=INT16_MAX||total>=UINT32_MAX/sizeof(*resources->objects))abort();
 resources->objects=ship_heap_alloc_rear(ship_active_heap,(total+1)*sizeof(*resources->objects));if(!resources->objects)abort();resources->object_count=total;
 size_t n=0;for(TrackObject *node=head;node;node=node->next)resources->objects[n++]=node;
 for(s32 j=0;j<resources->circuit.section_count;++j){Section *s=&resources->circuit.sections[j];s16 indices[128],count=0;
 if(resources->batches){
     ShipCircuitBatch *batch=&resources->batches[j];
     for(unsigned i=0;i<batch->count;++i){
         ShipCircuitTriangle *entry=&batch->triangles[i];
         if(entry->owner_frame)entry->owner_index=ship_circuit_object_index(resources,entry->owner_frame);
     }
 }
 if(s->overlap_bounds[2]!=255)for(size_t k=0;k<total;++k){TrackObject *object=resources->objects[k];
 object->view->x=object->x;object->view->y=object->y;object->view->z=object->z;
 if(ship_circuit_overlap(resources,s,object)){if(count==128)abort();indices[count++]=k;}}
 s->objects=ship_heap_alloc_rear(ship_active_heap,count*sizeof(*s->objects));if(!s->objects)abort();s->object_count=count;memcpy(s->objects,indices,count*sizeof(*s->objects));}
}
