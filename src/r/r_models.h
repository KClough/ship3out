#ifndef WIPE_R_MODELS_H
#define WIPE_R_MODELS_H

#include "r_scene.h"
#include <SDL3/SDL.h>

typedef enum { R_TRACK, R_MODEL, R_TRANSIENT, R_COCKPIT, R_FLARE } RGeometry;

typedef struct {
    uint32_t first, count, blend;
    float depth;
    RGeometry geometry;
} SemiDraw;

typedef struct { uint32_t first, count; } RModelRange;
typedef struct { RModelRange all, cockpit; } RModelDraws;

typedef struct {
    float projection[4];
    float row[3][4]; /* camera rotation/scale; W carries the Z offset */
    float pal_phase, pad[3]; /* PAL 2X-8X: substep fraction toward the next update */
} RModelCamera;

/* Camera-space contact planes the camera is inside of (RWallPlane): each
 * drawn ship's walls (SCENE_SHIP_WALL) and the surfaces instances and
 * effects touch (SCENE_CONTACT). A hull, exhaust or instance fragment past
 * one of its own draws just in front of where its ray crosses it, so that
 * surface never hides it; effects stand off theirs (r_world.c). */
enum { R_CONTACT_PLANES = 240 };
typedef struct { RWallPlane plane[R_CONTACT_PLANES]; } RContacts;
/* Ranges in RContacts, first | count << 16; 0 for none. */
typedef struct { uint32_t key, range; } RKeyedRange;
typedef struct {
    uint32_t ship[SCENE_SHIP_COUNT];
    RKeyedRange keyed[R_KEYED_CONTACTS]; /* by instance owner or effect motion key */
    uint32_t keyed_count;
} RContactRanges;

static inline uint32_t r_contact_range(const RContactRanges *ranges, uint32_t key)
{
    for (uint32_t i = 0; i < ranges->keyed_count; i++)
        if (ranges->keyed[i].key == key) return ranges->keyed[i].range;
    return 0;
}

/* Map a retained PAL view-space pose into the live view, in native units.
 * The second endpoint is used only when blending the previous scene. */
typedef struct { float row[3][4]; } RResolvedView;

typedef struct RModels RModels;

RModels *r_models_create(SDL_GPUDevice *device);
void r_models_destroy(RModels *models);
bool r_models_prepare(RModels *models, const RScene *scene);
RModelDraws r_models_view(RModels *models, const RScene *scene, const RView *view, const SceneView *projection,
                         const float rotation[9], const RResolvedView live_view[2], double blend,
                         RModelCamera *camera, const RContactRanges *contacts, SemiDraw *semis, size_t *semi_count);
void r_models_upload(RModels *models, SDL_GPUCopyPass *copy);
void r_models_bind(const RModels *models, SDL_GPURenderPass *pass);

#endif
