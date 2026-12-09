/* Whole-bank comparison against original 800d5b54: live display/font
 * settings, localized messages, profile/name inputs and retained bytes. */
#include "nfe_pages.h"
static void page_bank_cases(void)
{
    enum { BANK_BYTES = SHIP_FRONTEND_PAGES * sizeof(ShipFrontendMenuPage) };
    char tracks[8][64], vehicles[6][64], teams[8][64];
    FILE *exe = test_asset_open("files/SCES_028.45");
    assert(!fseek(exe, 0x800 + 0x801749f8 - 0x80010000, SEEK_SET) && fread(tracks, sizeof tracks, 1, exe) == 1);
    assert(!fseek(exe, 0x800 + 0x801751f8 - 0x80010000, SEEK_SET) && fread(vehicles, sizeof vehicles, 1, exe) == 1);
    assert(!fseek(exe, 0x800 + 0x80175378 - 0x80010000, SEEK_SET) && fread(teams, sizeof teams, 1, exe) == 1);
    assert(!fclose(exe));
    char strings[347][32], profile[32];
    const char *messages[347];
    ShipFrontendMenuPage *pages = malloc(BANK_BYTES);
    char classes[3][32], medals[4][32];
    assert(pages);
    static const uint32_t modes[] = {0, 1, 2, UINT32_MAX};
    for (unsigned n = 0; n < 12; ++n) {
        uint32_t mode = modes[n % 4];
        uint16_t selection = (uint16_t)(n * 17009);
        uint8_t value = (uint8_t)(n * 41);
        for (unsigned i = 0; i < BANK_BYTES; ++i) ((uint8_t *)pages)[i] = (uint8_t)(i * 13 + n * 17);
        memset(classes, 0x91 + n, 3 * 32);
        memset(medals, 0x71 + n, 4 * 32);
        snprintf(profile, sizeof profile, "PROFILE-%u", n);
        for (unsigned i = 0; i < 347; ++i) {
            snprintf(strings[i], sizeof strings[i], "MSG%03u-%u", i, n);
        }
        for (unsigned i = 0; i < 347; ++i) messages[i] = strings[i];
        const ShipFrontendPageText text = {
            .messages = messages, .tracks = tracks, .vehicles = vehicles, .teams = teams,
            .profile = profile, .display_mode = mode, .font_selection = selection, .font_value = value,
        };
        ship_frontend_pages_fill(pages, classes, medals, &text);
        assert(fwrite(pages, BANK_BYTES, 1, out) == 1);
        assert(fwrite(classes, 3 * 32, 1, out) == 1 && fwrite(medals, 4 * 32, 1, out) == 1);
    }
    free(pages);
}
