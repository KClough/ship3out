/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text_resources.h"
#include "ship_abort.h"
u32 ship_language_normalize(ShipLanguageResources *resources, u32 language)
{
    if (language >= 6 || !resources->tables[language] ||
        !resources->table_bytes[language] || resources->table_bytes[language] > UINT32_MAX)
        abort();
    u8 *p = resources->tables[language];
    u8 *end = p + resources->table_bytes[language];
    u32 count = 0;
    for (;;) {
        while (p != end && *p != ';' && *p >= 14) { ++p; ++count; }
        if (p == end) abort();
        *p = 0; ++count;
        while (p != end && (*p < 14 || *p == '#')) {
            if (*p == '#') {
                return count;
            }
            ++p;
        }
        if (p == end) abort();
    }
}
