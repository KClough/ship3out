#ifndef SHIP_GAME_SCENE_H
#define SHIP_GAME_SCENE_H

#include <libgte.h>
#include "renderer.h"
#include "graphics.h"
#include "transform_object.h"

/* TransformObject retains its original first 0x44 scalar bytes, including a
 * cached 32-byte matrix at +0x20; only its parent pointer widens. A cached matrix
 * is not a second TransformObject and must never be accessed as one. */
void ship_scene_scale_matrix(MATRIX *matrix, s32 aspect, s32 depth);
MATRIX *ship_scene_resolve_transform(Gte *gte, TransformObject *transform);
void ship_scene_scale_transform(Gte *gte, TransformObject *transform,
                                s32 aspect, s32 depth);
#include "transform_ops.h"
#include "scene_record.h"

/* Retail 8012dea4. Insert the complete grid and selected 25-strip window after
 * head, preserving its previous successor and header length. Repeated calls
 * repair the previous ring cut before making the next. The local sky
 * pose is private; ancestor cache updates and GTE side effects remain.
 * The renderer's GTE/head are explicit; no framebuffer layout or guest globals.
 * Caller supplies the actual camera TransformObject and three signed angles. */
void ship_scene_submit(ShipRenderer *renderer, GridPrimitiveSet *record,
                       const TransformObject *camera, const s16 rotation[3],
                       s32 aspect, s32 depth);
void ship_scene_record_sky(const GridPrimitiveSet *grid, const SceneSky *sky);
void ship_sky_materialize(ShipSkyProjection *sky, GridPrimitiveSet *record);
void ship_sky_redraw(const ShipClassicSky *saved);

/* Actual game clear color state written at scene submission, not GPU registers. */
extern u8 frame_clear_red, frame_clear_green, frame_clear_blue;
#endif
