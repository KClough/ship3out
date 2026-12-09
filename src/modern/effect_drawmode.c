/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_drawmode(ShipRenderer *ctx, int32_t dither, uint8_t blend, int32_t depth)
{
    DR_MODE *packet = (void *)ctx->packets;
    ctx->packets += sizeof *packet;
    SetDrawMode(packet, 1, dither, GetTPage(0, blend, 0, 0), NULL);
    ship_renderer_link(ctx->ot + (depth >> 6), packet);
}
