/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller_driver.h"
#include "pad_native.h"
#include <libapi.h>
#include <libetc.h>
#include <assert.h>
#include <string.h>

static ShipControllerDriver *current;

ShipControllerDriver *ship_controller_bind(ShipControllerDriver *driver)
{
    ShipControllerDriver *previous = current;
    current = driver;
    return previous;
}

int32_t ship_controller_actuators(ShipControllerDriver *driver, uint32_t pad)
{
    if (pad >= 8) return 0;
    ship_frame_enter(driver->frame);
    int32_t state = driver->configured[pad];
    ship_frame_leave(driver->frame);
    if (state != 1) return 0;
    return PadInfoAct(pad >= 4 ? (pad - 4) | 0x10 : pad, -1, 0);
}

void ship_controller_install(ShipControllerDriver *driver, bool native_pad)
{
    assert(current == driver);
    driver->native_pad = native_pad;
    memset(driver->actuators, 0, sizeof driver->actuators);
    memset(driver->configured, 0, sizeof driver->configured);
    ship_frame_init(driver->frame);
    driver->poll->clock = 0;
    if (native_pad) {
        /* These samples already passed through SDL's dead zone. Field-indexed
         * input instead keeps the retail calibration loaded from the executable. */
        for (unsigned pad = 0; pad < 8; pad++) {
            driver->poll->calibration[pad].stick_center = 128;
            driver->poll->calibration[pad].stick_dead = 0;
            driver->poll->calibration[pad].stick_scale = 256;
        }
    }
    PadInitDirect(driver->ports[0], driver->ports[1]);
    PadStartCom();
    VSync(20);
    VSyncCallback(ship_controller_poll);
    PadSetAct(0, driver->actuators, 2);
    PadSetAct(0x10, driver->actuators + 8, 2);
    ship_frame_enter(driver->frame);
    SetRCnt(0xf2000001, 0xffff, 0x2000);
    ship_frame_leave(driver->frame);
}

void ship_controller_stop(ShipControllerDriver *driver)
{
    assert(current == driver);
    VSyncCallback(NULL);
    ship_frame_restore_draw(driver->frame);
    PadStopCom();
}

void ship_controller_callback(ShipControllerDriver *driver,
                              void (*callback)(void *), void *context)
{
    ship_frame_enter(driver->frame);
    driver->callback = callback;
    driver->callback_context = context;
    ship_frame_leave(driver->frame);
}

void ship_controller_poll(void)
{
    static char alignment[6] = {0, 1, -1, -1, -1, -1};
    ShipControllerDriver *driver = current;
    assert(driver);
    if (driver->guard) return;
    driver->guard = 1;
    ship_frame_vblank();
    ShipControllerPoll *poll = driver->poll;
    poll->clock = (int32_t)((uint32_t)poll->clock + 20u);
    if (poll->delay != poll->counter) {
        poll->counter = (int32_t)((uint32_t)poll->counter + 1u);
    } else {
        int32_t write = poll->write_index;
        poll->counter = 0;
        poll->write_index = (write + 1) & 15;
        if (poll->write_index == poll->read_index)
            poll->read_index = (poll->write_index + 1) & 15;
        for (unsigned port = 0; port < 2; ++port) {
            uint8_t *record = driver->ports[port];
            if (record[0] == 0) {
                int multi = record[1] == 0x80;
                for (int slot = multi ? 3 : 0; slot >= 0; --slot) {
                    uint8_t *status = multi ? record + 2 + slot * 8 : record;
                    if (*status != 0) continue;
                    unsigned index = port * 4 + (unsigned)slot;
                    int state = PadGetState((int)(port * 16) + slot);
                    /* Retail keeps a negotiated pad stable through transient
                     * states. Native hotplug must renegotiate when it changes. */
                    if (!driver->native_pad && driver->configured[index] == 1 && state >= 2) state = 6;
                    if (state != 6 && state != 2) {
                        *status = 0xff;
                    }
                    if (state != 6 && (driver->native_pad || state != 2)) {
                        driver->configured[index] = 0;
                    } else if (state == 6 && !driver->configured[index] &&
                               PadSetActAlign((int)(port * 16) + slot, alignment)) {
                        driver->configured[index] = 1;
                    }
                }
            } else if (driver->native_pad) {
                memset(driver->configured + port * 4, 0, 4 * sizeof driver->configured[0]);
            }
            memcpy(poll->history[write][port], record, SHIP_CONTROLLER_RECORD_BYTES);
            poll->history_airbrakes[write][port] = ship_psyz_pad_airbrakes(port);
        }
    }
    if (driver->callback) driver->callback(driver->callback_context);
    driver->guard = 0;
}
