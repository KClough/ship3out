/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "challenge_summary.h"
#include "progression.h"
#include "effects.h"
#include "scene_overlay.h"
#include "bios_libc.h"
#include "ship_abort.h"
#include <string.h>
extern const char format_speed_class[], result_format_name[], format_placing[], format_score[];
extern const char ordinal_st[], ordinal_nd[], ordinal_rd[], ordinal_th[];
extern const int32_t challenge_track_order_one[8];
static const char *bounded(const char *text, size_t size)
{
    if (!memchr(text, 0, size))
        abort();
    return text;
}
/* 80106350 over the text renderer's packet stream (retail 80198620). */
static POLY_FT4 *quad(ShipTextRenderer *text, int32_t texture, int32_t x, int32_t y, int32_t width, int16_t height)
{
    ShipRenderer stream = {.packets = (uint8_t *)text->next};
    POLY_FT4 *packet = ship_effect_texture_rect(&stream, text->textures[texture], x, y, width, height, 1, 1, 0);
    text->next = (POLY_FT4 *)stream.packets;
    return packet;
}
static void draw(const ShipMenuText *menu, const char *text, int32_t x, int32_t y)
{
    ship_text_string(menu->text, (const uint8_t *)text, x, y, 15, menu->link_mode, menu->font_override);
}
static void placing(const ShipMenuText *menu, char *text, uint8_t place, int32_t y)
{
    static const char *const suffixes[3] = {ordinal_st, ordinal_nd, ordinal_rd};
    ship_bios_sprintf(text, format_placing, (int32_t)place, (uint32_t)place - 1u < 3u ? suffixes[place - 1] : ordinal_th);
    draw(menu, text, 140, y);
}
int32_t ship_challenge_summary(const ShipMenuText *menu, ShipExtendedTextRenderer *extended, int32_t mode,
                               const ChallengeResult *result, const RosterEntry *setup, uint16_t texture_base,
                               const char speed_classes[8][8], const char tracks[4][8][64],
                               const char teams[8][64])
{
    static const int16_t underline[4][2] = {{56, 0}, {40, 2}, {32, 1}, {112, 3}};
    char text[256];
    if (mode == 2)
        return 30;
    const int32_t class_id = setup->track_group, selected = result->track, kind = result->kind;
    if (result->speed_class > 7 || class_id < 0 || class_id > 2 || (class_id == 1 && (uint32_t)selected - 1u > 7u) ||
        kind > 3)
        abort();
    ship_bios_sprintf(text, format_speed_class, bounded(speed_classes[result->speed_class], 8));
    draw(menu, text, 28, 47);
    const int32_t track = class_id == 2 ? selected + 7 : class_id == 1 ? challenge_track_order_one[selected - 1] : selected + 13;
    int32_t unused_class;
    const int32_t name = class_id * 8 + ship_challenge_class(track, &unused_class);
    if (name >= 32)
        abort();
    ship_bios_sprintf(text, result_format_name, bounded((const char *)tracks + (size_t)name * 64, 64));
    draw(menu, text, 28, 65);
    ship_bios_sprintf(text, result_format_name, bounded(teams[ship_challenge_craft_order(result->player_ship)], 64));
    draw(menu, text, 28, 83);
    POLY_FT4 *quads[7];
    const int32_t first_texture = (int16_t)(uint16_t)(texture_base + 4u), base = (int16_t)texture_base;
    for (int32_t row = 0; row < 3; ++row) {
        const int32_t y = 113 + row * 18;
        quads[row * 2] = quad(menu->text, first_texture + row * 2, 28, y, 80, 16);
        quads[row * 2 + 1] = quad(menu->text, first_texture + row * 2 + 1, 28, y + 12, 64, 8);
        if (row == 2 && kind == 3)
            quads[6] = quad(menu->text, base + underline[kind][1], 140, 179, underline[kind][0], 4);
        if (kind == 0 || kind == 3)
            placing(menu, text, result->place[row], y);
        if (kind == 1) {
            ship_bios_sprintf(text, format_score, (int32_t)result->score[row]);
            draw(menu, text, 140, y);
        }
        if (kind >= 2)
            ship_text_extended_time(extended, result->time[row], kind == 2 ? 140 : 252, y, 16, 0, kind == 3, 128, 11);
        if (kind == 3) {
            ship_bios_sprintf(text, format_score, (int32_t)result->score[row]);
            draw(menu, text, 364, y);
        }
        if (row == 2 && kind != 3)
            quads[6] = quad(menu->text, base + underline[kind][1], 140, 179, underline[kind][0], 4);
    }
    for (unsigned i = 0; i < 7; ++i)
        ship_overlay_link_ft4(menu->text->head, quads[i]);
    return 187;
}
