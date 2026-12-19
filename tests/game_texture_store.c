/* Native texture store cases through actual GPU/SDK uploads. */
#define _POSIX_C_SOURCE 200809L
#define TEXTURE_REF QuadTextureResource *
#include "hud_resources.h"
#include "asset.h"
#include "frame.h"
#include "wipe/gpu.h"
#include "test_assets.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { TEMP_BYTES = 0x70000, MAIN_BYTES = 0x10000, INPUT_BYTES = 0x1c000 };
static heap_blk *temp, *main_heap;
static u8 *wire, *compressed;
static FILE *capture;
static u16 vram[VRAM_W * VRAM_H];
static ShipTextureStore store;
static ShipTextureBatch batch;
static ShipHudQuads quads;
static ShipHudResources hud = {.quads = &quads};
static u8 *exe_assets;
static u32 exe_load;
static QuadTextureResource *textures[512];
static u8 *images[512];
static TexturePositionPair alternate_palettes[16];
#define LIVE(x) (x)
#define HUD(x) hud.x
void __real_gpu_gp0(uint32_t);
void __wrap_gpu_gp0(uint32_t word)
{
    if (capture) assert(fwrite(&word, 4, 1, capture) == 1);
    __real_gpu_gp0(word);
}
static void initialize(void)
{
    FILE *file = test_asset_open("files/SCES_028.45");
    assert(fseek(file, 0, SEEK_END) == 0); size_t size = (size_t)ftell(file); rewind(file);
    u8 *exe = malloc(size); assert(exe && fread(exe, size, 1, file) == 1 && fclose(file) == 0);
    temp = malloc(TEMP_BYTES); main_heap = malloc(MAIN_BYTES);
    wire = malloc(INPUT_BYTES); compressed = malloc(INPUT_BYTES);
    assert(temp && main_heap && wire && compressed);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp > UINT32_MAX && (uintptr_t)wire > UINT32_MAX);
#endif
    exe_assets = exe; exe_load = ship_asset_u32(exe + 0x18);
    ResetGraph(0);
    /* The guest branch's fixture registers the game's queue completion as the
     * draw callback; the native upload barrier waits on the same retirement. */
    static ShipFrame frame = {.head = 1};
    ship_frame_bind(&frame);
    DrawSyncCallback(ship_frame_complete);
}
static void arenas(unsigned mirror)
{
    memset(temp, 0, TEMP_BYTES); memset(main_heap, 0, MAIN_BYTES);
    ship_heap_init(temp, TEMP_BYTES, main_heap, MAIN_BYTES);
    memset(&store, 0, sizeof store); memset(textures, 0, sizeof textures);
    memset(alternate_palettes, 0, sizeof alternate_palettes);
    store.textures = textures; store.capacity = 512; store.count = 7;
    store.current_a = store.current_b = -1; store.mirror = mirror; store.palette_bank = 2;
    store.alternate_palettes = alternate_palettes; store.alternate_capacity = 16; store.alternate_count = 1;
    batch = (ShipTextureBatch){.images = images, .capacity = 512};
    s16 *bounds = store.palette_bounds, (*rects)[2] = store.palette_rects;
    const s16 initial[8] = {100,100,160,160,200,200,260,260}; memcpy(bounds, initial, sizeof initial);
    memset(rects, 0, sizeof(s16) * 16); rects[2][0] = 64; rects[2][1] = 32;
    rects[6][0] = 128; rects[6][1] = 64;
    LIVE(texture_palette_cursor_x) = 1008; LIVE(texture_palette_cursor_y) = 480;
    LIVE(texture_pixels_cursor_x) = 568; LIVE(texture_pixels_cursor_y) = 480;
}
static QuadTextureResource *load(unsigned opaque, s16 blend, s16 alternate)
{
    return opaque ? ship_texture_opaque(wire, blend) : ship_texture_load(&store, wire, blend, alternate);
}
static void record(FILE *out, const QuadTextureResource *texture, size_t size)
{
    u32 present = texture != NULL; assert(fwrite(&present, 4, 1, out) == 1);
    if (texture) {
        assert(fwrite(texture, texture->header.component_0_or_depth == 2 ? 6 : 38, 1, out) == 1);
        if (texture->header.component_0_or_depth == 2) {
            assert(fwrite(texture->u_top_left, 4, 1, out) == 1);
        }
    }
    assert(fwrite(wire, size, 1, out) == 1);
    s32 state[7] = {store.current_a, store.current_b, store.alternate_count,
        texture_palette_cursor_x, texture_palette_cursor_y, texture_pixels_cursor_x, texture_pixels_cursor_y};
    const TexturePositionPair *positions = alternate_palettes;
    assert(fwrite(state, sizeof state, 1, out) == 1 && fwrite(positions, 16 * sizeof *positions, 1, out) == 1);
}
static size_t texture(unsigned type, unsigned placement, unsigned reverse)
{
    memset(wire, 0, 1060); unsigned offset = type ? 0x218 : 0x38;
    ship_asset_put32(wire, 0x10); ship_asset_put32(wire + 4, type | (reverse ? 0x80000000u : 0));
    ship_asset_put16(wire + 12, 768); ship_asset_put16(wire + 14, 480);
    ship_asset_put16(wire + 16, type ? 256 : 16); ship_asset_put16(wire + 18, 1);
    for (unsigned i = 0; i < (type ? 256u : 16u); ++i) ship_asset_put16(wire + 20 + i * 2, i * 139 + 0x7c1f);
    const u16 xy[][2] = {{0,0},{128,128},{224,224},{512,64},{1,0},{2,0}};
    ship_asset_put16(wire + offset, xy[placement][0]); ship_asset_put16(wire + offset + 2, xy[placement][1]);
    ship_asset_put16(wire + offset + 4, 3); ship_asset_put16(wire + offset + 6, 2);
    for (unsigned i = 0; i < 12; ++i) wire[offset + 8 + i] = i * 19 + 7;
    return offset + 20;
}

static s16 live_count(void)
{
    return store.count;
}
static QuadTextureResource *live_texture(unsigned index)
{
    return store.textures[index];
}
static void publish(unsigned opaque)
{
    if (opaque == 2) ship_texture_publish_alternate(&store, &batch);
    else if (opaque) ship_texture_publish_opaque(&store, &batch);
    else ship_texture_publish(&store, &batch);
}
static void unpack(FILE *out)
{
    s16 count = (s16)ship_asset_u16(wire); u32 offset = 0;
    ship_texture_unpack(&batch, wire); assert(batch.count == count);
    u8 *storage = batch.storage;
    assert(fwrite(&count, 2, 1, out) == 1);
    for (s32 i = 0; i < count; ++i) {
        assert(batch.images[i] == storage + offset);
        assert(fwrite(&offset, 4, 1, out) == 1);
        offset += ship_asset_u32(wire + 4 + i * 4);
    }
    assert(fwrite(storage, offset, 1, out) == 1);
}
static void bank_from_disc(unsigned index)
{
    FILE *file = test_asset_open("files/WIPEOUT3/TRACKM01.PBP");
    u8 entry[12]; assert(fseek(file, 0x58 + index * 12, SEEK_SET) == 0 && fread(entry, 12, 1, file) == 1);
    u32 offset = ship_asset_u32(entry), expanded = ship_asset_u32(entry + 4), packed = ship_asset_u32(entry + 8);
    assert(expanded < INPUT_BYTES && packed < INPUT_BYTES);
    assert(fseek(file, offset, SEEK_SET) == 0 && fread(compressed, packed, 1, file) == 1 && fclose(file) == 0);
    if (expanded == packed) memcpy(wire, compressed, expanded);
    else {
        ship_lzss_decode(compressed, wire, expanded);
    }
}
static void texture_table(FILE *out)
{
    s16 count = live_count(); assert(fwrite(&count, 2, 1, out) == 1);
    for (s32 i = 7; i < count; ++i) {
        const QuadTextureResource *texture = live_texture(i);
        assert(fwrite(texture, texture->header.component_0_or_depth == 2 ? 6 : 38, 1, out) == 1);
        if (texture->header.component_0_or_depth == 2) assert(fwrite(texture->u_top_left, 4, 1, out) == 1);
    }
    assert(!temp->flag && !temp->next && temp->size == TEMP_BYTES - sizeof *temp && temp->used == temp->size);
}
static void hud_pointer(FILE *out, TEXTURE_REF pointer)
{
    for (s32 i = 7; i < live_count(); ++i) {
        bool equal = pointer == live_texture(i);
        if (equal) { assert(fwrite(&i, 4, 1, out) == 1); return; }
    }
    assert(!"HUD texture not in live store");
}
static void hud_packet(FILE *out, const POLY_FT4 *poly)
{
    u32 length = getlen(poly); const void *payload = (const OT_TYPE *)poly + 1;
    assert(length == 9 && fwrite(&length, 4, 1, out) == 1 && fwrite(payload, 36, 1, out) == 1);
}
static void hud_case(FILE *out)
{
    static const u32 addresses[14] = {0x80042650,0x800427d8,0x80042a34,0x800423bc,0x80042bd8,0x80042354,
        0x80042434,0x80042494,0x800424d8,0x800425c8,0x80042c34,0x80043768,0x800463c8,0x800421d0};
    arenas(0);
    memset(quads.pickup_narrow_quads, 0xa5, sizeof(POLY_FT4) * 3);
    memset(quads.rival_arrow_quads, 0xa5, sizeof(POLY_FT4) * 3);
    memset(quads.route_icon_quads, 0xa5, sizeof(POLY_FT4) * 3);
    capture = out;
    const void *banks[14];
    for (unsigned i = 0; i < 14; ++i) banks[i] = exe_assets + 0x800 + addresses[i] - exe_load;
    ship_hud_load(&store, &batch, banks, &hud);
    capture = NULL; texture_table(out);
    for (unsigned i = 0; i < 6; ++i) hud_pointer(out, HUD(pickup_and_rival_textures)[i]);
    for (unsigned i = 0; i < 6; ++i) hud_pointer(out, HUD(frame_textures)[i]);
    for (unsigned i = 0; i < 3; ++i) hud_pointer(out, HUD(split_frame_textures)[i]);
    for (unsigned i = 0; i < 3; ++i) hud_pointer(out, HUD(full_energy_textures)[i]);
    for (unsigned i = 0; i < 2; ++i) hud_pointer(out, HUD(full_bar_textures)[i]);
    for (unsigned i = 0; i < 2; ++i) hud_pointer(out, HUD(full_thrust_textures)[i]);
    for (unsigned i = 0; i < 2; ++i) hud_pointer(out, HUD(compact_bar_textures)[i]);
    for (unsigned i = 0; i < 1; ++i) hud_pointer(out, HUD(compact_thrust_textures)[i]);
    for (unsigned i = 0; i < 3; ++i) hud_pointer(out, HUD(compact_energy_textures)[i]);
    for (unsigned i = 0; i < 3; ++i) hud_pointer(out, HUD(lap_time_marker_textures)[i]);
    for (unsigned i = 0; i < 14; ++i) hud_pointer(out, HUD(pickup_icon_textures)[i]);
    for (unsigned i = 0; i < 5; ++i) hud_pointer(out, HUD(direction_icon_textures)[i]);
    hud_pointer(out, HUD(split_border_texture));
    s16 bases[2] = {HUD(compact_hud_icon_texture_base), HUD(full_hud_icon_texture_base)};
    assert(fwrite(bases, sizeof bases, 1, out) == 1);
    for (unsigned i = 0; i < 3; ++i) {
        hud_packet(out, &quads.pickup_narrow_quads[i]); hud_packet(out, &quads.rival_arrow_quads[i]);
        hud_packet(out, &quads.route_icon_quads[i]);
    }
    for (unsigned i = 0; i < 15; ++i) {
        assert(HUD(route_icon_blinks)[i].timer == -1 && HUD(route_icon_blinks)[i].on == 0);
        assert(HUD(energy_icon_blinks)[i].timer == -1 && HUD(energy_icon_blinks)[i].on == 0 && HUD(standing_flash_timers)[i] == 0);
    }
}

static void effect_texture_case(FILE *out, s16 start)
{
    arenas(0);
    store.count = start;
    const u32 addresses[4] = {0x800390e4,0x8003a510,0x8003b308,0x8003bd38};
    const void *banks[4];
    for (unsigned i = 0; i < 4; ++i) banks[i] = exe_assets + 0x800 + addresses[i] - exe_load;
    ShipEffectTextures effects;
    memset(&effects, 0xa5, sizeof effects);
    capture = out;
    ship_effect_textures_load(&store, &batch, banks, &effects);
    capture = NULL;
    const s16 count = live_count();
    assert(count == start + 30 && fwrite(&count, sizeof count, 1, out) == 1);
    for (s32 i = start; i < count; ++i)
        assert(fwrite(live_texture(i), 38, 1, out) == 1);
    const QuadTextureResource *const *groups[4] = {
        (const QuadTextureResource *const *)effects.frames,
        (const QuadTextureResource *const *)effects.fades,
        (const QuadTextureResource *const *)effects.sparks,
        (const QuadTextureResource *const *)&effects.event
    };
    const unsigned sizes[4] = {16,8,5,1};
    unsigned base = start;
    for (unsigned group = 0; group < 4; ++group) {
        for (unsigned i = 0; i < sizes[group]; ++i) {
            assert(groups[group][i] == live_texture(base + sizes[group] - 1 - i));
            hud_pointer(out, groups[group][i]);
        }
        base += sizes[group];
    }
    assert(!temp->flag && !temp->next && temp->used == TEMP_BYTES - sizeof *temp);
    gpu_copy_vram(vram); assert(fwrite(vram, sizeof vram, 1, out) == 1);
}

static void streamed_bank_match(void)
{
    /* Literals A, B; copy 10 bytes from window offset 1; end. A pixel
     * payload can split a match, and the next header can refer back to it. */
    const u8 packed[] = {0xa0, 0xd0, 0x80, 0x01, 0x70, 0, 0};
    ShipLzss stream = SHIP_LZSS_START(packed);
    u8 headers[8];
    ship_lzss_read(&stream, headers, 3);
    ship_lzss_read(&stream, NULL, 4);
    ship_lzss_read(&stream, headers + 3, 5);
    ship_lzss_finish(&stream);
    assert(!memcmp(headers, "ABABABAB", sizeof headers));
}

int main(int argc, char **argv)
{
    test_assets_require("check-game-texture-store", (const char *const[]){"files/SCES_028.45", "files/WIPEOUT3/TRACKM01.PBP", NULL});
    assert(argc == 2); initialize(); FILE *out = fopen(argv[1], "wb"); assert(out);
    streamed_bank_match();
    unsigned cases = 0;
    for (unsigned type = 0; type < 2; ++type)
        for (unsigned placement = type ? 1 : 0; placement < (type ? 4u : 6u); ++placement)
            for (unsigned mirror = 0; mirror < 2; ++mirror)
                for (unsigned reverse = 0; reverse < 2; ++reverse)
                    for (unsigned alt = 0; alt < 2; ++alt)
                        for (s16 blend = -1; blend <= 3; blend += 2) {
                            arenas(mirror); size_t size = texture(type, placement, reverse);
                            capture = out; QuadTextureResource *value = load(0, blend, alt); capture = NULL;
                            record(out, value, size); ++cases;
                        }
    for (unsigned type = 0; type < 2; ++type) {
        arenas(0); size_t size = texture(type, 3, 0);
        capture = out; QuadTextureResource *value = load(1, 1, 0); capture = NULL;
        record(out, value, size); ++cases;
    }
    for (unsigned type = 2; type < 8; ++type) {
        arenas(1); size_t size = texture(type, 3, 1);
        capture = out; QuadTextureResource *value = load(0, 1, 1); capture = NULL;
        assert(!value); record(out, value, size); ++cases;
    }
    const unsigned entries[] = {11,19,38,39,42,50};
    for (unsigned i = 0; i < sizeof entries / sizeof *entries; ++i)
        for (unsigned opaque = 0; opaque < 2; ++opaque)
            for (unsigned mirror = 0; mirror < 2; ++mirror) {
                arenas(mirror); bank_from_disc(entries[i]); unpack(out);
                capture = out; publish(opaque); capture = NULL;
                texture_table(out); ++cases;
            }
    hud_case(out); ++cases;
    gpu_copy_vram(vram); assert(fwrite(vram, sizeof vram, 1, out) == 1);
    const unsigned alternate_entries[] = {38,42,50};
    for (unsigned i = 0; i < 3; ++i)
        for (unsigned mirror = 0; mirror < 2; ++mirror)
            for (unsigned skip_first = 0; skip_first < 2; ++skip_first) {
                arenas(mirror); bank_from_disc(alternate_entries[i]); unpack(out);
                if (skip_first) {
                    u8 *image = batch.images[0];
                    /* Unsupported first TIM consumes neither a texture slot
                     * nor alternate palette position; later images still load. */
                    ship_asset_put32(image+4,(ship_asset_u32(image+4)&~7u)|2u);
                }
                capture=out; publish(2); capture=NULL; texture_table(out);
                s32 count=store.alternate_count;
                assert(!batch.storage);
                assert(fwrite(&count,4,1,out)==1 && fwrite(alternate_palettes,sizeof alternate_palettes,1,out)==1);
                ++cases;
            }
    gpu_copy_vram(vram); assert(fwrite(vram,sizeof vram,1,out)==1);
    const s16 starts[] = {7,31,255,482};
    for (unsigned i = 0; i < sizeof starts / sizeof *starts; ++i) {
        effect_texture_case(out, starts[i]); ++cases;
    }
    assert(fclose(out) == 0);
    free(temp); free(main_heap); free(wire); free(compressed); free(exe_assets);
    printf("textures: %u placement/CLUT/reversal/sentinel/opaque/real-bank/HUD cases, pointer=%zu\n", cases, sizeof(void *));
    return 0;
}
