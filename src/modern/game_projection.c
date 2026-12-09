/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_renderer.h"
#include "ship_abort.h"

ShipViewProjection ship_game_view_projection(s16 left, s16 right, s32 width,
                                             s16 height, s16 horizontal_scale, s16 vertical_scale)
{
    /* Retail sign-extends the low half of width, not the full C argument. */
    s32 divisor=(s16)width,difference=(s32)right-left;
    s32 numerator=(s32)((u32)horizontal_scale*(u32)difference);
    if(!divisor || (numerator==INT32_MIN && divisor==-1))abort();
    s32 screen=numerator/divisor;
    numerator=(s32)(((u32)vertical_scale*(u32)divisor)<<8);
    s32 denominator=(s32)((u32)horizontal_scale*(u32)height);
    if(!denominator || (numerator==INT32_MIN && denominator==-1))abort();
    return (ShipViewProjection){screen, numerator / denominator, left};
}

void ship_game_projection(ShipGameRenderer *game,s16 left,s16 right,s32 width,
                          s16 height,s16 horizontal_scale,s16 vertical_scale)
{
    const ShipViewProjection lens = ship_game_view_projection(left, right, width, height,
                                                             horizontal_scale, vertical_scale);
    const s32 divisor = (s16)width, difference = (s32)right - left, aspect = lens.aspect;
    game->screen=lens.screen;game->aspect=aspect;game->distance=lens.distance;
    game->renderer->screen=difference;game->renderer->near=difference;
    game->renderer->horizontal=(s32)((u32)(divisor>>1)*269u)>>8;
    s32 vertical=(s32)((u32)(s32)height*(u32)aspect)>>9;
    game->renderer->vertical=(s32)((u32)vertical*269u)>>8;
}
