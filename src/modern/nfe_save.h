/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_NFE_SAVE_H
#define SHIP_MODERN_NFE_SAVE_H
#include "quad_texture.h"
#include <stdbool.h>
#include <stdint.h>
/* 800bf9b0 / 800c00e4. Caller supplies room for the complete terminated name/path. */
void ship_frontend_save_name(int32_t speed, uint32_t track, uint32_t team, char *name);
void ship_frontend_save_path(const char *name, char *path, int32_t port);
/* 800bfd50 / 800bff34. Header title must fit before +0x60; palette and icon
 * readbacks must fit in [0x60,0x80) and [0x80,0x100), respectively. */
void ship_frontend_save_header(uint8_t record[256], const char *name,
                               const QuadTextureResource *icon, bool block);

typedef enum {
    SHIP_SAVE_NONE, SHIP_SAVE_LOADED, SHIP_SAVE_WRITTEN, SHIP_SAVE_MISSING, SHIP_SAVE_ERROR
} ShipSaveStatus;
#endif
