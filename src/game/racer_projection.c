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

static void bind_pair(Racer *racer, ShipViewport pair[2], DRAWENV *first, DRAWENV *second,
                      int x, int y, int width, int height)
{
    pair[0] = (ShipViewport){.clip = {x, y + 256, width, height}, .draw = first};
    pair[1] = (ShipViewport){.clip = {x, y, width, height}, .draw = second};
    racer->drawenv_page_0 = pair;
    racer->drawenv_page_1 = pair + 1;
}

void ship_racers_bind_views(const ShipRacerRuntime *runtime, ShipViewport views[3][2], ShipDisplay *display)
{
    Racer *first = &runtime->racers[runtime->primary];
    if (runtime->viewport_mode == 1 || runtime->viewport_mode == 2) {
        const bool vertical = runtime->viewport_mode == 2;
        DRAWENV *bank = display ? (vertical ? display->quadrants : display->strips_and_tiles) : NULL;
        const int width = vertical ? 256 : 512, height = vertical ? 256 : 128;
        bind_pair(first, views[0], bank ? bank + 2 : NULL, bank, 0, 0, width, height);
        bind_pair(&runtime->racers[runtime->secondary], views[1], bank ? bank + 3 : NULL,
                  bank ? bank + 1 : NULL, vertical ? 256 : 0, vertical ? 0 : 128, width, height);
    } else if (runtime->viewport_mode == 0) {
        bind_pair(first, views[0], display ? display->background : NULL,
                  display ? display->background + 1 : NULL, 0, 0, 512, 256);
    }
    /* Row 1 gets the overlay even when it is one of the local players. */
    bind_pair(&runtime->racers[1], views[2], display ? display->overlay : NULL,
              display ? display->overlay + 1 : NULL, 0, 0, 512, 256);
}
