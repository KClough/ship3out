/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
void ship_racer_projection(ShipGameRenderer *game,const ShipRacerClass *p)
{
    s32 diff=p->ba0-p->b6c;
    s32 q=(p->b38*diff)/p->d;
    s32 r=(s32)((u32)(p->c08*p->d)<<8)/(p->b38*p->bd4);
    game->aspect=r;game->screen=q;game->distance=p->b6c;
    game->renderer->screen=diff;game->renderer->near=diff;
    game->renderer->horizontal=(269*(p->d>>1))>>8;
    game->renderer->vertical=(269*((p->bd4*r)>>9))>>8;
}
