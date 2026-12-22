/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text_resources.h"
#include "ship_abort.h"
#include "cyrillic.h"
#define SHIP_LANG2_MESSAGES
#include "languages/ru.h"

enum { MESSAGE_COUNT = sizeof russian_messages / sizeof *russian_messages };
_Static_assert(MESSAGE_COUNT + 1 == sizeof ((ShipLanguageResources *)0)->strings / sizeof(u8 *),
               "Language table must include every message before the end cursor");

/* The retail selector counts terminators, not semicolons. In particular the
 * alternate span stays raw and runs into following asset bytes. Use the same
 * walk for sizing and population, but never overread the supplied asset span. */
static u32 language_copy(const u8 *source, size_t source_bytes, u8 *destination,
                         size_t capacity, u8 **strings)
{
    if (!source || !source_bytes || source_bytes > UINT32_MAX) abort();
    const u8 *end = source + source_bytes;
    u32 written = 0;
    unsigned index = 1;
    if (strings) strings[0] = destination;
    do {
        if (source == end || written == UINT32_MAX) abort();
        if (destination) {
            if (written >= capacity) abort();
            destination[written] = *source;
        }
        ++source;
        ++written;
        if (source == end) abort();
        if (!*source) {
            if (written == UINT32_MAX) abort();
            if (destination) {
                if (written >= capacity) abort();
                destination[written] = 0;
            }
            ++written;
            do {
                if (++source == end) abort();
            } while (*source < 14);
            if (strings) strings[index] = destination + written;
            ++index;
        }
    } while (index <= MESSAGE_COUNT);
    return written;
}

void ship_language_select(ShipLanguageResources *resources, u32 language)
{
    if (language > SHIP_LANGUAGE_RUSSIAN) abort();
    if (!resources->buffer) {
        size_t russian_bytes = 0;
        for (unsigned i = 0; i < MESSAGE_COUNT; ++i)
            russian_bytes += ship_russian_encode(NULL, russian_messages[i]) + 1;
        if (russian_bytes > UINT32_MAX) abort();
        u32 maximum = (u32)russian_bytes;
        for (u32 i = 0; i < 5; ++i) {
            u32 count = ship_language_normalize(resources, i);
            if (count > maximum) maximum = count;
        }
        /* Retail omits this size and overruns its allocation for selector 5.
         * Preserve every returned byte, not the corruption of the next block. */
        u32 alternate = language_copy(resources->tables[5], resources->table_bytes[5],
                                      NULL, 0, NULL);
        if (alternate > maximum) maximum = alternate;
        resources->capacity = maximum;
        resources->buffer = ship_heap_alloc_rear(ship_active_heap, maximum);
        if (!resources->buffer) abort();
    }
    if (language == SHIP_LANGUAGE_RUSSIAN) {
        u8 *cursor = resources->buffer;
        for (unsigned i = 0; i < MESSAGE_COUNT; ++i) {
            resources->strings[i] = cursor;
            cursor += ship_russian_encode(cursor, russian_messages[i]) + 1;
        }
        resources->strings[MESSAGE_COUNT] = cursor;
        resources->written = (u32)(cursor - resources->buffer);
        return;
    }
    resources->written = language_copy(resources->tables[language],
        resources->table_bytes[language], resources->buffer, resources->capacity,
        resources->strings);
}
