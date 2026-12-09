/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "challenge_summary.h"
#include "bios_libc.h"
#include "ship_abort.h"
#include <string.h>
extern const char challenge_format_label[], challenge_format_label_spaced[], format_name[];
extern const char challenge_podium_medal_labels[3][32];
/* Retail formats into a 256-byte stack buffer. */
static void format(char text[256], const char *format, const uint8_t *message)
{
    const size_t limit = 256 - (strlen(format) - 2);
    if (strnlen((const char *)message, limit) == limit)
        abort();
    ship_bios_sprintf(text, format, (const char *)message);
}
static void label(const ShipMenuText *menu, ShipExtendedTextRenderer *extended, int32_t shade, char text[256],
                  const char *pattern, int32_t id, int32_t y)
{
    format(text, pattern, menu->messages[id]);
    ship_text_extended_string(extended, (const uint8_t *)text, 28, y, 16, 0, shade);
}
static void grade(const ShipMenuText *menu, char text[256], int32_t rank, int32_t y)
{
    if (rank < 3)
        ship_bios_sprintf(text, challenge_podium_medal_labels[rank]);
    else
        format(text, format_name, menu->messages[0x112]);
    ship_text_string(menu->text, (const uint8_t *)text, 306, y, 18, menu->link_mode, menu->font_override);
}
static int32_t score_of(const Racer *player, const uint32_t scores[15])
{
    if (player->ship_index >= 15)
        abort();
    return (int32_t)(scores[player->ship_index] & 0xffff7fffu);
}
static int32_t place_rank(const ChallengeResult *result, const Racer *player)
{
    int32_t rank = 0;
    while (rank < 3 && player->place > result->place[rank])
        ++rank;
    return rank;
}
static int32_t score_rank(const ChallengeResult *result, int32_t score)
{
    int32_t rank = 0;
    while (rank < 3 && score < result->score[rank])
        ++rank;
    return rank;
}
static int32_t time_rank(const ChallengeResult *result)
{
    int32_t rank = 0;
    while (rank < 3 && result->result >= result->time[rank])
        ++rank;
    return rank;
}
static int32_t worst(int32_t a, int32_t b)
{
    return a > b ? a : b;
}
void ship_challenge_report(const ShipMenuText *menu, ShipExtendedTextRenderer *extended, int32_t shade,
                           const ChallengeResult *result, const Racer *player, const uint32_t scores[15],
                           const ShipResultNotes *notes)
{
    char text[256];
    /* 80116fe8(2) returns 30; the "RESULT:" banner is formatted but never drawn. */
    int32_t y = 30 + 18;
    int32_t score;
    switch (result->kind) {
    case 0:
        label(menu, extended, shade, text, challenge_format_label, 0x110, y);
        ship_text_signed(menu->text, player->place, 306, y, 18, 2, menu->link_mode);
        y += 18;
        label(menu, extended, shade, text, challenge_format_label, 0x111, y);
        grade(menu, text, place_rank(result, player), y);
        y += 18;
        break;
    case 1:
        label(menu, extended, shade, text, challenge_format_label_spaced, 10, y);
        ship_text_signed(menu->text, score_of(player, scores), 306, y, 18, 2, menu->link_mode);
        y += 18;
        label(menu, extended, shade, text, challenge_format_label, 0x111, y);
        grade(menu, text, score_rank(result, score_of(player, scores)), y);
        y += 18;
        break;
    case 2:
        label(menu, extended, shade, text, challenge_format_label, 0x117, y);
        ship_text_race_time(menu->text, result->result, 306, y, 18, 18, menu->link_mode);
        y += 18;
        label(menu, extended, shade, text, challenge_format_label, 0x111, y);
        grade(menu, text, time_rank(result), y);
        y += 18;
        break;
    case 3:
        label(menu, extended, shade, text, challenge_format_label_spaced, 0x110, y);
        ship_text_signed(menu->text, player->place, 306, y, 18, 2, menu->link_mode);
        y += 18;
        label(menu, extended, shade, text, challenge_format_label_spaced, 10, y);
        score = score_of(player, scores);
        ship_text_signed(menu->text, score, 306, y, 18, 2, menu->link_mode);
        y += 18;
        label(menu, extended, shade, text, challenge_format_label, 0x117, y);
        ship_text_race_time(menu->text, result->result, 306, y, 18, 18, menu->link_mode);
        y += 18;
        label(menu, extended, shade, text, challenge_format_label, 0x111, y);
        grade(menu, text, worst(worst(place_rank(result, player), score_rank(result, score)), time_rank(result)), y);
        y += 18;
        break;
    }
    if (!notes->shown)
        return;
    y += 72;
    const uint8_t *const slots[4] = {notes->first, notes->second, notes->third, notes->fourth};
    for (unsigned i = 0; i < 4; ++i, y += 18)
        if (slots[i])
            ship_text_extended_string(extended, slots[i], menu->columns[0], y, 16, 0, shade);
}
