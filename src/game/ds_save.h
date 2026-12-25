#ifndef SHIP_GAME_DS_SAVE_H
#define SHIP_GAME_DS_SAVE_H

#include <stdbool.h>
#include <stddef.h>

/* The ARM9 storage code uses the SDK ABI, not the game's PSY-Z headers.
 * The payload is the settings immediately followed by the player profile. */
enum DsSaveLoad { DS_SAVE_FAILED, DS_SAVE_EMPTY, DS_SAVE_LOADED };
enum DsSaveLoad ds_save_load(void *payload, size_t bytes);
bool ds_save_store(const void *settings, size_t settings_size,
                   const void *profile, size_t profile_size, bool manual);
bool ds_save_exists(void);
const char *ds_save_status(void);

#endif
