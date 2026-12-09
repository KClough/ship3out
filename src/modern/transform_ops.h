/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_TRANSFORM_OPS_H
#define SHIP_MODERN_TRANSFORM_OPS_H
#include <stdint.h>
#include <libgte.h>
#include "transform_object.h"
#include "view.h"
/* 801354f4: one full TransformObject from the active game heap, or NULL.
 * Initializes only the original matrix, translation, flag, link and tail
 * fields; all padding and the secondary 0x20 matrix remain untouched.
 * ViewObject is the existing prefix view of this full allocation. */
TransformObject *ship_view_allocate(void);
/* 80135cdc: copies m and t column by column: m[0..2][c], then t[c]. */
void ship_matrix_copy(const MATRIX *source, MATRIX *destination);
/* 80135d50: rotation == 0 copies only t[0..2]; every other value copies only
 * m[0..2][0..2]. Padding and the unselected fields are untouched. Self-copy and
 * aligned overlap preserve the retail traversal (column, then row, for
 * rotation; increasing element index for translation), not memmove semantics. */
void ship_matrix_copy_part(const MATRIX *source, MATRIX *destination, uint8_t rotation);
/* 80135990: rotation halfwords from rz/ry/rx through rsin/rcos, sets the +0x40
 * update flag. local_m21 receives sin(ry) unscaled, as in retail. */
void ship_transform_rotation(TransformObject *transform, int16_t rz, int16_t ry, int16_t rx);
/* 8013558c: camera rotation halfwords from three angles, sets the +0x40 flag.
 * Cameras pass the view object behind ViewObject.rotation. */
void ship_transform_camera_rotation(TransformObject *transform, int16_t a, int16_t b, int16_t c);
/* 80135574: stores the view position and sets the +0x40 update flag. */
void ship_view_position(ViewObject *object, int32_t x, int32_t y, int32_t z);
#endif
