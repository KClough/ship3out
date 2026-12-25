#ifndef SHIP_HOST_SETTINGS_H
#define SHIP_HOST_SETTINGS_H

#include "wipe/config.h"
#include "../osd.h"

bool edit_video(Config *cfg, const LinkSettings *before, const LinkSettings *edit);
LinkSettings game_settings(const Config *cfg, unsigned box_limit, OsdMode osd_mode, bool turbo, bool fast_menu,
                           bool live, bool presentation, unsigned pad_count);

#endif
