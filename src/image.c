#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/9410.h"
#include "static/tileinfo.h"
#include "static/F6D70.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "imagefile.h"
#include "svg.h"
#include "image.h"

#define TILE_PICTURES_MAX 32

typedef struct {
    s16 tile;
    Picture picture;
} TilePicture;

typedef struct {
    s16 tile;
    const char *path;
    SvgCache svg;
} Crosshair;

static u32 sPictureFrame = 1;
static TilePicture sTilePictures[TILE_PICTURES_MAX];
static s32 sTilePictureCount;
static Crosshair sCrosshairs[] = {
    { TILE_CROSSHAIR_DOT, "data/crosshairs/crosshair_a_dot.svg" },
    { TILE_CROSSHAIR_TICKS, "data/crosshairs/crosshair_b_ticks.svg" },
    { TILE_CROSSHAIR_CORNER, "data/crosshairs/crosshair_c_corner.svg" },
    { TILE_CROSSHAIR_BRACKETS, "data/crosshairs/crosshair_d_brackets.svg" },
    { TILE_CROSSHAIR_THREE_DOTS, "data/crosshairs/crosshair_e_three_dots.svg" },
    { TILE_CROSSHAIR_DIAGONALS, "data/crosshairs/crosshair_f_diagonals.svg" },
    { TILE_CROSSHAIR_TRIANGLES, "data/crosshairs/crosshair_g_triangles.svg" },
    { TILE_CROSSHAIR_RING, "data/crosshairs/crosshair_h_ring.svg" },
    { TILE_CROSSHAIR_CROSS, "data/crosshairs/crosshair_i_cross.svg" },
};

static void draw_picture(const Picture *picture, s32 format, s32 size, bool tinted, f32 left, f32 top, f32 right,
                         f32 bottom)
{
    image_load_texture(picture->pixels, picture->width, format, size);
    if (tinted)
    {
        gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEIA_PRIM, G_CC_PASS2);
    }
    else
    {
        gDPSetCombineMode(gpDisplayList++, G_CC_PRIM_TEXEL_ALPHA, G_CC_PASS2);
    }
    image_draw_rect(picture->width, picture->height, left, top, right, bottom, 0, 0, picture->width, picture->height);
}

static const Picture *get_svg(SvgCache *cache, const char *path, s32 size, bool colour)
{
    Picture *picture;
    s32 kept, oldest = 0;

    if ((size <= 0) || cache->missing)
        return NULL;
    for (kept = 0; kept < IMAGE_SVG_SIZES; kept++)
    {
        if (cache->sizes[kept].width == size)
        {
            cache->lastUsed[kept] = sPictureFrame;
            return &cache->sizes[kept];
        }
        if (sPictureFrame - cache->lastUsed[kept] > sPictureFrame - cache->lastUsed[oldest])
            oldest = kept;
    }

    /* Both the menu and the pending display list can still point at an earlier request this frame. */
    if (cache->lastUsed[oldest] == sPictureFrame)
        return NULL;
    if (!(colour ? gfx_picture_fits(size, size) : gfx_prepare_texture(size, size)))
        return NULL;
    picture = &cache->sizes[oldest];
    cache->lastUsed[oldest] = sPictureFrame;
    cache->missing = !(colour ? svg_load_colour(path, size, picture) : svg_load(path, size, picture));
    if (cache->missing)
        return NULL;
    image_forget_texture(picture->pixels);
    return picture;
}

void image_begin_frame(void)
{
    sPictureFrame++;
}

void image_forget_texture(const void *pixels)
{
    gSPInvalTexCache(gpDisplayList++, pixels);
}

void image_load_texture(const void *pixels, s32 width, s32 format, s32 size)
{
    gDPSetTextureLUT(gpDisplayList++, G_TT_NONE);
    gDPSetTextureImage(gpDisplayList++, format, size, width, pixels);
    gDPSetTile(gpDisplayList++, format, size, 0, 0, G_TX_RENDERTILE, 0, G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0);
    gDPLoadBlock(gpDisplayList++, G_TX_RENDERTILE, 0, 0, 0, 0);
}

void image_draw_rect(s32 width, s32 height, f32 left, f32 top, f32 right, f32 bottom, s32 s0, s32 t0, s32 s1, s32 t1)
{
    gSPImageRect(gpDisplayList++, G_TX_RENDERTILE, width, height, (s32)(left * RDP_SUBPIXELS),
                 (s32)(top * RDP_SUBPIXELS), s0, t0, (s32)(right * RDP_SUBPIXELS), (s32)(bottom * RDP_SUBPIXELS), s1,
                 t1);
}

void image_draw(const Picture *picture, f32 left, f32 top, f32 right, f32 bottom)
{
    draw_picture(picture, G_IM_FMT_IA, G_IM_SIZ_16b, picture->tinted, left, top, right, bottom);
}

bool image_load_colour(const char *path, Picture *picture)
{
    u8 *pixels = imagefile_load(path, &picture->width, &picture->height);

    if ((pixels != NULL) && !gfx_picture_fits(picture->width, picture->height))
    {
        free(pixels);
        pixels = NULL;
    }
    picture->pixels = pixels;
    return pixels != NULL;
}

void image_draw_colour(const Picture *picture, f32 left, f32 top, f32 right, f32 bottom)
{
    draw_picture(picture, G_IM_FMT_RGBA, G_IM_SIZ_32b, true, left, top, right, bottom);
}

u8 image_tile_index(const u8 *tile, s32 texel)
{
    const u8 *texels = tile + TILE_PALETTE_BYTES;

    return (texel & 1) ? (texels[texel / 2] & 0xF) : (texels[texel / 2] >> 4);
}

u16 image_tile_colour(const u8 *tile, s32 index)
{
    return (tile[index * 2] << 8) | tile[(index * 2) + 1];
}

u32 image_tile_texels(s32 id)
{
    const TileInfo *info = &gTileInfo[id];
    u32 count = (u32)info->dimx * info->dimy;

    if ((info->ramaddr == NULL) || (count == 0))
        return 0;
    if (info->flags & TILE_SHARES_PALETTE)
        return (info->filesize >= count) ? count : 0;
    return (info->filesize > TILE_PALETTE_BYTES) ? (info->filesize - TILE_PALETTE_BYTES) * 2 : 0;
}

bool image_read_tile(s32 id, u8 *pixels)
{
    const TileInfo *info = &gTileInfo[id];
    const u8 *data = info->ramaddr;
    bool shared = (info->flags & TILE_SHARES_PALETTE) != 0;
    u32 texels = image_tile_texels(id);
    u32 stride = shared ? info->dimx : (info->dimx + 3) & ~3;
    u32 x, y;

    if (texels == 0)
        return false;

    /* CI4 rows are padded to four texels. Most short records end partway
       through the image, but tile 14 is missing the right edge of each row. */
    if (info->tile == TILE_WITH_CLIPPED_ROWS)
        stride = 16;
    for (y = 0; y < info->dimy; y++)
    {
        u32 row = y * stride;
        u32 width = MIN(stride, info->dimx);

        for (x = 0; (x < width) && (row + x < texels); x++)
        {
            u16 colour = shared ? image_tile_colour(gSharedPalette, data[row + x])
                                : image_tile_colour(data, image_tile_index(data, row + x));

            image_colour_rgba32(colour, &pixels[x * IMAGE_RGBA32_BYTES]);
        }
        if (x < info->dimx)
            memset(&pixels[x * IMAGE_RGBA32_BYTES], 0, (info->dimx - x) * IMAGE_RGBA32_BYTES);
        pixels += info->dimx * IMAGE_RGBA32_BYTES;
    }
    return true;
}

const Picture *image_get_tile(s16 tile)
{
    TilePicture *entry;
    s32 id, i, count;
    u8 *colours, *pixels;

    for (i = 0; i < sTilePictureCount; i++)
        if (sTilePictures[i].tile == tile)
            return &sTilePictures[i].picture;
    if (sTilePictureCount == TILE_PICTURES_MAX)
        return NULL;

    if ((tile < 0) || (tile >= MAXTILES))
        return NULL;
    /* getTileId substitutes a placeholder for missing tiles. Menu pictures need an exact match. */
    id = getTileId(tile);
    if (gpTileInfo[id].tile != tile)
        return NULL;
    loadTile(id);
    count = gpTileInfo[id].dimx * gpTileInfo[id].dimy;
    colours = (u8 *)malloc(count * IMAGE_RGBA32_BYTES);
    pixels = (u8 *)malloc(count * IMAGE_IA16_BYTES);
    if ((colours == NULL) || (pixels == NULL) || !image_read_tile(id, colours))
    {
        free(colours);
        free(pixels);
        return NULL;
    }
    for (i = 0; i < count; i++)
    {
        const u8 *colour = &colours[i * IMAGE_RGBA32_BYTES];
        u8 shade = colour[IMAGE_RGBA32_ALPHA] ? MAX(colour[0], MAX(colour[1], colour[2])) : 0;

        pixels[i * IMAGE_IA16_BYTES] = shade;
        pixels[(i * IMAGE_IA16_BYTES) + 1] = shade;
    }
    free(colours);

    entry = &sTilePictures[sTilePictureCount++];
    entry->tile = tile;
    entry->picture.pixels = pixels;
    entry->picture.width = gpTileInfo[id].dimx;
    entry->picture.height = gpTileInfo[id].dimy;
    return &entry->picture;
}

const Picture *image_get_svg(SvgCache *cache, const char *path, f32 lines)
{
    return get_svg(cache, path, (s32)((lines * gfx_current_dimensions.height) / SCREEN_HEIGHT), false);
}

const Picture *image_get_svg_colour(SvgCache *cache, const char *path, s32 size)
{
    return get_svg(cache, path, size, true);
}

const Picture *image_get_crosshair(s16 tile, f32 lines)
{
    s32 i;

    if (!configModernHud)
        return NULL;
    for (i = 0; i < ARRAY_COUNT(sCrosshairs); i++)
        if (sCrosshairs[i].tile == tile)
            return image_get_svg(&sCrosshairs[i].svg, sCrosshairs[i].path, lines);
    return NULL;
}
