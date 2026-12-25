#ifndef SHIP_FRONTEND_LANGUAGE_H
#define SHIP_FRONTEND_LANGUAGE_H

#include "cyrillic.h"
#include "language_catalog.h"
#include "port_text.h"

/* Fixed labels outside LANG2 keep their retail fallback, which may be a
 * format string, a placement suffix, or another context-dependent value. */
static inline const char *ship_frontend_label(unsigned selector, ShipPortText key, const char *original)
{
    const char *label = ship_port_text(selector, key);
    return label ? label : original;
}

#define FRONTEND_LABEL(game, original, key) ship_frontend_label((game)->display_mode, PORT_##key, original)
#define FRONTEND_TEXT(game, key) ship_port_text((game)->display_mode, PORT_##key)

#ifdef SHIP_PSX
#include "languages/en.h"
typedef const char *ShipFrontendNotice;
#define FRONTEND_NOTICE(key) EN_##key
#else
typedef ShipPortText ShipFrontendNotice;
#define FRONTEND_NOTICE(key) PORT_##key
#endif

static inline const char *ship_frontend_notice(unsigned selector, ShipFrontendNotice notice)
{
#ifdef SHIP_PSX
    (void)selector;
    return notice;
#else
    return ship_port_text(selector, notice);
#endif
}

/* Saved choices are one-based rows. Selector 5 is the hidden retail alternate. */
enum { SHIP_RETAIL_LANGUAGE_ROWS = 5 };

static inline int ship_frontend_language_selector(int row)
{
    return row + (row >= SHIP_RETAIL_LANGUAGE_ROWS);
}

static inline int ship_frontend_language_row(int selector)
{
    if (selector == SHIP_RETAIL_LANGUAGE_ROWS) return SHIP_LANGUAGE_EN;
    return selector - (selector > SHIP_RETAIL_LANGUAGE_ROWS);
}

#endif
