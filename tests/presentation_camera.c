#include "presentation_camera.h"
#include <assert.h>

int main(void)
{
    Section sections[2] = {0};
    Circuit circuit = {.sections = sections};
    ShipCameraBinding live = {0}, output = {0};
    TransformObject root = {0};
    live.position.parent = &live.rotation;
    live.rotation.parent = &root;
    live.camera.object = (ViewObject *)(void *)&live.position;
    live.camera.object->x = 123;
    live.camera.section = sections + 1;
    live.camera.rot[2] = -42;
    live.camera.lag[0] = 5;
    live.camera.flag_1c = 1;
    MATRIX basis = {0};
    basis.m[1][2] = -4096;
    memcpy(&root, &basis, sizeof basis);
    ShipCameraFrame frame[2];
    ship_camera_publish(frame, &live.camera, &circuit, (ShipViewProjection){.screen = 320}, 160, 60);
    live.camera.object->x = -94;
    live.camera.section = NULL;
    live.camera.rot[2] = 10;
    ship_camera_publish(frame + 1, &live.camera, &circuit, (ShipViewProjection){.screen = 256}, 160, 180);
    memset(&root, 0, sizeof root);
    memset(&live, 0, sizeof live);
    for (int i = 0; i < 100; ++i) {
        int view = i & 1;
        ViewCamera *camera = ship_camera_bind(&output, &frame[view], &circuit);
        assert(camera->object->x == (view ? -94 : 123));
        assert(camera->section == (view ? NULL : sections + 1));
        assert(camera->rot[2] == (view ? 10 : -42));
        assert(camera->lag[0] == 5 && camera->flag_1c == 1);
        assert(frame[view].lens.screen == (view ? 256 : 320));
        assert(frame[view].geometry[1] == (view ? 180 : 60));
        MATRIX sampled;
        memcpy(&sampled, camera->object->rotation, sizeof sampled);
        assert(sampled.m[1][2] == -4096);
        memset(&output, 0, sizeof output);
    }
}
