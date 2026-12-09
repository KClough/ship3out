/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_TRACK_PATH_H
#define SHIP_MODERN_TRACK_PATH_H
#include <stdint.h>
/* 80111cb8. One-based index into numbers; out backs the complete path. */
void ship_track_path(char *out,uint8_t index,const char *extension,
    uint8_t classic,int32_t split,const uint8_t *numbers);
#endif
