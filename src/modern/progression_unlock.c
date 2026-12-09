/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"
#include <stddef.h>
#include <string.h>
extern const uint8_t challenge_track_map[];
_Static_assert(offsetof(PlayerProfile,unlocks)==0x1e40,"fixed-width progress flags");
_Static_assert(offsetof(PlayerProfile,challenge_unlock_lead)==0x1f20,"fixed-width Challenge seed rows");
_Static_assert(offsetof(PlayerProfile,trial_unlocks)==0x2168,"fixed-width challenge flags");
void ship_progression_unlock(PlayerProfile *bank,uint8_t all)
{
    uint8_t *bytes=(uint8_t *)bank;
    const size_t challenge=offsetof(PlayerProfile,challenge_unlock_lead);
    for(unsigned row=0;row<4;++row){
        UnlockRow *flags=&bank->unlocks.rows[row];
        if(all){memset(flags,1,sizeof *flags);continue;}
        if(row<3){flags->modes[0]=1;flags->modes[1]=1;}
        for(unsigned cls=0;cls<2;++cls){
            for(unsigned i=0;i<4;++i){
                unsigned track=cls?challenge_track_map[i]:i+14;
                flags->tracks[track]=1;flags->groups[cls][i]=1;
            }
        }
    }
    if(all){
        for(unsigned cls=0;cls<2;++cls)for(unsigned row=0;row<4;++row){
            memset(bytes+challenge+cls*36+row*9,1,9);
            memset(bytes+0x2168+cls*36+row*9,1,9);
        }
        return;
    }
    for(unsigned cls=0;cls<2;++cls)for(unsigned row=0;row<3;++row){
        memset(bytes+0x2168+cls*36+row*9,1,5);
        memset(bytes+challenge+cls*36+row*9,1,2);
    }
    bytes[0x1f3c]=1;bytes[0x1f60]=1;
}
