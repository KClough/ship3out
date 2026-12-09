/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"
#include "ship_abort.h"
int32_t ship_progression_track(int32_t index,int32_t mode,const int32_t order[8])
{
    if(mode==2)return (int32_t)((uint32_t)index+8);
    if(mode==1)return order[index];
    if(mode==0)return (int32_t)((uint32_t)index+14);
    /* No resident caller supplies another mode. Retail returns a stale t5
     * register there, which is not a portable C function return contract. */
    abort();
}
