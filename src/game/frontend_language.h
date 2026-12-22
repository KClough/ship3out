#ifndef SHIP_FRONTEND_LANGUAGE_H
#define SHIP_FRONTEND_LANGUAGE_H

#include "cyrillic.h"
#include "languages/ru.h"
enum { SHIP_LANGUAGE_ROWS = 6 };

/* Retail pages have fixed English literals outside LANG2. Keep those
 * unchanged for the original five languages, including capture playback. */
#define FRONTEND_LABEL(game, original, russian) \
    ((game)->display_mode == SHIP_LANGUAGE_RUSSIAN ? \
        ship_russian_label((char[sizeof(russian)]){0}, russian) : (original))

#ifdef SHIP_PSX
/* Only the English/Russian literals used by shared screens make it into
 * the PSX image. No runtime catalogue or new language tables there. */
typedef const char *ShipFrontendNotice;
#include "languages/en.h"
#define FRONTEND_NOTICE(key) EN_##key
#define FRONTEND_TEXT(game, key) FRONTEND_LABEL(game, EN_##key, RU_##key)
#else
#include "port_text.h"
typedef ShipPortText ShipFrontendNotice;
#define FRONTEND_NOTICE(key) PORT_##key
#define FRONTEND_TEXT(game, key) ship_port_text((game)->display_mode, PORT_##key)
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

/* Saved choices are one-based rows. Retail table 5 is not a menu language. */
static inline int ship_frontend_language_selector(int row)
{
    if (row == 5) return SHIP_LANGUAGE_RUSSIAN;
    return row;
}

static inline int ship_frontend_language_row(int selector)
{
    return selector == SHIP_LANGUAGE_RUSSIAN ? SHIP_LANGUAGE_ROWS - 1 : selector;
}

#endif
