#ifndef SHIP_LAB_EXPORT_H
#define SHIP_LAB_EXPORT_H

#include "wipe/demo.h"

bool event_export(const Demo *tape, uint32_t word, const char *note);
/* Refresh the most recent successful export. Caller supplies the same race. */
bool event_extend(const Demo *tape);
/* One-based input word, or zero if path isn't a marked race. */
uint32_t event_marker(const char *path);

#endif
