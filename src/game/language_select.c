/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text_resources.h"
#include "ship_abort.h"
#include "language_catalog.h"
#include <string.h>

enum { MESSAGE_COUNT = 346, RETAIL_TABLES = 6 };
static const char *const translations[SHIP_LANGUAGE_LIMIT - RETAIL_TABLES][MESSAGE_COUNT] = {
#include "language_messages.inc"
};
_Static_assert(MESSAGE_COUNT + 1 == sizeof ((ShipLanguageResources *)0)->strings / sizeof(u8 *),
               "Language table must include every message before the end cursor");

/* The retail selector counts terminators, not semicolons. In particular the
 * alternate span stays raw and runs into following asset bytes. Use the same
 * walk for sizing and population, but never overread the supplied asset span. */
static u32 language_copy(const ShipLanguageResources *resources, unsigned selector,
                         u8 *destination, size_t capacity, u8 **strings)
{
    const char *const *messages = NULL;
    if (selector >= RETAIL_TABLES) {
        messages = translations[selector - RETAIL_TABLES];
        selector = SHIP_LANGUAGE_EN;
    }
    const u8 *source = resources->tables[selector];
    size_t source_bytes = resources->table_bytes[selector];
    if (!source || !source_bytes || source_bytes > UINT32_MAX) abort();
    const u8 *end = source + source_bytes;
    u32 written = 0;
    for (unsigned i = 0; i < MESSAGE_COUNT; ++i) {
        const u8 *start = source;
        do {
            if (++source == end) abort();
        } while (*source);
        size_t length = source - start + 1;
        if (messages && messages[i]) {
            start = (const u8 *)messages[i];
            length = strlen(messages[i]) + 1;
        }
        if (length > UINT32_MAX - written) abort();
        if (destination) {
            if (written + length > capacity) abort();
            strings[i] = destination + written;
            memcpy(strings[i], start, length);
        }
        written += length;
        do {
            if (++source == end) abort();
        } while (*source < 14);
    }
    if (strings) strings[MESSAGE_COUNT] = destination + written;
    return written;
}

void ship_language_select(ShipLanguageResources *resources, u32 language)
{
    if (language >= SHIP_LANGUAGE_LIMIT) abort();
    if (!resources->buffer) {
        u32 maximum = 0;
        for (u32 i = 0; i < 5; ++i) {
            u32 count = ship_language_normalize(resources, i);
            if (count > maximum) maximum = count;
        }
        /* Retail omits this size and overruns its allocation for selector 5.
         * Preserve every returned byte, not the corruption of the next block. */
        for (u32 i = 5; i < SHIP_LANGUAGE_LIMIT; ++i) {
            u32 count = language_copy(resources, i, NULL, 0, NULL);
            if (count > maximum) maximum = count;
        }
        resources->capacity = maximum;
        resources->buffer = ship_heap_alloc_rear(ship_active_heap, maximum);
        if (!resources->buffer) abort();
    }
    resources->written = language_copy(resources, language, resources->buffer,
                                        resources->capacity, resources->strings);
}
