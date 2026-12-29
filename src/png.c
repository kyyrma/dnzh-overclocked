#include <stddef.h>
#include <stdio.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "../libs/stb/stb_image_write.h"

#include "png.h"

typedef struct {
    FILE *file;
    bool failed;
} Output;

static void write_bytes(void *context, void *bytes, int count)
{
    Output *output = context;

    if (fwrite(bytes, 1, (size_t)count, output->file) != (size_t)count)
        output->failed = true;
}

static bool write_png(const char *path, s32 width, s32 height, const u8 *pixels, s32 channels, bool bottomUp,
                      bool exclusive)
{
    ptrdiff_t stride = (ptrdiff_t)width * channels;
    Output output = { NULL, false };

    if ((width <= 0) || (height <= 0))
        return false;
    output.file = fopen(path, exclusive ? "wbx" : "wb");
    if (output.file == NULL)
        return false;

    if (bottomUp)
    {
        pixels += stride * (height - 1);
        stride = -stride;
    }
    if (stbi_write_png_to_func(write_bytes, &output, width, height, channels, pixels, (int)stride) == 0)
        output.failed = true;
    if (fclose(output.file) != 0)
        output.failed = true;
    if (exclusive && output.failed)
        remove(path);
    return !output.failed;
}

bool png_write(const char *path, s32 width, s32 height, const u8 *pixels, s32 channels, bool bottomUp)
{
    return write_png(path, width, height, pixels, channels, bottomUp, false);
}

bool png_write_new(const char *path, s32 width, s32 height, const u8 *pixels, s32 channels, bool bottomUp)
{
    return write_png(path, width, height, pixels, channels, bottomUp, true);
}
