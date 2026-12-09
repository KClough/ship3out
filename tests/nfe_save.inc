#include "frame.h"

static bool save_gpu_capture;
void __real_gpu_gp0(uint32_t);
void __wrap_gpu_gp0(uint32_t value)
{
    if (save_gpu_capture) word(value);
    __real_gpu_gp0(value);
}
static void save_name_cases(void)
{
    static const int32_t speeds[] = {INT32_MIN, -1, 0, 1, 2, 3, 4, INT32_MAX};
    static const uint32_t extra[] = {UINT32_MAX, INT32_MAX};
    for (unsigned s = 0; s < sizeof speeds / sizeof *speeds; ++s)
        for (unsigned t = 0; t < 26; ++t)
            for (unsigned team = 0; team < 11; ++team) {
                if(team==0)nfe_trace("save-name-track",(unsigned)s*26u+t);
                uint32_t track = t < 24 ? t : extra[t - 24];
                uint32_t craft = team < 10 ? team : UINT32_MAX;
                char name[64]; memset(name, 0xa5, sizeof name);
                ship_frontend_save_name(speeds[s], track, craft, name);
                assert(fwrite(name, sizeof name, 1, out) == 1);
                for (int32_t port = -1; port <= 2; ++port) {
                    char path[96]; memset(path, 0x5a, sizeof path);
                    ship_frontend_save_path(name, path, port);
                    assert(fwrite(path, sizeof path, 1, out) == 1);
                }
            }
}
static void save_header_cases(void)
{
    QuadTextureResource icon;
    memset(&icon, 0xa5, sizeof icon);
    icon.palette_x = 960; icon.palette_y = 511;
    icon.palette_width = 16; icon.palette_height = 1;
    icon.pixel_x = 1000; icon.pixel_y = 496; icon.pixel_height = 16;
    gpu_gp0(0xa0000000); gpu_gp0(0); gpu_gp0(512u << 16 | 1024u);
    for (uint32_t i = 0; i < 1024u * 512u / 2; ++i)
        gpu_gp0((i * 173u + 977u) ^ 0x5a79b35du);
    for (unsigned n = 0; n < 259; ++n) {
        if(!(n%8))nfe_trace("save-header",n);
        char name[48] = {0};
        if (n < 256) name[0] = (char)n;
        else if (n == 256) strcpy(name, "AZaz09 -_<>!\177\200\377");
        else memset(name, 'z', n == 257 ? 41 : 46);
        for (unsigned block = 0; block < 2; ++block) {
            if (block && strlen(name) > 41) continue;
            uint32_t storage[66]; memset(storage, 0xa5, sizeof storage);
            uint8_t *record = (uint8_t *)(storage + 1);
            save_gpu_capture = true;
            ship_frontend_save_header(record, name, &icon, block);
            save_gpu_capture = false;
            assert(storage[0] == 0xa5a5a5a5 && storage[65] == 0xa5a5a5a5);
            assert(record[0] == 'S' && record[1] == 'C' && record[2] == 0x11 && record[3] == 2);
            assert(fwrite(storage, sizeof storage, 1, out) == 1);
        }
    }
}
static void save_icon_cases(void)
{
    static uint16_t vram[1024 * 512];
    for (unsigned n = 0; n < 4; ++n) {
        nfe_trace("save-icon",n);
        nfe_trace("save-icon-resource-start",n);
        resource(2, 0);
        nfe_trace("save-icon-resource-done",n);
        QuadTextureResource *icon = NULL;
        texture_palette_cursor_x = 960; texture_palette_cursor_y = 480;
        texture_pixels_cursor_x = 640; texture_pixels_cursor_y = 0;
        ship_active_heap = n & 2 ? temp : main_heap;
        save_gpu_capture = true;
        ship_active_heap = ship_temp_heap;
        icon = ship_texture_upload_indexed(ship_archive_entry(0), 1);
        ship_archive_next();
        icon = ship_texture_upload_indexed(ship_archive_entry(0), 1);
        ship_archive_next();
        ship_active_heap = main_heap;
        save_gpu_capture = false;
        assert(ship_active_heap == main_heap && ship_archive.next == 0);
#if UINTPTR_MAX > UINT32_MAX
        assert((uintptr_t)icon > UINT32_MAX);
#endif
        word(texture_palette_cursor_x); word(texture_palette_cursor_y); word(texture_pixels_cursor_x); word(texture_pixels_cursor_y);
        assert(icon && fwrite(icon, sizeof *icon, 1, out) == 1);
        gpu_copy_vram(vram); assert(fwrite(vram, sizeof vram, 1, out) == 1);
    }
}
static void save_cases(void)
{
    nfe_trace("save-reset-graph",0);
    ResetGraph(0);
    ShipFrame frame = {.head = 1};
    assert(ship_frame_bind(&frame) == NULL);
    frame.previous_draw = (void (*)(void))DrawSyncCallback(ship_frame_complete);
    nfe_trace("save-names-begin",0);
    save_name_cases();
    nfe_trace("save-headers-begin",0);
    save_header_cases();
    nfe_trace("save-icons-begin",0);
    save_icon_cases();
    DrawSyncCallback(frame.previous_draw);
    assert(ship_frame_bind(NULL) == &frame);
    nfe_trace("save-complete",0);
}
