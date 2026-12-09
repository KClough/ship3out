#include "circuit_resources.h"
#include "ship_abort.h"
/* Route-index phase of 8011290c. Gameplay marker/bonus construction remains
 * a distinct consumer of these indices; it is not emulated by this phase. */
s32 ship_circuit_number_routes(ShipCircuitResources *resources)
{
 Circuit *c=&resources->circuit;Section *section=c->sections;s32 route=0,main=0;
 do{
 if(route>=c->section_count||route>INT16_MAX)abort();
 section->route=route;
 if(section->branch&&(section->branch->flags&8)){
 Section *fork=section;section=section->branch;
 do{if(++route>=c->section_count||route>INT16_MAX)abort();section->route=route;section=section->next;}while(!section->branch);
 section=fork->next;if(++route>=c->section_count||route>INT16_MAX)abort();section->route=route;++main;
 if(section==c->sections){++route;break;}}
 ++route;section=section->next;++main;
 }while(section!=c->sections);
 resources->route_count=route;resources->main_route_count=main;return route;
}
