/* Public SDK behavior against SCES_028.45's actual routines. Native pointers
 * never enter the serialized comparison; packet payloads and GPU state do. */
#include "wipe/gpu.h"
#include <libgpu.h>
#include <libetc.h>
#include "pal.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t vram[VRAM_W * VRAM_H];
static uint8_t rgb[VRAM_W * 1024 * 3];
static uint32_t controls[32], control_count;
static int record_controls;
void __real_gpu_gp1(uint32_t);
void __wrap_gpu_gp1(uint32_t word)
{
    if (record_controls) {
        assert(control_count < sizeof controls / sizeof *controls);
        controls[control_count++] = word;
    }
    __real_gpu_gp1(word);
}
static uint32_t completed;
static void OnDraw(void)
{
    assert(CheckCallback());
    ++completed;
}

static OT_TYPE second_view;
static void OnFirstView(void)
{
    assert(CheckCallback());
    DrawSyncCallback(OnDraw);
    DrawOTag(&second_view);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    ship_psyz_clock_reset();
    ship_psyz_advance_to(0);
    ResetGraph(0);
    const int widths[] = {256, 280, 320, 368, 512, 640};
    for (unsigned scenario = 0; scenario < 24; ++scenario) {
        unsigned pal = scenario / 12;
        DRAWENV env = {
            .clip = {scenario & 1 ? 65 : 64, 12, scenario & 2 ? 63 : 64, 32},
            .ofs = {-7, 9}, .tw = {16, 8, 32, 64}, .tpage = 0x12a,
            .dtd = 1, .dfe = scenario & 1, .isbg = 1,
            .r0 = 0x57, .g0 = 0x9b, .b0 = 0xcd,
        };
        gpu_set_colour(COLOUR_DITHER);
        gpu_gp1(0);
        gpu_gp0(0x02123456); gpu_gp0(0); gpu_gp0(0x02000400);
        DR_ENV packet;
        memset(&packet, 0xcc, sizeof packet);
        uint32_t length;
        SetVideoMode(pal);
        SetDrawEnv(&packet, &env);
        length = (uint32_t)getlen(&packet);
        assert(fwrite(&length, 4, 1, out) == 1);
        assert(fwrite(packet.code, 4, length, out) == length);
        assert(PutDrawEnv(&env) == &env);
        RECT rect = {64, 80, 1024, 0}; /* Queue clamping must not touch caller. */
        ClearImage(&rect, 0x19, 0x42, 0x73);
        assert(fwrite(&rect, sizeof rect, 1, out) == 1);
        uint32_t image[16], stored[16];
        for (unsigned i = 0; i < 16; ++i) image[i] = 0x03e0001fu ^ (i * 0x1020103u);
        rect = (RECT){256, 200, 8, 4};
        assert(LoadImage(&rect, image) >= 0);
        assert(DrawSync(0) == 0);
        memset(stored, 0xa5, sizeof stored);
        assert(StoreImage(&rect, stored) >= 0);
        assert(DrawSync(0) == 0);
        assert(MoveImage(&rect, 320, 200) >= 0);
        assert(DrawSync(0) == 0);
        assert(!memcmp(image, stored, sizeof image));
        assert(fwrite(stored, sizeof stored, 1, out) == 1);
        DISPENV disp = {
            .disp = {0, 0, widths[scenario % 6], scenario & 2 ? 480 : 240},
            .screen = {scenario & 1 ? -100 : 7, scenario & 1 ? -20 : 3,
                       scenario & 4 ? 300 : 0, scenario & 8 ? 400 : 0},
            .isinter = (scenario >> 1) & 1,
        };
        control_count = 0;
        record_controls = 1;
        assert(PutDispEnv(&disp) == &disp);
        assert(PutDispEnv(&disp) == &disp);
        record_controls = 0;
        assert(fwrite(&control_count, 4, 1, out) == 1);
        assert(fwrite(controls, 4, control_count, out) == control_count);
        assert(fwrite(&disp, sizeof disp, 1, out) == 1);
        gpu_gp1(0x03000000);
        uint32_t state[4] = {gpu_status_bits()};
        for (unsigned i = 0; i < 3; ++i) {
            gpu_gp1(0x10000003 + i);
            state[i + 1] = gpu_read();
        }
        assert(fwrite(state, sizeof state, 1, out) == 1);
        gpu_copy_vram(vram);
        assert(fwrite(vram, sizeof vram, 1, out) == 1);
        int display[4];
        gpu_display_rect(&display[0], &display[1], &display[2], &display[3]);
        assert(display[2] <= VRAM_W && display[3] <= 1024);
        assert(fwrite(display, sizeof display, 1, out) == 1);
        gpu_scanout();
        gpu_copy_display(rgb, display[2] * 3);
        size_t rgb_size = (size_t)display[2] * display[3] * 3;
        assert(fwrite(rgb, 1, rgb_size, out) == rgb_size);
    }
    /* A full SDK queue must back-pressure at a PAL boundary, retain each
     * copied stack RECT across ring wrap, and signal one completed batch. */
    DrawSyncCallback(OnDraw);
    const uint64_t start_field = ship_psyz_clock()->fields;
    for (unsigned i = 0; i < 100; ++i) {
        RECT rect = {400 + (i % 20), 300 + (i / 20), 1, 1};
        assert(ClearImage(&rect, (u8)(i * 7), (u8)(i * 11), (u8)(i * 13)) >= 0);
    }
    /* One transfer in flight and 63 waiting; the remaining submissions
     * each needed a PAL boundary to free a slot. */
    assert(ship_psyz_clock()->fields - start_field == 100 - 64);
    uint32_t queue_state[3];
    queue_state[0] = (uint32_t)DrawSync(1);
    queue_state[1] = completed;
    assert(DrawSync(0) == 0);
    assert(ship_psyz_clock()->fields - start_field == 100);
    queue_state[2] = completed;
    assert(DrawSyncCallback(NULL) == (u_long)OnDraw);
    assert(queue_state[0] > 0 && queue_state[1] == 0 && queue_state[2] == 1);
    assert(fwrite(queue_state, sizeof queue_state, 1, out) == 1);
    gpu_copy_vram(vram);
    assert(fwrite(vram, sizeof vram, 1, out) == 1);
    RECT immediate = {0, 490, 1024, 1};
    assert(ClearImage(&immediate, 0x19, 0x42, 0x73) >= 0);
    assert(DrawSync(0) == 0);
    assert(immediate.w == 1023);
    assert(fwrite(&immediate, sizeof immediate, 1, out) == 1);
    gpu_copy_vram(vram);
    assert(fwrite(vram, sizeof vram, 1, out) == 1);
    assert(fclose(out) == 0);
    /* Split-screen submits the second view from the first one's completion
     * callback, not as a waiting SDK queue entry. Both finish in one field. */
    OT_TYPE first_view;
    ClearOTagR(&first_view, 1);
    ClearOTagR(&second_view, 1);
    completed = 0;
    DrawSyncCallback(OnFirstView);
    DrawOTag(&first_view);
    ship_psyz_advance_to(ship_psyz_clock()->next_field);
    assert(completed == 1 && DrawSync(1) == 0);
    assert(DrawSyncCallback(NULL) == (u_long)OnDraw);
    printf("GPU frontend: pointers=%zu; 24 retail draw/display/cache/queue-copy/upload/readback scenarios; native MoveImage GP0 oracle; 100-item PAL queue/callback/ring-wrap gate\n", sizeof(void*));
    return 0;
}
