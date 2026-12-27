#ifndef SHIP_LANGUAGE_CATALOG_H
#define SHIP_LANGUAGE_CATALOG_H

enum { SHIP_SCRIPT_LATIN, SHIP_SCRIPT_CYRILLIC, SHIP_SCRIPT_COUNT };
enum {
#define SHIP_LANGUAGE(tag, file, id, script, name) SHIP_LANGUAGE_##tag = id,
#include "languages/catalog.inc"
#undef SHIP_LANGUAGE
    SHIP_LANGUAGE_LIMIT,
    SHIP_LANGUAGE_ROWS = SHIP_LANGUAGE_LIMIT - 1 /* hidden retail selector 5 */
};

static inline unsigned ship_language_script(unsigned selector)
{
    switch (selector) {
#define SHIP_LANGUAGE(tag, file, id, script, name) case id: return SHIP_SCRIPT_##script;
#include "languages/catalog.inc"
#undef SHIP_LANGUAGE
    default: return SHIP_SCRIPT_LATIN;
    }
}
#endif
