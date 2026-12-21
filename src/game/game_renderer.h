#ifndef SHIP_GAME_RENDERER_H
#define SHIP_GAME_RENDERER_H
#include "circuit_resources.h"
#include "scene_submit.h"
#include "render_resources.h"
#include "object_header.h"
#include "game_visibility.h"
#include "wipe/scene.h"
typedef struct {
    ShipRenderer *renderer;
    const ShipCircuitResources *circuit;
    const ShipTextureBank (*banks)[2];
    u32 frame;
    const ShipWatchVisibility *watch;
    s32 aspect, screen, distance;
    ShipModelVertex models[256]; /* 8018f0cc: models of more than 128 vertices */
} ShipGameRenderer;

/* Assets are circuit-local; local matrices belong to the publication. */
typedef struct {
    const ObjectHeader *node;
    MATRIX local;
} ShipModelPose;

/* Retail's model queue: nodes 801e2624, modes 801e248c, colours 801e24cc and
 * count 801762d0. count stays within 0..64. */
typedef struct {
    const ObjectHeader *nodes[64]; u8 modes[64]; u32 colors[64];
    const MATRIX *poses[64]; /* optional output pose, otherwise the node's local matrix */
    /* The published root and the route-marker eye can be distinct. Resolve
     * each only once per view, including across capacity flushes. */
    const TransformObject *parents[2];
    MATRIX parent_pose[2];
    MATRIX sampled[64];
    MATRIX projected[64]; /* output scratch; never overwrite a resident model's transform */
    uint32_t scene_owners[64];
    ShipModelLater scene_later[64]; /* the next PAL update, for R ramps and fades */
    s32 count;
} ShipModelQueue;
/* The push every retail queuer inlines: a full queue (count 64) is rendered
 * first (80141f68), then node, mode and colour are appended. Only mode 1
 * reads the colour; retail's other pushes leave the slot's earlier colour.
 * A count outside 0..64 aborts. */
void ship_model_queue_push(ShipGameRenderer *game, ShipModelQueue *queue, const ObjectHeader *node,
                           u8 mode, u32 color, uint32_t scene_owner);
void ship_model_queue_pose(ShipGameRenderer *, ShipModelQueue *, const ShipModelPose *,
                           u8 mode, uint32_t scene_owner);
/* What the last pushed node shows at the next PAL update (see ShipModelSettings). */
void ship_model_queue_later(ShipModelQueue *queue, const ShipModelLater *later);
void ship_game_projection(ShipGameRenderer *game,s16 left,s16 right,s32 width,
                          s16 height,s16 horizontal_scale,s16 vertical_scale);
const MATRIX *ship_game_camera_matrix(const ShipGameRenderer *game, const TransformObject *object);
void ship_game_world_load(const ShipCircuitResources *resources);
extern const ShipWorldSink ship_game_world_storage;
void ship_game_draw_world(ShipGameRenderer *, const ShipWorldView *);
void ship_game_sample_world(const ShipGameRenderer *game, uint32_t serial, unsigned view,
                            const ViewCamera *camera, bool override, const int32_t eye[3]);
void ship_game_frozen_world(const ShipGameRenderer *game, const ShipWorldSample *sample);
void ship_game_render_models(ShipGameRenderer *game, ShipModelQueue *queue);
#endif
