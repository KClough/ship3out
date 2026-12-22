/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SETTINGS_GAME_H
#define SHIP_GAME_SETTINGS_GAME_H

#include "game_main.h"

typedef enum {
    SHIP_GAME_OPTION_VIEW,
    SHIP_GAME_OPTION_OPPONENTS,
    SHIP_GAME_OPTION_WEAPONS,
    SHIP_GAME_OPTION_CHECKPOINTS,
    SHIP_GAME_OPTION_FLIP_TRACKS,
    SHIP_GAME_OPTION_COUNT,
} ShipGameOption;

#ifndef SHIP_PSX
const char *ship_settings_game_label(ShipGameOption, unsigned language);
#endif
const char *ship_settings_game_value(const ShipGame *, ShipGameOption);
/* Rule changes must be made before loading the race. */
bool ship_settings_game_available(const ShipGame *, ShipGameOption, bool paused);
bool ship_settings_game_step(ShipGame *, ShipGameOption, int direction);

typedef enum {
    SHIP_CONTROL_OPTION_ACCELERATE,
    SHIP_CONTROL_OPTION_FIRE,
    SHIP_CONTROL_OPTION_VIEW,
    SHIP_CONTROL_OPTION_DROP,
    SHIP_CONTROL_OPTION_BRAKE_LEFT,
    SHIP_CONTROL_OPTION_BRAKE_RIGHT,
    SHIP_CONTROL_OPTION_HYPERTHRUST,
    SHIP_CONTROL_OPTION_REAR_VIEW,
    SHIP_CONTROL_OPTION_COUNT,
} ShipControlOption;

#ifndef SHIP_PSX
/* Native pads expose digital buttons only: no NeGcon calibration or actuator
 * negotiation. These rows edit the race map, not physical menu navigation. */
const char *ship_settings_control_label(ShipControlOption, unsigned language);
const char *ship_settings_control_value(const ShipGame *, unsigned player, ShipControlOption, unsigned language);
bool ship_settings_control_step(ShipGame *, unsigned player, ShipControlOption, int direction);
void ship_settings_control_reset(ShipGame *, unsigned player);
#endif

const char *ship_settings_name_value(const ShipGame *, unsigned player);
bool ship_settings_name_step(char name[9], unsigned column, int direction);
void ship_settings_name_set(ShipGame *, unsigned player, const char name[9]);

/* The options the window keeps (LinkOriginal): all of them, or the present
 * ones applied over the game's. */
void ship_settings_original_read(const ShipGame *, LinkOriginal *);
void ship_settings_original_apply(ShipGame *, const LinkOriginal *);

#endif
