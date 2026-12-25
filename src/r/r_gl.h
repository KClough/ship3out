#ifndef WIPE_R_GL_H
#define WIPE_R_GL_H

#include "r_models.h"
#include "r_track.h"
#include "r_world.h"
#include "r_profile.h"
#include "wipe/gpu.h"

/* GL consumes camera-space triangles. Projection is scale.xy, origin.xy in
 * SDL GPU clip coordinates; NULL projection means positions already in NDC.
 * Material uses the same packed flags, CLUT and page as r_world.frag. */
typedef struct RGL RGL;
typedef struct {
    float xyz[3], uv[2];
    uint8_t color[4];
    uint32_t material;
} RGLVertex;
typedef struct {
    uint32_t material, uv;
    float weight;
} RGLFade;
typedef enum { RGL_FLAT, RGL_WORLD, RGL_COCKPIT, RGL_SKY } RGLDepth;

RGL *r_gl_create(SDL_Renderer *renderer, int *limit);
void r_gl_destroy(RGL *gl);
SDL_Texture *r_gl_draw(RGL *gl, const DecodedScene *scene, RSample sample, int w, int h, int factor, ColourMode color,
                       int width, int height, float horizontal, RProfiler *profile);
SDL_Texture *r_gl_video(RGL *gl, const uint8_t *rgb, int w, int h, int pitch);
bool r_gl_read(RGL *gl, const char *path, uint32_t *crc);

/* Implemented by the shared world builder; called once per raster. */
RWorld *r_gl_world_create(void);
/* Returns the prepared framebuffer clear RGB, or NULL on failure. */
const uint8_t *r_gl_world_prepare(RWorld *world, const DecodedScene *scene, RSample sample,
                                  int w, int h, int width, int height, float horizontal, RProfiler *profile);
void r_gl_world_draw(RWorld *world, RGL *gl, const DecodedScene *scene,
                     int w, int h, int width, int height, RProfiler *profile);
/* Batches consecutive triangles until state changes. NULL clip = full raster.
 * blend: 0 opaque, 1 average, 2 add, 3 subtract, 4 quarter, 5 premultiplied fade. */
void r_gl_pass(RGL *gl, const SDL_Rect *clip, const float projection[4], RGLDepth depth, unsigned blend);
void r_gl_overlay_grid(RGL *gl, float sx, float sy, float x, float y);
void r_gl_triangle(RGL *gl, const RGLVertex vertices[3], const RGLFade *fade);

/* r_models_create(NULL) and r_track_create(NULL) retain CPU data for GL.
 * Ranges are in the same units as the SDL_GPU draw stream, gaps excluded by caller. */
void r_gl_models(RGL *gl, const RModels *models, const DecodedScene *scene, const RModelCamera *camera,
                 const RContacts *contacts, uint32_t first, uint32_t count);
/* Returns opaque-only gaps valid until the next view is staged. */
RGaps r_gl_track_stage(RGL *gl, const RTrack *track, const DecodedScene *scene,
                       const RTrackCamera *camera, unsigned view, RGaps gaps);
void r_gl_track(RGL *gl, const RTrack *track, const DecodedScene *scene, const RTrackCamera *camera,
                uint32_t first, uint32_t count);

typedef struct {
    float center[4], across[4], along[4];
    uint32_t receivers[2][4];
} RRoadGlow;
typedef struct {
    RShadowProjection shadows[SCENE_SHIP_COUNT];
    uint32_t glow_count, pad[3];
    RRoadGlow glows[SCENE_SHIP_COUNT];
} RRoadLighting;
void r_gl_road_lighting(RGL *gl, const RTrack *track, const DecodedScene *scene,
                        const RTrackCamera *camera, const RRoadLighting *road, const SDL_Rect *clip,
                        RTrackRange range, RGaps gaps);
#endif
