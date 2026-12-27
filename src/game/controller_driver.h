/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_CONTROLLER_DRIVER_H
#define SHIP_GAME_CONTROLLER_DRIVER_H
#include "controller.h"

typedef struct {
    ShipControllerPoll *poll;
    ShipFrame *frame;
    uint8_t ports[2][SHIP_CONTROLLER_RECORD_BYTES], actuators[16];
    int32_t configured[8], guard;
    bool native_pad;
    void (*callback)(void *context);
    void *callback_context;
} ShipControllerDriver;

/* These samples already passed through SDL's dead zone. Field-indexed
 * input instead keeps the retail calibration loaded from the executable. */
static inline void ship_controller_native_sticks(ShipControllerPoll *poll)
{
    for (unsigned pad = 0; pad < 8; pad++) {
        poll->calibration[pad].stick_center = 128;
        poll->calibration[pad].stick_dead = 0;
        poll->calibration[pad].stick_scale = 256;
    }
}

ShipControllerDriver *ship_controller_bind(ShipControllerDriver *driver);
/* 801207d4 / 801207a4 / 8011ff98 / 801208ec. */
void ship_controller_install(ShipControllerDriver *driver, bool native_pad);
void ship_controller_stop(ShipControllerDriver *driver);
void ship_controller_poll(void);
void ship_controller_callback(ShipControllerDriver *driver,
                              void (*callback)(void *), void *context);
/* 80120a88: negotiated pad's actuator count; zero before configuration. */
int32_t ship_controller_actuators(ShipControllerDriver *, uint32_t pad);
#endif
