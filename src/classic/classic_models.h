#ifndef SHIP_CLASSIC_MODELS_H
#define SHIP_CLASSIC_MODELS_H
#include "renderer.h"
#include "../scene/scene.h"

typedef struct {
    uint8_t volume[SCENE_SHIP_COUNT];
    double brightness[SCENE_SHIP_COUNT];
    int16_t center[SCENE_SHIP_COUNT][2];
    uint32_t visible;
} ClassicGlowView;

typedef struct {
    uint64_t epoch;
    uint32_t generation, held;
    ClassicGlowView view[SCENE_VIEWS_MAX];
    double blend;
    bool pal;
} ClassicGlow;

void classic_glow_sample(ClassicGlow *state, const DecodedScene *scene, const uint16_t *pixels,
                         double blend, bool pal);

/* Private links and patched words. Run descriptors stay in the publication. */
typedef struct { uint8_t *retained, *step; } ClassicDrawPackets;
bool classic_bind_packets(uint8_t **page,size_t *capacity,const ClassicPackets *source);

/* Classic draws trackside objects between strips and batch triangles;
 * the model queue (ships, weapons, scenery) follows the circuit. */
void classic_models_submit(const DecodedScene *scene, unsigned view, double blend, bool trackside,
                           ClassicDrawPackets packets, ClassicGlowView *glow, ShipRenderer *renderer);
#endif
