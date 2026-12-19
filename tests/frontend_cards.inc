/* Real directory-backed cards, through the frontend's poll/scan/upload path. */
#include "asset.h"
#include "card.h"
#include "wipe/card_image.h"
#include "wipe/config.h"
#include <unistd.h>

static void frontend_card_file(const char *directory, const char *name, unsigned blocks, uint8_t pixels)
{
    char path[128];
    assert(snprintf(path, sizeof path, "%s/%s", directory, name) < (int)sizeof path);
    FILE *file = fopen(path, "wb");
    assert(file);
    uint8_t header[256] = {'S', 'C', 0x11};
    for (unsigned i = 0; i < 16; ++i) ship_asset_put16(header + 96 + i * 2, (uint16_t)(i * 0x421));
    memset(header + 128, pixels, 128);
    assert(fwrite(header, sizeof header, 1, file) == 1);
    assert(!fflush(file) && !ftruncate(fileno(file), (off_t)blocks * 8192));
    assert(!fclose(file));
}

/* End-to-end: load a two-block Game file through both native entry points,
 * then change progress and check that autosave preserves opaque card bytes. */
static void frontend_game_save_check(const char *directory)
{
    char path[128];
    snprintf(path, sizeof path, "%s/card.mcd", directory);
    uint8_t raw[MC_SIZE], save[CARD_GAME_BYTES] = {'S', 'C', 0x11, 2};
    PlayerProfile profile = {0};
    ship_asset_put16(save + 0x100, 63);
    ship_asset_put16(save + 0x102, 190);
    memcpy(save + 0x112, "PAL", 4);
    profile.records[0][0][0][0] = (RecordEntry){.name = "PAL", .name_pad = {0xa1}, .time = 6000, .ship_class = 8};
    profile.best[0][0] = (BestRound){.name = "WIN", .rounds = {10}, .points = 40, .time_pad = {0xa2}, .time = 1000};
    profile.best[0][1] = (BestRound){.name = "PAL", .points = 20, .time = 1000};
    for (unsigned row = 0; row < 4; ++row) {
        profile.unlocks.rows[row].modes[0] = 1;
        profile.unlocks.rows[row].tracks[0] = 1;
    }
    enum { CHALLENGE_LEAD = 0x1f20 };
    ((uint8_t *)&profile)[CHALLENGE_LEAD] = 1;
    profile.championship_results_tail[0] = 3;
    memcpy(save + 0x124, &profile, 0x2270);
    save[0x242d] = 2;
    memset(save + 0x2400, 0x6c, 38);  /* Bytes after the six control rows. */
    memset(save + 0x242f, 0x7d, 0x3100 - 0x242f);
    memset(save + 0x3100, 0x8e, sizeof save - 0x3100);
    mc_format(raw);
    assert(mc_put(raw, CARD_GAME_FILE, save, sizeof save) && mc_save(path, raw));
    assert(ship_psyz_card_insert(0, path));

    uint8_t *rewards = ship_executable_at(&game.executable, 0x80175eec, 2);
    for (unsigned automatic = 0; automatic < 2; ++automatic) {
        player_profile = (PlayerProfile){0};
        RecordEntry *record = &player_profile.records[0][0][0][0];
        *record = (RecordEntry){.name = "ORIGINAL", .name_pad = {0x4a}, .time = 9000};
        player_profile.best[0][0] = (BestRound){.name = "ORIGINAL", .points = 40, .time_pad = {0x4b}, .time = 2000};
        player_profile.best[0][1] = (BestRound){.points = 20, .time = 2000};
        player_profile.championship_results_tail[1] = 3;
        for (unsigned row = 0; row < 4; ++row) player_profile.unlocks.rows[row].modes[1] = 1;
        race_cheat_flags.unlock_cheats[0] = rewards[0] = rewards[1] = 1;
        game.entry.music_volume = 79;
        if (automatic) ship_game_autoload(&game);
        else assert(ship_game_save(&game, false) == SHIP_SAVE_LOADED);
        assert(game.entry.music_volume == (automatic ? 79 : 63) && !strcmp(game.entry.local_p1_name, "PAL"));
        for (unsigned row = 0; row < 4; ++row) {
            const UnlockRow *flags = &player_profile.unlocks.rows[row];
            assert(flags->modes[0] == 0 && flags->modes[1] == 1 && flags->tracks[0] == 1);
        }
        assert(record->time == 6000 && record->ship_class == 8 && record->name_pad[0] == 0x4a);
        assert(!memcmp(record->name, "PAL\0INAL", 9));
        const BestRound *best = &player_profile.best[0][0];
        assert(best->time == 1000 && best->rounds[0] == 10 && best->time_pad[0] == 0x4b);
        assert(!memcmp(best->name, "WIN\0INAL", 9) && player_profile.best[0][1].time == 2000);
        assert(((const uint8_t *)&player_profile)[CHALLENGE_LEAD] == 1 && player_profile.championship_results_tail[0] == 3 &&
               player_profile.championship_results_tail[1] == 3);
        assert(race_cheat_flags.unlock_cheats[0] == 0 && rewards[0] == 2 && rewards[1] == 0);
    }

    player_profile.records[0][0][0][0].time = 5000;
    rewards[1] = 1;
    assert(ship_game_autosave(&game));
    CardImageFile file;
    assert(mc_read(path, raw) && mc_find(raw, CARD_GAME_FILE, &file) &&
           file.count == 2 && file.size == sizeof save);
    const uint8_t *first = raw + file.blocks[0] * MC_BLOCK;
    const uint8_t *second = raw + file.blocks[1] * MC_BLOCK;
    assert(ship_asset_u16(first + 0x100) == 63 && ship_asset_u32(first + 0x130) == 5000);
    assert(!memcmp(second + 0x400, save + 0x2400, 38));
    assert(!memcmp(second + 0x42f, save + 0x242f, MC_BLOCK - 0x42f));
    rewards[0] = rewards[1] = 0;
    ship_game_autoload(&game);
    assert(rewards[0] == 2 && rewards[1] == 1);
    assert(ship_psyz_card_insert(0, NULL));

    /* A logical file may stop at the end of the retail transfer while still
     * using two physical blocks. A file one byte shorter is incomplete. */
    for (unsigned size = 0x30ff; size <= 0x3100; ++size) {
        mc_format(raw);
        assert(mc_put(raw, CARD_GAME_FILE, save, size) && mc_save(path, raw));
        assert(ship_psyz_card_insert(0, path));
        memcpy(game.entry.local_p1_name, "LIVE", 5);
        ship_game_autoload(&game);
        assert(!strcmp(game.entry.local_p1_name, size == 0x3100 ? "PAL" : "LIVE"));
        assert(ship_game_save(&game, false) == (size == 0x3100 ? SHIP_SAVE_LOADED : SHIP_SAVE_ERROR));
        assert(ship_psyz_card_insert(0, NULL));
    }
    assert(!unlink(path));
    puts("frontend saves: retail merge, manual/automatic loads, transfer length and padding preservation pass");
}

static void frontend_cards_check(void)
{
    char directory[] = "/tmp/ship-frontend-card-XXXXXX";
    assert(mkdtemp(directory));
    const char *names[3] = {"A-OTHER-123456789012", "BESCES-02845Game", "Z-OTHER"};
    frontend_card_file(directory, names[0], 2, 0x21);
    frontend_card_file(directory, names[1], 3, 0x65);
    frontend_card_file(directory, names[2], 1, 0x43);
    ShipFrontendCards *cards = &game.host->frontend.cards;
    static uint16_t vram[1024 * 512];
    for (unsigned port = 0; port < 2; ++port) {
        cards->flags[port] = 1;
        assert(ship_psyz_card_insert(port, directory));
        ship_frontend_card_poll(cards, &game.host->frame, port, 0);
        const CardBlock *slots = cards->slots[port];
        assert(cards->flags[port] == 1 && cards->scanned[port] == 1 && cards->overflow[port] == 0);
        assert(slots[0].flag == 2 && slots[1].flag == 2 && !strcmp(slots[0].name, names[0]));
        assert(slots[2].flag == 4 && !strcmp(slots[2].name, names[1]));
        assert(slots[3].flag == 2 && slots[4].flag == 2 && slots[5].flag == 2);
        assert(!strcmp(slots[5].name, names[2]));
        assert(!memcmp(slots[0].uv, slots[1].uv, 8) && slots[0].clut_y == slots[1].clut_y);
        const uint8_t v = port ? 128 : 0;
        assert(slots[0].uv[0] == 0 && slots[0].uv[1] == v && slots[0].uv[6] == 16 && slots[0].uv[7] == (uint8_t)(v + 16));
        assert(slots[5].uv[0] == 16 && slots[5].uv[6] == 32 && slots[5].clut_y == slots[0].clut_y + 1);
        for (unsigned i = 0; i < 6; ++i) assert(slots[i].type == 1 && !strcmp(slots[i].text, "USED"));
        for (unsigned i = 6; i < 15; ++i) assert(slots[i].flag == 1 && !strcmp(slots[i].text, "EMPTY"));
        gpu_copy_vram(vram);
        const unsigned y = port ? 0x180 : 0x100, cy = port ? 0x1c0 : 0x140;
        assert(vram[cy * 1024 + 512 + 7] == 7 * 0x421);
        assert(vram[(cy + 1) * 1024 + 512 + 15] == 15 * 0x421);
        for (unsigned row = 0; row < 16; ++row) {
            assert(vram[(y + row) * 1024 + 512] == 0x2121);
            assert(vram[(y + row) * 1024 + 519] == 0x4343);
        }
        assert(ship_psyz_card_insert(port, NULL));
        ship_frontend_card_poll(cards, &game.host->frame, port, 0);
        assert(cards->flags[port] == 0 && cards->previous[port] == 2 && cards->scanned[port] == 0);
        for (unsigned i = 0; i < 15; ++i) assert(slots[i].flag == 1 && !strcmp(slots[i].text, "EMPTY"));
    }
    char path[128];
    for (unsigned i = 0; i < 3; ++i) {
        snprintf(path, sizeof path, "%s/%s", directory, names[i]);
        assert(!unlink(path));
    }
    const unsigned invalid_blocks[2] = {0, 16};
    for (unsigned i = 0; i < 2; ++i) {
        frontend_card_file(directory, "INVALID", invalid_blocks[i], 0x21);
        cards->flags[0] = 1;
        assert(ship_psyz_card_insert(0, directory));
        ship_frontend_card_poll(cards, &game.host->frame, 0, 0);
        assert(cards->overflow[0] == 1 && cards->flags[0] == 0);
        assert(cards->slots[1][0].flag == 1 && !strcmp(cards->slots[1][0].text, "EMPTY"));
        assert(ship_psyz_card_insert(0, NULL));
        ship_frontend_card_poll(cards, &game.host->frame, 0, 0);
    }
    snprintf(path, sizeof path, "%s/INVALID", directory);
    assert(!unlink(path));
    frontend_game_save_check(directory);
    assert(!rmdir(directory));

    /* Enter and leave retail Game Setup with distinct non-default card words.
     * Neither word is a volume control; both must survive the image transfer. */
    ShipFrontendRuntime *front = &game.host->frontend;
    ShipFrontendMenuPage *options = &front->pages[11];
    const int rows = ship_asset_u16(options->title + 0x42);
    int setup = 0;
    while (setup < rows && ship_asset_u16(options->items[setup].retained + 0xe0) != 12) ++setup;
    assert(setup < rows && options->items[setup].enabled);
    front->screen = 11;
    options->selected = (int16_t)setup;
    game.port_settings.values.flags &= ~LINK_SETTINGS_CATEGORIES;
    game.entry.card_word_0c = -123;
    game.entry.card_word_0e = 231;
    race_primary_racer->pressed_pad_buttons = PAD_CROSS;
    ship_game_frontend_input(&game);
    assert(front->screen == 12 && ship_asset_u16(front->card + 0x0c) == (uint16_t)-123 &&
           ship_asset_u16(front->card + 0x0e) == 231);
    game.entry.card_word_0c = game.entry.card_word_0e = 0;
    front->pages[12].selected = 7;
    ship_game_frontend_input(&game);
    assert(front->screen == 11 && game.entry.card_word_0c == -123 && game.entry.card_word_0e == 231);
    race_primary_racer->pressed_pad_buttons = 0;
    puts("frontend cards: both ports, own/foreign blocks, icon VRAM, removal and invalid layouts pass");
}
