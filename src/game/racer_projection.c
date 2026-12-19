/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "racer_projection.h"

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

void ship_racers_visual_reset(const ShipRacerRuntime *runtime, ShipDisplay *display,
                              ShipGameRenderer *game, ShipHudPackets *hud)
{
    hud->display = display;
    hud->racers = runtime->racers;
    ship_hud_points_init(hud);
    ship_racer_projection(game, &runtime->parameters);
}

void ship_racers_bind_views(const ShipRacerRuntime *runtime, ShipDisplay *display)
{
    Racer *first = &runtime->racers[runtime->primary];
    if (runtime->viewport_mode == 1 || runtime->viewport_mode == 2) {
        Racer *second = &runtime->racers[runtime->secondary];
        DRAWENV *bank = runtime->viewport_mode == 2 ? display->quadrants : display->strips_and_tiles;
        first->drawenv_page_1 = &bank[0];
        first->drawenv_page_0 = &bank[2];
        second->drawenv_page_1 = &bank[1];
        second->drawenv_page_0 = &bank[3];
    } else if (runtime->viewport_mode == 0) {
        first->drawenv_page_0 = &display->background[0];
        first->drawenv_page_1 = &display->background[1];
    }
    /* Row 1 gets the overlay even when it is one of the local players. */
    runtime->racers[1].drawenv_page_0 = &display->overlay[0];
    runtime->racers[1].drawenv_page_1 = &display->overlay[1];
}
