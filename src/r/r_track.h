#ifndef WIPE_R_TRACK_H
#define WIPE_R_TRACK_H

#include "r_scene.h"
#include <SDL3/SDL.h>

typedef struct {
    int32_t xyz[3];
    uint32_t fraction, surface, uv, material;
} RTrackVertex;

typedef struct {
    float projection[4];
    float row[3][4];             /* rotation rows; W carries aspect and depth offset */
    int32_t origin[4];
    uint32_t serial;
    float previous_weight;
    float pal_phase;
    uint32_t pad;
} RTrackCamera;

typedef struct {
    float uv[2][4];             /* camera-relative world XYZ to unit-square texture coordinates */
    float caster_plane[4];      /* positive on the side away from the road */
    uint32_t material[4];       /* UV bounds, PSX material, RGB modulation */
} RShadowProjection;

typedef struct { uint32_t first, count, surface_base; } RTrackRange;
typedef struct RTrack RTrack;

RTrack *r_track_create(SDL_GPUDevice *device);
void r_track_destroy(RTrack *track);
bool r_track_prepare(RTrack *track, SDL_GPUCommandBuffer *cmd, const RScene *scene);
void r_track_bind(const RTrack *track, SDL_GPURenderPass *pass);
RTrackRange r_track_range(const RTrack *track, unsigned view);
uint32_t r_track_first(const RTrack *track, size_t draw);
void r_track_shadows(RShadowProjection out[SCENE_SHIP_COUNT], const SceneView *projection,
                     const RView *view, const RView *previous, const SceneRaceMotion *motion, float blend);

#endif
