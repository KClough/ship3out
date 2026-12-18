#ifndef SHIP_GAME_RENDERER_H
#define SHIP_GAME_RENDERER_H
#include "circuit_resources.h"
#include "scene_submit.h"
#include "render_resources.h"
#include "object_header.h"
#include "view.h"
#include "wipe/scene.h"
typedef struct {
    ShipRenderer *renderer;
    ShipCircuitResources *circuit;
    const ShipTextureBank (*banks)[2];
    ViewCamera *cameras[2]; s16 directions[2]; u32 frame;
    s32 aspect, screen, distance;
    bool scene_only; /* No original world or model packet consumer for this view. */
    ShipModelVertex models[256]; /* 8018f0cc: models of more than 128 vertices */
} ShipGameRenderer;
/* Retail's model queue: nodes 801e2624, modes 801e248c, colours 801e24cc and
 * count 801762d0. count stays within 0..64. */
typedef struct {
    ObjectHeader *nodes[64]; u8 modes[64]; u32 colors[64];
    uint32_t scene_owners[64];
    ShipModelLater scene_later[64]; /* the next PAL update, for R ramps and fades */
    s32 count;
} ShipModelQueue;
/* The push every retail queuer inlines: a full queue (count 64) is rendered
 * first (80141f68), then node, mode and colour are appended. Only mode 1
 * reads the colour; retail's other pushes leave the slot's earlier colour.
 * A count outside 0..64 aborts. */
void ship_model_queue_push(ShipGameRenderer *game, ShipModelQueue *queue, ObjectHeader *node,
                           u8 mode, u32 color, uint32_t scene_owner);
/* What the last pushed node shows at the next PAL update (see ShipModelSettings). */
void ship_model_queue_later(ShipModelQueue *queue, const ShipModelLater *later);
typedef struct {
    int32_t screen, aspect, distance;
} ShipViewProjection;
ShipViewProjection ship_game_view_projection(s16 left, s16 right, s32 width,
                                             s16 height, s16 horizontal_scale, s16 vertical_scale);
/* Retail 80135b8c: width uses its signed low half; division faults are fatal. */
void ship_game_projection(ShipGameRenderer *game,s16 left,s16 right,s32 width,
                          s16 height,s16 horizontal_scale,s16 vertical_scale);
void ship_game_camera_matrix(ShipGameRenderer *game, TransformObject *object);
s32 ship_game_camera_direction(const ShipCircuitResources *resources, const ViewCamera *camera);
void ship_game_visibility(ShipGameRenderer *game, s32 first_mode, ViewCamera *first,
                         s32 second_mode, ViewCamera *second);
void ship_game_world_load(const ShipCircuitResources *resources);
void ship_game_render_world(ShipGameRenderer *game, ViewCamera *camera);
void ship_game_sample_world(const ShipGameRenderer *game, uint32_t serial, unsigned view,
                            const ViewCamera *camera, bool override, const int32_t eye[3]);
void ship_game_frozen_world(const ShipGameRenderer *game, const ShipWorldSample *sample);
void ship_game_render_models(ShipGameRenderer *game, ShipModelQueue *queue);
#endif
