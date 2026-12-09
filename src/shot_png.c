#include "shot_png.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "psyz/psyz/src/dbgserver/stb_image_write.h"

bool ship_shot_png(const char *path, int width, int height, int channels, const void *pixels)
{
    return stbi_write_png(path, width, height, channels, pixels, width * channels) != 0;
}
