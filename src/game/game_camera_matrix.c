/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_renderer.h"
#include "camera_projection.h"
const MATRIX *ship_game_camera_matrix(const ShipGameRenderer *game, const TransformObject *object)
{
    while (object->parent) object=object->parent;
    const MATRIX *source=(const MATRIX *)object;
    ship_world_projection(game->renderer->gte, source->m, game->aspect, game->screen, game->distance);
    return source;
}
