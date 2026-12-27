#ifndef SHIP_PSX_LANGUAGE_H
#define SHIP_PSX_LANGUAGE_H

/* disc.py removes this whole-sector span from STARTUP.BIN. Retail pointers
 * to the models, logo and samples after it keep their original values. */
enum { PSX_LANGUAGE_BEGIN = 0x80048004, PSX_LANGUAGE_BYTES = 0xa000 };

#endif
