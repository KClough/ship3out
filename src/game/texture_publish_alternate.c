/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "texture_store.h"

void ship_texture_publish_alternate(ShipTextureStore *store, ShipTextureBatch *batch)
{
    ship_texture_publish_bank(store, batch, SHIP_TEXTURE_ALTERNATE);
}
