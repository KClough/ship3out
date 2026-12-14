#include "shot_png.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "psyz/psyz/src/dbgserver/stb_image_write.h"

bool ship_shot_png(const char *path, int width, int height, int channels, const void *pixels)
{
    /* stb's file writer ignores short writes and errors flushing on close. */
    int length;
    unsigned char *png = stbi_write_png_to_mem(pixels, width * channels, width, height, channels, &length);
    if (!png) return false;
    FILE *file = fopen(path, "wb");
    bool ok = file && fwrite(png, 1, (size_t)length, file) == (size_t)length;
    STBIW_FREE(png);
    if (file && fclose(file) != 0) ok = false;
    return ok;
}
