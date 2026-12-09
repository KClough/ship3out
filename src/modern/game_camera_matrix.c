/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_renderer.h"
void ship_game_camera_matrix(ShipGameRenderer *game, TransformObject *object)
{
    while (object->parent) object=object->parent;
    const MATRIX *source=(const MATRIX *)object;
    MATRIX matrix;
    for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)
        matrix.m[row][col]=row==1?(s32)((u32)((s32)source->m[row][col]*game->aspect))>>8:source->m[row][col];
    Gte *gte=game->renderer->gte;
    gte_write_ctrl(gte,26,game->screen);
    gte_write_ctrl(gte,5,0);gte_write_ctrl(gte,6,0);gte_write_ctrl(gte,7,game->distance>>1);
    for(unsigned i=0;i<5;++i)gte_write_ctrl(gte,i,ship_matrix_rotation_word(&matrix,i));
}
