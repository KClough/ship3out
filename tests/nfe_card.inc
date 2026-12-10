static void glyph_work_cases(void)
{
    for (unsigned n = 0; n < 256; ++n) {
        uint8_t text[3] = {(uint8_t)n, 0, 0xa5};
        ship_text_map_symbols(text);
        assert(text[1] == 0 && text[2] == 0xa5);
        assert(fwrite(text, sizeof text, 1, out) == 1);
    }
}

static void card_import_cases(void)
{
    uint8_t settings[ROSTER_WIRE_BYTES], card[0x118];
    for (unsigned n = 0; n < 64; ++n) {
        for (unsigned i = 0; i < sizeof settings; ++i) settings[i] = (uint8_t)(i * 173 + n);
        memset(card, 0xa5, 0x118);
        memset(settings + 0x30, 'A' + (int)(n % 26), 32);
        settings[0x30 + n % 32] = 0;
        char label[42]; memset(label, 'Z' - (int)(n % 26), sizeof label);
        label[n & 32 ? 41 : 0] = 0;
        uint8_t player = (uint8_t)(n * 71), flags = (uint8_t)(n * 137);
        RosterEntry roster;
        roster_fixture_read(&roster, settings);
        uint8_t before[ROSTER_WIRE_BYTES]; memcpy(before, settings, sizeof before);
        ship_frontend_card_import(&roster, card, &player, &flags, label);
        before[0x85] = before[0x86];
        roster_capture(settings, &roster);
        assert(!memcmp(before, settings, sizeof before));
        assert(card[0x111] == roster.configured_grid_size && card[0x115] == flags && card[0x16] == player);
        assert(card[4] == before[0x27] && card[6] == before[0x29]);
        assert(!memcmp(card + 0x0c, before + 0x22, 4));
        assert(!strcmp((char *)card + 0xa0, (char *)settings + 0x30));
        assert(!strcmp((char *)card + 0xcc, label));
        assert(fwrite(settings, 0x87, 1, out) == 1 && fwrite(card, 0x118, 1, out) == 1);
    }
}

static void unlock_refresh_cases(void)
{
    PlayerProfile *profile = malloc(sizeof *profile);
    ShipFrontendMenuPage *pages = malloc(0x28c10);
    uint8_t flags[16];
    assert(profile && pages);
    uint8_t map[8], header[2048];
    FILE *image = test_asset_open("files/SCES_028.45");
    assert(fread(header, sizeof header, 1, image) == 1);
    assert(fseek(image, 2048 + 0x8016dd60u - ship_asset_u32(header + 0x18), SEEK_SET) == 0);
    assert(fread(map, sizeof map, 1, image) == 1 && fclose(image) == 0);
    for (unsigned n = 0; n < 157; ++n) {
        memset(profile, 0x5a, sizeof *profile); memset(pages, 0xa5, 0x28c10);
        memset(flags, 0x5a, 16);
        int32_t completed[2] = {n < 150 ? (int32_t)(n % 5) - 1 : -1,
            n < 150 ? (int32_t)((n / 5) % 5) - 1 : -1};
        for (unsigned cls = 0; cls < 2; ++cls)
            for (unsigned field = 0; field < 4; ++field) {
                bool full = completed[cls] == (int32_t)field;
                for (unsigned i = 0; i < 8; ++i) {
                    unsigned track = cls ? map[i] : i + 14;
                    for (unsigned j = 0; j < 8; ++j)
                        profile->race_awards[track][field][j] = full ||
                            (n >= 75 && (i != 7 || j != 7)) ? 255 : 0;
                }
            }
        unsigned field = n % 4, mode = n % 3;
        int32_t seed = n >= 150 ? (int32_t)(n - 150) : -1;
        if (seed < 6 && seed >= 0) profile->unlocks.rows[field].tracks[8 + seed] = 1;
        pages[4].selected = (int16_t)(0x5500 | field);
        pages[3].selected = mode == 2 ? 5 : 3;
        pages[39].selected = pages[40].selected = 2;
        ship_asset_put16((uint8_t *)pages + 0x28c0e, mode == 0 ? 1 : 2);
        uint8_t link = 2;
        int32_t result = ship_frontend_unlock_refresh(profile, flags, pages, &link);
        assert(result == (completed[0] >= 0 || completed[1] >= 0 || (seed >= 0 && seed < 6)));
        assert(flags[2] == (completed[0] == 3 || completed[1] == 3 ? 1 : 0x5a));
        for (unsigned i = 0; i < 16; ++i) if (i != 2) assert(flags[i] == 0x5a);
        word((uint32_t)result);
        assert(fwrite(flags, 16, 1, out) == 1 && fwrite(profile, sizeof *profile, 1, out) == 1);
        assert(fwrite(pages, 0x28c10, 1, out) == 1);
    }
    free(profile); free(pages);
}

static void card_wait_cases(void)
{
    static const uint32_t entries[3] = {0x800c0184, 0x800c0278, 0x800c0394};
    for (unsigned kind = 0; kind < 3; ++kind)
        for (unsigned n = 1; n <= 17; ++n) {
            uint32_t handles[8], banks[2][4];
            unsigned mask = n <= 15 ? n : n == 16 ? 5 : 15, bank = kind == 2;
            for (unsigned i = 0; i < 8; ++i) {
                uint32_t desc = 0xf1000a00u + i;
                handles[i] = (uint32_t)OpenEvent(desc, 0x20, 0x2000, NULL);
                assert(handles[i] != UINT32_MAX && EnableEvent(handles[i]));
                if (i / 4 != bank || (mask & (1u << (i % 4)))) DeliverEvent(desc, 0x20);
                banks[i / 4][i % 4] = handles[i];
            }
            if (n > 15) banks[bank][2] = banks[bank][0];
            (void)entries;
            int32_t result = kind == 1 ? ship_frontend_card_load_wait(banks[bank]) :
                ship_frontend_card_wait(banks[bank]);
            unsigned first = 0;
            while (!(mask & (1u << first))) ++first;
            assert(result == (int32_t)first);
            word((uint32_t)result);
            for (unsigned i = 0; i < 8; ++i) {
                uint32_t remaining = (uint32_t)TestEvent(handles[i]);
                assert(CloseEvent(handles[i]));
                bool pending = i / 4 != bank || (mask & (1u << (i % 4)));
                assert(remaining == (pending && i != bank * 4 + first));
                word(remaining);
            }
        }
}

