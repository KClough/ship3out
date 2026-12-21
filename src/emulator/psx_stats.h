#ifndef SHIP_PSX_STATS_H
#define SHIP_PSX_STATS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "wipe/link.h"

bool psx_stats_init(void *core, const uint8_t *ram, size_t ram_size);
void psx_stats_flip(void);
void psx_stats_read(LinkPsxStats *stats);

#endif
