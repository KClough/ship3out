/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text_resources.h"
#include "ship_abort.h"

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
    } while (index < 347);
    return written;
}

void ship_language_select(ShipLanguageResources *resources, u32 language)
{
    if (language >= 6) abort();
    if (!resources->buffer) {
        u32 maximum = 0;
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
    resources->written = language_copy(resources->tables[language],
        resources->table_bytes[language], resources->buffer, resources->capacity,
        resources->strings);
}
