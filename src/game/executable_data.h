/* Retail initialized data (logo, samples, language tables, fonts, ...) read
 * once from the PS-X EXE on the extracted disc into a private, mutable host
 * copy. Retail image addresses are only offsets into that copy: no guest RAM,
 * mapping or execution. */
#ifndef SHIP_GAME_EXECUTABLE_DATA_H
#define SHIP_GAME_EXECUTABLE_DATA_H
#include <stdbool.h>
#include <stdint.h>
#include "files.h"

typedef struct {
    uint8_t *image;
    uint32_t base, size;
} ShipExecutableData;

bool ship_executable_load(ShipExecutableData *data, ShipFiles *files, const char *path);
/* Host bytes at retail image address; aborts unless all `bytes` are inside. */
uint8_t *ship_executable_at(const ShipExecutableData *data, uint32_t address, uint32_t bytes);
uint32_t ship_executable_word(const ShipExecutableData *data, uint32_t address);
/* The NUL-terminated string at `address`; aborts unless it ends in the image. */
char *ship_executable_string(const ShipExecutableData *data, uint32_t address);
void ship_executable_free(ShipExecutableData *data);
#ifdef SHIP_DS
/* Retire the logo and source samples once the sound driver owns them. */
void ship_executable_release_boot(void);
void ship_executable_release_banks(void);
#endif
#endif
