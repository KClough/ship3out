#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "controller_driver.h"
#include "pad_native.h"
#include "pal.h"
#include <libapi.h>
#include <libetc.h>
#include <libgpu.h>

typedef struct {
    uint8_t ports[2][40], history[16][2][40];
    int32_t configured[8], read, write, delay, counter, clock, guard, fields;
    uint32_t callbacks;
} Image;
static int states[8], alignments[8], controlled;
static uint32_t callback_count, trace[32], trace_count, random_state = 0x76543210;
static unsigned device_index(unsigned port)
{
    assert((port & ~0x13u) == 0);
    return (port >> 4) * 4 + (port & 3);
}
static uint32_t random_word(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}
static ShipControllerPoll poll;
static ShipFrame frame;
static ShipControllerDriver driver = {.poll = &poll, .frame = &frame};
static ShipOrderingTag ot[1074];
int __real_PadGetState(int);
int __real_PadSetActAlign(int, char *);
int __wrap_PadGetState(int port)
{
    if (!controlled) return __real_PadGetState(port);
    trace[trace_count++] = 0x100u | (unsigned)port;
    return states[device_index((unsigned)port)];
}
int __wrap_PadSetActAlign(int port, char *data)
{
    if (!controlled) return __real_PadSetActAlign(port, data);
    const uint8_t expected[] = {0, 1, 255, 255, 255, 255};
    assert(memcmp(data, expected, sizeof expected) == 0);
    trace[trace_count++] = 0x200u | (unsigned)port;
    return alignments[device_index((unsigned)port)];
}
static void on_poll(void *context)
{
    assert(context == &callback_count && driver.guard == 1);
    ++callback_count;
    int32_t before = poll.clock;
    ship_controller_poll();
    assert(poll.clock == before);
}
static void transfer(Image *image, int save)
{
    if (save) {
        memcpy(image->ports, driver.ports, sizeof image->ports);
        memcpy(image->history, poll.history, sizeof image->history);
        memcpy(image->configured, driver.configured, sizeof image->configured);
        image->read = poll.read_index; image->write = poll.write_index;
        image->delay = poll.delay; image->counter = poll.counter;
        image->clock = poll.clock; image->guard = driver.guard;
        image->fields = frame.fields;
    } else {
        memcpy(driver.ports, image->ports, sizeof image->ports);
        memcpy(poll.history, image->history, sizeof image->history);
        memcpy(driver.configured, image->configured, sizeof image->configured);
        poll.read_index = image->read; poll.write_index = image->write;
        poll.delay = image->delay; poll.counter = image->counter;
        poll.clock = image->clock; driver.guard = image->guard;
        frame.fields = image->fields;
    }
}

static void consumer(void)
{
    controlled = 0;
    memset(&poll, 0, sizeof poll);
    memset(&driver, 0, sizeof driver);
    driver.poll = &poll; driver.frame = &frame;
    ship_psyz_clock_reset();
    ResetGraph(0);
    ship_psyz_pad_input(0, true, 0x4008, 0, 0, false);
    ship_psyz_pad_input(1, false, 0, 0, 0, false);
    memset(driver.ports, 0xa5, sizeof driver.ports);
    ship_controller_install(&driver, true);
    assert(poll.clock == 0 && driver.ports[0][0] == 0);
    ship_controller_callback(&driver, on_poll, &callback_count);
    uint64_t start = ship_psyz_clock()->fields;
    for (unsigned step = 0; step < 40; ++step) {
        uint16_t held = (uint16_t)(1u << (step % 16));
        ship_psyz_pad_input(0, true, held, 0, 0, false);
        ship_psyz_advance_to(ship_psyz_clock()->next_field);
        ship_controller_publish(&poll, &frame);
        assert(ship_controller_take(&poll, &frame) == 1);
        uint8_t *pad = ship_controller_pad(&poll, 0);
        assert(pad && pad[0] == 0 && pad[1] == 0x41);
        uint16_t released = (uint16_t)(pad[2] | (uint16_t)pad[3] << 8);
        assert((uint16_t)(released ^ UINT16_MAX) == held);
        assert(poll.current[1][0] == 0xff && PadGetState(0x10) == 0);
        for (unsigned i = 4; i < 40; ++i) assert(pad[i] == 0xa5);
    }
    assert(poll.clock == 800 && ship_psyz_clock()->fields == start + 40);
    ship_psyz_pad_input(0, false, 0, 0, 0, false);
    ship_psyz_advance_to(ship_psyz_clock()->next_field);
    assert(driver.ports[0][0] == 0xff && PadGetState(0) == 0);
    ship_psyz_pad_input(0, true, 0x1234, 0, 0, false);
    ship_frame_enter(&frame);
    uint32_t before = callback_count;
    ship_psyz_advance_to(ship_psyz_clock()->next_field);
    assert(callback_count == before && driver.ports[0][0] == 0);
    ship_frame_leave(&frame);
    assert(callback_count == before + 1);
    ship_controller_stop(&driver);
    int32_t clock = poll.clock;
    ship_psyz_pad_input(0, false, 0, 0, 0, false);
    ship_psyz_advance_to(ship_psyz_clock()->next_field);
    assert(poll.clock == clock && driver.ports[0][0] == 0);
    PadStartCom();
    ship_psyz_advance_to(ship_psyz_clock()->next_field);
    assert(driver.ports[0][0] == 0xff && PadGetState(0) == 0);
    PadStopCom();
    printf("Native controller consumer: pointers=%zu; 40 button fields, disconnect/reconnect, IRQ deferral, stop/restart\n", sizeof(void *));
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb"); assert(out);
    ship_psyz_clock_reset(); ResetGraph(0);
    frame.count = 1; frame.buffers[0].ot = ot;
    assert(ship_frame_bind(&frame) == NULL);
    assert(ship_controller_bind(&driver) == NULL);
    controlled = 1;
    for (unsigned scenario = 0; scenario < 1024; ++scenario) {
        Image image;
        for (size_t i = 0; i < sizeof image; ++i) ((uint8_t *)&image)[i] = (uint8_t)random_word();
        image.read = (int32_t)(random_word() % 16);
        image.write = (int32_t)(random_word() % 16);
        image.delay = (int32_t)(random_word() % 5);
        image.counter = (int32_t)(random_word() % 5);
        image.guard = scenario % 7 == 0;
        for (unsigned port = 0; port < 2; ++port) {
            image.ports[port][0] = scenario % 4 ? 0 : 0xff;
            image.ports[port][1] = scenario % 3 ? 0x41 : 0x80;
            for (unsigned slot = 0; slot < 4; ++slot) {
                image.ports[port][2 + slot * 8] = random_word() % 4 ? 0 : 0xff;
                unsigned index = port * 4 + slot;
                image.configured[index] = (int32_t)(random_word() % 3);
                states[index] = (int)(random_word() % 9) - 1;
                alignments[index] = (int)(random_word() % 2);
            }
        }
        if (scenario == 1) {
            image.clock = INT32_MAX - 10; image.fields = INT32_MAX;
            image.delay = image.counter = 0; image.write = 15; image.read = 0;
        } else if (scenario == 2) {
            image.delay = 0; image.counter = INT32_MAX;
        }
        trace_count = callback_count = 0;
        transfer(&image, 0);
        ship_controller_callback(&driver, scenario & 1 ? on_poll : NULL, &callback_count);
        ship_controller_poll();
        transfer(&image, 1); image.callbacks = callback_count;
        assert(fwrite(&image, sizeof image, 1, out) == 1);
        assert(fwrite(&trace_count, sizeof trace_count, 1, out) == 1);
        assert(fwrite(trace, sizeof *trace, trace_count, out) == trace_count);
    }
    assert(fclose(out) == 0);
    consumer();
    assert(ship_controller_bind(NULL) == &driver);
    assert(ship_frame_bind(NULL) == &frame);
    puts("Controller producer: 1024 complete state and ordered device-call captures");
    return 0;
}
