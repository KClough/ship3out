/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_PRESENTATION_CAMERA_H
#define SHIP_PRESENTATION_CAMERA_H

#include "game_visibility.h"
#include "transform_object.h"
#include <string.h>

/* Values survive the next camera update. The section index belongs to the
 * loaded circuit; release retained views before tearing down that circuit.
 * Do not retain a ViewObject: its rotation link and projection cache are live. */
typedef struct {
    MATRIX local, basis;
    ShipViewProjection lens;
    int32_t section;
    int16_t geometry[2], rot[3], lag[3];
    uint8_t flags;
} ShipCameraFrame;

/* Disposable adapter for the native model and effect APIs. A binding must
 * stay at its address; only the pointer-free frame may be copied. */
typedef struct {
    TransformObject position, rotation;
    ViewCamera camera;
} ShipCameraBinding;

static inline void ship_camera_publish(ShipCameraFrame *out, const ViewCamera *camera,
                                       const Circuit *circuit, ShipViewProjection lens, int x, int y)
{
    const TransformObject *root = (const TransformObject *)camera->object->rotation;
    while (root->parent) root = root->parent;
    memcpy(&out->local, camera->object, sizeof out->local);
    memcpy(&out->basis, root, sizeof out->basis);
    out->section = camera->section ? (int32_t)(camera->section - circuit->sections) : -1;
    out->lens = lens;
    out->geometry[0] = x;
    out->geometry[1] = y;
    memcpy(out->rot, camera->rot, sizeof out->rot);
    memcpy(out->lag, camera->lag, sizeof out->lag);
    out->flags = camera->flag_1c;
}

static inline ViewCamera *ship_camera_bind(ShipCameraBinding *out, const ShipCameraFrame *frame,
                                          const Circuit *circuit)
{
    memcpy(&out->position, &frame->local, sizeof frame->local);
    memcpy(&out->rotation, &frame->basis, sizeof frame->basis);
    out->position.parent = &out->rotation;
    out->rotation.parent = NULL;
    out->position.transform_dirty = out->rotation.transform_dirty = 1;
    out->camera.object = (ViewObject *)(void *)&out->position;
    out->camera.section = frame->section < 0 ? NULL : &circuit->sections[frame->section];
    memcpy(out->camera.rot, frame->rot, sizeof frame->rot);
    memcpy(out->camera.lag, frame->lag, sizeof frame->lag);
    out->camera.flag_1c = frame->flags;
    return &out->camera;
}
#endif
