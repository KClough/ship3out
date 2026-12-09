#ifndef SHIP_WEB_ASSET_H
#define SHIP_WEB_ASSET_H

#include <stdio.h>

/* Real files when imported, demand-loaded streams when hosted. */
FILE *ship_web_asset_open(const char *path);
long ship_web_asset_size(const char *path);

#endif
