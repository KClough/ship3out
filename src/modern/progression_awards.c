/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression_awards.h"
#include "progression.h"
#include "bios_libc.h"
#include <stddef.h>
#include "ship_abort.h"
#include <string.h>

extern const char format_double[8];

/* These retail aliases share the profile's actual byte owner, including
 * the four note starts inside the best-record backing. */
enum {
    RACE_AWARDS = 0x1b80, SPECIAL_MATRIX = 0x1b90, REWARD_MATRIX = 0x1b98,
    TRACKS = 0x1e42, CRAFTS = 0x1e58, SPECIAL_TRACKS = 0x1e92,
    COMPLETED = 0x1eb8, CHALLENGE = 0x1ee0, FLAGS = 0x1f21,
    CLASS_COMPLETE = 0x1f3b, CHAMPIONSHIP = 0x1f68, GOLD = 0x2168,
    NOTE_ZERO = 0x22b0, NOTE_ONE = 0x22d0, NOTE_TWO = 0x22f0, NOTE_THREE = 0x2310
};
static uint8_t *profile_byte(const ShipProgressionAwards *ctx, int32_t offset)
{
    if (!ctx->profile || offset < 0 || (size_t)offset >= sizeof *ctx->profile)
        abort();
    return (uint8_t *)ctx->profile + offset;
}
static const char *message(const ShipProgressionAwards *ctx, unsigned index, size_t capacity, size_t *length)
{
    if (!ctx->messages || !ctx->messages[index])
        abort();
    const char *text = (const char *)ctx->messages[index];
    /* Only reached messages are required. Each is a backed C string; its
     * terminator must also fit the remaining real destination owner. */
    *length = strlen(text);
    if (*length >= capacity)
        abort();
    return text;
}
static void note_copy(const ShipProgressionAwards *ctx, int32_t offset, unsigned index)
{
    char *destination = (char *)profile_byte(ctx, offset);
    size_t length;
    const char *text = message(ctx, index, sizeof *ctx->profile - (size_t)offset, &length);
    memcpy(destination, text, length + 1);
}
void ship_progression_awards(const ShipProgressionAwards *ctx)
{
    if (!ctx)
        abort();
    if (ctx->mode == 8) {
        for (uint8_t cls = 0; cls < 2; ++cls) {
            for (uint8_t field = 0; field < 4; ++field)
                for (uint8_t i = 0; i < 7; ++i)
                    if (*profile_byte(ctx, CHALLENGE + i + field * 8 + cls * 32) != 0)
                        *profile_byte(ctx, FLAGS + i + field * 9 + 1 + cls * 36) = 1;
            if (*profile_byte(ctx, CHALLENGE + cls * 32 + 7) != 0 &&
                *profile_byte(ctx, CHALLENGE + cls * 32 + 15) != 0 &&
                *profile_byte(ctx, CHALLENGE + cls * 32 + 23) != 0) {
                if (*profile_byte(ctx, CLASS_COMPLETE + cls * 36) == 0) {
                    if (!ctx->notes)
                        abort();
                    ctx->notes->shown = 1;
                    if (ctx->notes->first) {
                        note_copy(ctx, NOTE_THREE, 0x560 / 4);
                        note_copy(ctx, NOTE_ZERO, 0x54c / 4);
                        ctx->notes->third = profile_byte(ctx, NOTE_THREE);
                        ctx->notes->fourth = profile_byte(ctx, NOTE_ZERO);
                    } else {
                        note_copy(ctx, NOTE_ONE, 0x560 / 4);
                        note_copy(ctx, NOTE_TWO, 0x54c / 4);
                        ctx->notes->first = profile_byte(ctx, NOTE_ONE);
                        ctx->notes->second = profile_byte(ctx, NOTE_TWO);
                    }
                }
                *profile_byte(ctx, CLASS_COMPLETE + cls * 36) = 1;
            }
        }
        return;
    }
    if (ctx->mode == 6) {
        for (uint8_t field = 0; field < 3; ++field) {
            for (uint8_t cls = 0; cls < 2; ++cls) {
                int32_t found = 0;
                if (!ctx->class_ranges || ctx->class_ranges[field * 3 + 1] == 255)
                    abort();
                for (uint8_t i = ctx->class_ranges[field * 3]; i <= ctx->class_ranges[field * 3 + 1]; ++i) {
                    for (uint8_t j = 0; j < 8; ++j) {
                        if (*profile_byte(ctx, CHAMPIONSHIP + j + field * 8 + i * 32 + cls * 256) == 3) {
                            ++found;
                            break;
                        }
                    }
                }
                if (found == ctx->class_ranges[field * 3 + 2])
                    *profile_byte(ctx, GOLD + (field + 1) * 9 + cls * 36) = 1;
            }
        }
        return;
    }
    if (ctx->mode == 1)
        return;
    for (uint8_t cls = 0; cls < 2; ++cls) {
        for (uint8_t field = 0; field < 4; ++field) {
            int16_t count = 0, total = 0;
            for (uint8_t i = 0; i < 8; ++i) {
                const int32_t track = ship_challenge_track(i, cls);
                if (*profile_byte(ctx, TRACKS + track + field * 40) == 1) {
                    ++total;
                    for (uint8_t j = 0; j < 8; ++j) {
                        if (*profile_byte(ctx, RACE_AWARDS + ship_challenge_track_order(j) + field * 8 + track * 32) == 3) {
                            ++count;
                            break;
                        }
                    }
                }
            }
            if (count == total && count < 8)
                *profile_byte(ctx, TRACKS + ship_challenge_track(count, cls) + field * 40) = 1;
        }
    }
    for (uint8_t cls = 0; cls < 2; ++cls) {
        for (uint8_t field = 0; field < 4; ++field) {
            int16_t count = 0, total = 0;
            for (uint8_t j = 0; j < 8; ++j) {
                if (*profile_byte(ctx, CRAFTS + j + cls * 8 + field * 40) == 1) {
                    ++total;
                    const int32_t craft = ship_challenge_track_order(j);
                    for (uint8_t i = 0; i < 8; ++i) {
                        if (*profile_byte(ctx, RACE_AWARDS + craft + field * 8 + ship_challenge_track(i, cls) * 32) == 3) {
                            ++count;
                            break;
                        }
                    }
                }
            }
            if (count == total && count < 8)
                *profile_byte(ctx, CRAFTS + count + cls * 8 + field * 40) = 1;
        }
    }
    for (uint8_t cls = 0; cls < 2; ++cls) {
        if (*profile_byte(ctx, COMPLETED + cls) == 0) {
            int16_t count = 0;
            for (uint8_t i = 0; i < 8; ++i) {
                const int32_t track = ship_challenge_track(i, cls);
                if (*profile_byte(ctx, SPECIAL_TRACKS + track) == 1) {
                    for (uint8_t j = 0; j < 8; ++j) {
                        if (*profile_byte(ctx, 0x1ea8 + j + cls * 8) == 1 &&
                            *profile_byte(ctx, SPECIAL_MATRIX + ship_challenge_track_order(j) + track * 32) == 3) {
                            ++count;
                            break;
                        }
                    }
                }
            }
            if (count == 8) {
                uint8_t *cell = profile_byte(ctx, COMPLETED + cls);
                if (*cell == 0) {
                    if (!ctx->notes)
                        abort();
                    ctx->notes->shown = 1;
                    note_copy(ctx, NOTE_ONE, 0x544 / 4);
                    ctx->notes->first = profile_byte(ctx, NOTE_ONE);
                }
                *cell = 1;
            }
        }
    }
    int32_t notify = 0;
    for (uint8_t cls = 0; cls < 2; ++cls) {
        int32_t completed = -1;
        for (uint8_t field = 0; field < 4; ++field) {
            int16_t count = 0;
            for (uint8_t i = 0; i < 8; ++i) {
                const int32_t base = RACE_AWARDS + field * 8 + ship_challenge_track(i, cls) * 32;
                for (uint8_t j = 0; j < 8; ++j)
                    if (*profile_byte(ctx, base + j) != 0)
                        ++count;
            }
            if (count == 64)
                completed = field;
        }
        for (uint8_t field = 0; field < 4; ++field) {
            if (completed > -1 && *profile_byte(ctx, TRACKS + ship_challenge_track(1 - cls, 2) + field * 40) == 0)
                notify = 1;
            if (completed > 0 && *profile_byte(ctx, TRACKS + ship_challenge_track(3 - cls, 2) + field * 40) == 0)
                notify = 1;
            if (completed >= 2 && *profile_byte(ctx, TRACKS + ship_challenge_track(5 - cls, 2) + field * 40) == 0)
                notify = 1;
        }
    }
    if (notify) {
        if (!ctx->notes)
            abort();
        ctx->notes->shown = 1;
        const size_t capacity = sizeof *ctx->profile - NOTE_ONE;
        size_t first_length, second_length;
        const char *first = message(ctx, 0x378 / 4, capacity, &first_length);
        const char *second = message(ctx, 0x54c / 4, capacity, &second_length);
        /* The real 8016d238 format is "%s %s" (cheat_activation_messages.c).
         * Validate its exact direct-output size before the BIOS formatter. */
        if (first_length + second_length + 2 > capacity)
            abort();
        ship_bios_sprintf((char *)profile_byte(ctx, NOTE_ONE), format_double, first, second);
        ctx->notes->first = profile_byte(ctx, NOTE_ONE);
    }
    for (uint8_t cls = 0; cls < 2; ++cls) {
        if (*profile_byte(ctx, COMPLETED + cls) == 1) {
            int16_t count = 0;
            for (uint8_t i = 0; i < 8; ++i) {
                const int32_t base = REWARD_MATRIX + ship_challenge_track(i, cls) * 32;
                for (uint8_t j = 0; j < 8; ++j) {
                    if (*profile_byte(ctx, base + j) == 3) {
                        ++count;
                        break;
                    }
                }
            }
            if (count == 8) {
                if (!ctx->entry)
                    abort();
                if (ctx->entry->medal_index == 3) {
                    if (!ctx->special_reward)
                        abort();
                    if (*ctx->special_reward == 0) {
                        if (!ctx->class_rewards)
                            abort();
                        if (ctx->class_rewards[cls] == 0)
                            *ctx->special_reward = 1;
                    }
                }
            }
        }
    }
}

void ship_race_awards(const ShipRaceAwards *ctx, int32_t index)
{
    if (index < 0 || index >= 15)
        abort();
    const ShipProgressionAwards *awards = ctx->progression;
    uint32_t track = (uint32_t)ctx->setup->track_id - 1;
    const int8_t speed = (int8_t)ctx->setup->speed_class;
    const uint8_t craft = ctx->ships[index].cls;
    ShipResultNotes *notes = awards->notes;
    notes->shown = 0;
    notes->first = NULL;
    notes->second = NULL;
    notes->third = NULL;
    notes->fourth = NULL;
    if (ctx->split != 0 || awards->mode == 6)
        return;

    if (awards->mode == 8) {
        const ChallengeResult *challenge = ctx->challenge;
        const uint8_t kind = challenge->kind;
        track = challenge->slot;
        int32_t grade = 0;
        if (kind == 1) {
            const int32_t score = (int32_t)(ctx->scores[index] & 0xffff7fffu);
            for (unsigned i = 0; i < 3; ++i)
                if (score >= challenge->score[i]) {
                    grade = 3 - (int32_t)i;
                    break;
                }
        } else if (kind == 2) {
            const int32_t time = challenge->result;
            for (unsigned i = 0; i < 3; ++i)
                if (time < challenge->time[i]) {
                    grade = 3 - (int32_t)i;
                    break;
                }
        } else if (kind == 3) {
            int32_t grades[3] = {3, 3, 3};
            for (unsigned i = 0; i < 3; ++i)
                if ((uint32_t)ctx->racers[index].place <= challenge->place[i]) {
                    grades[0] = (int32_t)i;
                    break;
                }
            const int32_t selected = ctx->selected->ship_index;
            if (selected < 0 || selected >= 15)
                abort();
            const int32_t score = (int32_t)(ctx->scores[selected] & 0xffff7fffu);
            for (unsigned i = 0; i < 3; ++i)
                if (score >= challenge->score[i]) {
                    grades[1] = (int32_t)i;
                    break;
                }
            for (unsigned i = 0; i < 3; ++i)
                if ((uint32_t)challenge->result < challenge->time[i]) {
                    grades[2] = (int32_t)i;
                    break;
                }
            int32_t worst = grades[0];
            if (grades[1] > worst)
                worst = grades[1];
            if (grades[2] > worst)
                worst = grades[2];
            grade = 3 - worst;
        } else if ((uint32_t)(ctx->racers[index].place - 1) < 3u) {
            grade = 4 - ctx->racers[index].place;
        }
        if (grade == 0)
            return;
        uint8_t *cell = profile_byte(awards, CHALLENGE +
            ctx->setup->track_group * 32 + kind * 8 + (int32_t)track);
        const int improved = *cell < grade;
        if (improved)
            *cell = (uint8_t)grade;
        if (kind != 1 && kind != 2 && kind != 3 && !improved)
            return;
        if (track == 7) {
            if (kind > 3)
                abort();
            extern const char challenge_message_show_rewards[];
            ship_bios_printf(stdout, challenge_message_show_rewards);
            notes->shown = 1;
            note_copy(awards, NOTE_ONE, kind == 0 ? 0x155 : kind == 2 ? 0x156 : kind == 1 ? 0x157 : 0x158);
            note_copy(awards, NOTE_TWO, 0x154);
            notes->first = profile_byte(awards, NOTE_ONE);
            notes->second = profile_byte(awards, NOTE_TWO);
        }
        ship_progression_awards(awards);
    } else if (awards->mode != 1) {
        const uint8_t place = ctx->racers[index].place;
        if ((uint32_t)(place - 1) < 3u) {
            uint8_t *cell = profile_byte(awards, RACE_AWARDS +
                (int32_t)track * 32 + speed * 8 + craft);
            const uint8_t grade = 4 - place;
            if (*cell < grade) {
                *cell = grade;
                awards->entry->medal_index = grade;
            }
        }
        if (awards->entry->medal_index != 0)
            ship_progression_awards(awards);
    }
}
