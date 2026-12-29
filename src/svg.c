#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include "../libs/nanosvg/nanosvg.h"
#include "../libs/nanosvg/nanosvgrast.h"

#include "svg.h"

#define COLOUR_SPREAD   40
#define GREY_PART_SHADE 110
#define DPI             96.0f

static bool is_coloured(const u8 *pixel)
{
    s32 lowest = MIN(MIN(pixel[0], pixel[1]), pixel[2]);
    s32 highest = MAX(MAX(pixel[0], pixel[1]), pixel[2]);

    return (pixel[IMAGE_RGBA32_ALPHA] != 0) && ((highest - lowest) > COLOUR_SPREAD);
}

static u8 *rasterize(const char *path, s32 size)
{
    NSVGimage *image = nsvgParseFromFile(path, "px", DPI);
    NSVGrasterizer *rasterizer = nsvgCreateRasterizer();
    u8 *raster = NULL;

    if ((image != NULL) && (image->width > 0.0f) && (rasterizer != NULL))
        raster = (u8 *)malloc(size * size * IMAGE_RGBA32_BYTES);
    if (raster != NULL)
        nsvgRasterize(rasterizer, image, 0.0f, 0.0f, size / image->width, raster, size, size,
                      size * IMAGE_RGBA32_BYTES);
    nsvgDeleteRasterizer(rasterizer);
    nsvgDelete(image);
    return raster;
}

bool svg_load(const char *path, s32 size, Picture *picture)
{
    u8 *raster;
    u8 *pixels;
    bool hasColour = false;
    bool hasGrey = false;
    s32 i;

    raster = rasterize(path, size);
    pixels = (u8 *)malloc(size * size * IMAGE_IA16_BYTES);
    if ((raster == NULL) || (pixels == NULL))
    {
        free(raster);
        free(pixels);
        return false;
    }

    for (i = 0; i < size * size; i++)
    {
        const u8 *pixel = &raster[i * IMAGE_RGBA32_BYTES];
        bool coloured = is_coloured(pixel);

        hasColour = hasColour || coloured;
        hasGrey = hasGrey || ((pixel[IMAGE_RGBA32_ALPHA] != 0) && !coloured);
        if (hasColour && hasGrey)
            break;
    }
    picture->tinted = hasColour && hasGrey;
    for (i = 0; i < size * size; i++)
    {
        const u8 *pixel = &raster[i * IMAGE_RGBA32_BYTES];

        pixels[i * IMAGE_IA16_BYTES] = (picture->tinted && !is_coloured(pixel)) ? GREY_PART_SHADE : 255;
        pixels[(i * IMAGE_IA16_BYTES) + 1] = pixel[IMAGE_RGBA32_ALPHA];
    }
    free(raster);

    free((void *)picture->pixels);
    picture->pixels = pixels;
    picture->width = size;
    picture->height = size;
    return true;
}

bool svg_load_colour(const char *path, s32 size, Picture *picture)
{
    u8 *raster = rasterize(path, size);

    if (raster == NULL)
        return false;
    free((void *)picture->pixels);
    picture->pixels = raster;
    picture->width = size;
    picture->height = size;
    picture->tinted = false;
    return true;
}
