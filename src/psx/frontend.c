#include "frontend_psx.h"
#include "frontend_language.h"
#include "psx.h"
#include "languages/de.h"
#include "languages/es.h"
#include "languages/fr.h"
#include "languages/it.h"
#include "asset.h"
#include "nfe_state.h"
#include "sound_init.h"
#include "wipe/pad.h"
#include <stdio.h>
#include <string.h>

void ship_game_frontend_setup_pages(ShipGame *game)
{
    ShipFrontendMenuPage *pages = game->host->frontend.pages;
    /* There is no serial-link driver in this build. */
    pages[11].items[5].enabled = 0;
    ShipFrontendMenuPage *setup = &pages[12];
    setup->items[8] = setup->items[7];
    ship_asset_put16(setup->items[8].retained + 0xda, 174);
    ship_asset_put16(setup->title + 0x42, 9);
    uint8_t *label = setup->items[7].retained;
    ship_asset_put16(label + 0xe0, 999);
    static const char *const labels[] = {DE_LANGUAGE, FR_LANGUAGE, EN_LANGUAGE, IT_LANGUAGE, ES_LANGUAGE};
    if (game->display_mode == SHIP_LANGUAGE_RUSSIAN) ship_russian_encode(label, RU_LANGUAGE);
    else strcpy((char *)label, labels[game->display_mode]);

    /* The original audio rows 2/3 contain values, not labels. */
    strcpy((char *)pages[16].items[2].retained, (const char *)game->language.strings[64]);
    strcpy((char *)pages[16].items[3].retained, (const char *)game->language.strings[65]);
    pages[16].items[3].enabled = game->playlist.count != 0;

    /* Make room for FPS and TV standard before the original position editor. */
    ShipFrontendMenuPage *video = &pages[17];
    memmove(&video->items[4], &video->items[2], 3 * sizeof video->items[0]);
    ship_asset_put16(video->items[2].retained + 0xe0, 999);
    video->items[3] = video->items[2];
    strcpy((char *)video->items[0].retained, (const char *)game->language.strings[66]);
    strcpy((char *)video->items[1].retained, (const char *)game->language.strings[67]);
    strcpy((char *)video->items[2].retained, FRONTEND_TEXT(game, FPS_LIMIT));
    strcpy((char *)video->items[3].retained, FRONTEND_LABEL(game, "VIDEO", RU_PSX_VIDEO));
    ship_asset_put16(video->title + 0x42, 7);
}

/* The editable bank is separate from the saved bindings until Exit. */
static uint8_t *frontend_bindings(ShipFrontendRuntime *front)
{
    const int port = front->pages[13].selected;
    return front->card + 0x34 + port * 54 + (front->pads[port].type == 0x2300 ? 18 : 0);
}

static bool frontend_change_binding(ShipGame *game, int row, int step, bool confirm)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    uint8_t *bank = frontend_bindings(front);
    if (row == 9) {
        if (confirm) ship_game_frontend_apply_controls(game, front->card + 0x34);
        return false;
    }
    if (row == 8) {
        if (!confirm) return false;
        uint8_t defaults[160];
        ship_frontend_controls_defaults(defaults);
        memcpy(bank, defaults + (bank - front->card), 16);
        return true;
    }
    static const uint16_t digital[] = {PAD_CROSS, PAD_CIRCLE, PAD_TRIANGLE, PAD_SQUARE, PAD_L2, PAD_R2, PAD_R1, PAD_L1};
    static const uint16_t negcon[] = {0x8ff1, 0x8ff0, PAD_TRIANGLE, 0x8ff2, PAD_R1, PAD_CIRCLE};
    const bool twist = front->pads[front->pages[13].selected].type == 0x2300;
    const uint16_t *buttons = twist ? negcon : digital;
    const unsigned count = twist ? 6 : 8;
    const uint16_t old = ship_asset_u16(bank + 2 * row);
    unsigned next = 0;
    while (next < count && buttons[next] != old) ++next;
    if (next == count) next = step < 0 ? count - 1 : 0;
    else next = (next + (step < 0 ? count - 1 : 1)) % count;
    /* Swap, rather than orphaning the action that used this button. */
    for (unsigned i = 0; i < 8; ++i)
        if (ship_asset_u16(bank + 2 * i) == buttons[next]) {
            ship_asset_put16(bank + 2 * i, old);
            break;
        }
    ship_asset_put16(bank + 2 * row, buttons[next]);
    return true;
}

static bool frontend_calibration(ShipGame *game, int row, int step, bool confirm)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    uint8_t *twist = front->card + 0xc0;
    if (row == 4) {
        if (!confirm) return false;
        if (front->pages[13].selected == 1) {
            game->entry.p2_twist_center_offset = (int8_t)twist[0];
            game->entry.p2_twist_endpoint = twist[1];
            game->entry.p2_twist_dead_zone = twist[2];
        } else {
            game->entry.p1_twist_center_offset = twist[0];
            game->entry.p1_twist_endpoint = twist[1];
            game->entry.p1_twist_dead_zone = twist[2];
        }
        return false;
    }
    if (row == 3) {
        if (!confirm) return false;
        twist[0] = 0;
        twist[1] = 80;
        twist[2] = 6;
        return true;
    }
    const int value = (row ? twist[row] : (int8_t)twist[row]) + step;
    /* ship_controller_calibrate divides by the active steering range. */
    const int low = row == 0 ? -128 : row == 1 ? twist[2] + 1 : 0;
    const int high = row == 0 ? 127 : row == 1 ? 128 : twist[1] - 1;
    if (!step || value < low || value > high) return false;
    twist[row] = (uint8_t)value;
    return true;
}

bool ship_game_frontend_adjust(ShipGame *game, int step, bool confirm)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    const int row = front->pages[front->screen].selected;
    if (front->screen == 14) return frontend_change_binding(game, row, step, confirm);
    if (front->screen == 15) return frontend_calibration(game, row, step, confirm);
    uint8_t *card = front->card;
    if (row < 2) {
        if (!step) return false;
        uint8_t *level = card + 8 + row * 2;
        int volume = ship_asset_u16(level) + step * 5;
        volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
        ship_asset_put16(level, volume);
        if (row == 0) ship_sound_cd_volume(&game->sound, volume * 255 / 100);
        else ship_sound_master_volume(&game->sound, volume, volume);
    } else if (row == 2) {
        card[0x12] ^= 1;
        ship_sound_output_mode(&game->sound, card[0x12] ? 1 : 2, (ShipSoundExternal){0});
    } else if (row == 3) {
        const unsigned last = game->playlist.count + 1;
        const unsigned track = card[0x10];
        card[0x10] = step < 0 ? (track <= 1 || track > last ? last : track - 1)
                               : (track >= last ? 1 : track + 1);
    } else return false;
    return true;
}

static void frontend_draw_binding(ShipExtendedTextRenderer *text, uint16_t mask, bool twist, int y, int color, int shade)
{
    const char *label;
    switch (mask) {
    case PAD_TRIANGLE: if (twist) { label = "B"; break; }
        ship_text_extended(text, 0x44, 330, y, 8, 0x81, color); return;
    case PAD_CROSS: ship_text_extended(text, 0x45, 330, y, 8, 0x81, color); return;
    case PAD_SQUARE: ship_text_extended(text, 0x46, 330, y, 8, 0x81, color); return;
    case PAD_CIRCLE: if (twist) { label = "A"; break; }
        ship_text_extended(text, 0x47, 330, y, 8, 0x81, color); return;
    case PAD_L1: label = "L1"; break;
    case PAD_L2: label = "L2"; break;
    case PAD_R1: label = twist ? "R" : "R1"; break;
    case PAD_R2: label = "R2"; break;
    case 0x8ff0: label = "II"; break;
    case 0x8ff1: label = "I"; break;
    case 0x8ff2: label = "L"; break;
    default: label = "-"; break;
    }
    ship_text_extended_string(text, (const uint8_t *)label, 330, y, 8, color, shade);
}

static void frontend_draw_video_value(ShipGame *game, ShipExtendedTextRenderer *text, int row, int y, int color)
{
    const uint8_t *card = game->host->frontend.card;
    static const char *const limits[] = {"25", "30", "50", "60"};
    const char *value;
    if (row == 0) value = (const char *)game->language.strings[card[0x10e] ? 154 : 153];
    else if (row == 1) value = card[0x10f] ? FRONTEND_LABEL(game, "16:9 WIDESCREEN", RU_PSX_WIDE)
                                           : FRONTEND_LABEL(game, "4:3 STANDARD", RU_PSX_STANDARD);
    else if (row == 2) value = psx_menu_fps == PSX_FPS_UNLIMITED ? FRONTEND_TEXT(game, UNCAPPED)
                                                                 : limits[psx_menu_fps];
    else value = psx_menu_ntsc ? FRONTEND_LABEL(game, "NTSC 60 HZ", RU_PSX_NTSC)
                               : FRONTEND_LABEL(game, "PAL 50 HZ", RU_PSX_PAL);
    ship_text_extended_string(text, (const uint8_t *)value, 330, y, 8, color, game->text_shade);
}

void ship_game_frontend_draw_values(ShipGame *game, ShipExtendedTextRenderer *text)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    const ShipFrontendMenuPage *page = &front->pages[front->screen];
    const uint8_t *card = front->card;
    const int shade = game->text_shade;
    ship_text_extended_string(text, page->title + 3, 28, 65, 16, 11, shade);
    const int count = ship_asset_u16(page->title + 0x42);
    int y = 94;
    for (int i = 0; i < count; ++i) {
        if (!page->items[i].enabled) continue;
        const int color = i == page->selected ? 7 : 8;
        ship_text_extended_string(text, page->items[i].retained, 36, y, 8, color, shade);
        const uint8_t *value = NULL;
        char number[8];
        if (front->screen == 14 && i < 8) {
            frontend_draw_binding(text, ship_asset_u16(frontend_bindings(front) + i * 2),
                                  front->pads[front->pages[13].selected].type == 0x2300, y, color, shade);
        } else if (front->screen == 15 && i < 3) {
            snprintf(number, sizeof number, "%d", i ? card[0xc0 + i] : (int8_t)card[0xc0]);
            value = (const uint8_t *)number;
        } else if (front->screen == 16 && i < 4) {
            if (i == 2) value = game->language.strings[card[0x12] ? 151 : 150];
            else if (i == 3 && card[0x10] <= 1) value = game->language.strings[152];
            else {
                snprintf(number, sizeof number, "%u", (unsigned)(i == 3 ? card[0x10] : ship_asset_u16(card + 8 + i * 2)));
                value = (const uint8_t *)number;
            }
        } else if (front->screen == 17 && i < 4) {
            frontend_draw_video_value(game, text, i, y, color);
        }
        if (value) ship_text_extended_string(text, value, 330, y, 8, color, shade);
        y += 11;
    }
}
