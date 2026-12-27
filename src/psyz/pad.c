#include <libetc.h>
#include "pad_native.h"
#include "psyz_memory.h"
#include <assert.h>
#include <stddef.h>

/* Controller reports and aligned actuator buffers, sampled on the PAL bus. */
static struct {
    struct {
        unsigned char *buffer;
        unsigned char *actuators;
        int actuator_count, connection;
        bool connected, rumble, aligned;
        uint16_t held, airbrakes;
        uint32_t axes;
    } ports[2];
    bool running;
} pads;

bool ship_psyz_pad_memory(ShipPsyzVisit visit, void *ctx)
{
    /* The game owns both the input and actuator buffers. */
    for (unsigned port = 0; port < 2; ++port) {
#define PAD_FIELD(name) visit(ctx, &pads.ports[port].name, sizeof pads.ports[port].name)
        if (!PAD_FIELD(actuator_count) || !PAD_FIELD(connection) || !PAD_FIELD(connected) ||
            !PAD_FIELD(rumble) || !PAD_FIELD(aligned) || !PAD_FIELD(held) ||
            !PAD_FIELD(airbrakes) || !PAD_FIELD(axes)) return false;
#undef PAD_FIELD
    }
    return visit(ctx, &pads.running, sizeof pads.running);
}

void ship_psyz_pad_input(unsigned port, bool connected, uint16_t held, uint32_t axes, uint16_t airbrakes, bool rumble)
{
    assert(port < 2);
    pads.ports[port].connected = connected;
    pads.ports[port].held = held;
    pads.ports[port].axes = axes;
    pads.ports[port].airbrakes = airbrakes;
    if (!connected || !rumble) pads.ports[port].aligned = false;
    pads.ports[port].rumble = rumble;
}

uint16_t ship_psyz_pad_airbrakes(unsigned port)
{
    assert(port < 2);
    return pads.running && pads.ports[port].connected ? pads.ports[port].airbrakes : 0;
}

uint16_t ship_psyz_pad_motors(unsigned port)
{
    assert(port < 2);
    const uint8_t *actuators = pads.ports[port].actuators;
    if (!pads.running || !pads.ports[port].connected || !pads.ports[port].aligned ||
        !actuators || pads.ports[port].actuator_count < 2) return 0;
    return (uint16_t)actuators[0] | (uint16_t)actuators[1] << 8;
}

bool ship_psyz_pad_snapshot(unsigned port, uint8_t data[8])
{
    assert(port < 2);
    const bool present = pads.running && pads.ports[port].connected;
    ship_psyz_pad_encode(data, present, pads.ports[port].held, pads.ports[port].axes);
    return present;
}

void PadInitDirect(unsigned char *first, unsigned char *second)
{
    assert(first && second);
    pads.running = false;
    pads.ports[0].buffer = first;
    pads.ports[1].buffer = second;
    for (unsigned port = 0; port < 2; ++port) {
        pads.ports[port].aligned = false;
        pads.ports[port].connection = 0;
        pads.ports[port].actuators = NULL;
        pads.ports[port].actuator_count = 0;
        pads.ports[port].buffer[0] = 0xff;
        pads.ports[port].buffer[1] = 0;
    }
}

void PadStartCom(void)
{
    assert(pads.ports[0].buffer && pads.ports[1].buffer);
    pads.running = true;
}

void PadStopCom(void)
{
    pads.running = false;
}

void Psyz_PadField(void)
{
    if (!pads.running) return;
    for (unsigned port = 0; port < 2; ++port) {
        const bool present = ship_psyz_pad_snapshot(port, pads.ports[port].buffer);
        pads.ports[port].connection = !present ? 0 : pads.ports[port].rumble ? 6 : 2;
    }
}

int PadGetState(int port)
{
    if (port != 0 && port != 0x10) return 0;
    return pads.ports[(unsigned)port >> 4].connection;
}

void PadSetAct(int port, unsigned char *data, int length)
{
    assert((port == 0 || port == 0x10) && length >= 0 && length <= 6);
    assert(data || length == 0);
    pads.ports[(unsigned)port >> 4].actuators = data;
    pads.ports[(unsigned)port >> 4].actuator_count = length;
}

int PadSetActAlign(int port, char *data)
{
    assert(data);
    if (PadGetState(port) != 6 || data[0] != 0 || data[1] != 1) return 0;
    pads.ports[(unsigned)port >> 4].aligned = true;
    return 1;
}

int PadInfoAct(int port, int actno, int term)
{
    return PadGetState(port) == 6 && actno == -1 && !term ? 2 : 0;
}
