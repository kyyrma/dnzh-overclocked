#ifndef IMAGE_H
#define IMAGE_H

#include <stdbool.h>
#include <PR/ultratypes.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IMAGE_SVG_SIZES    4
#define IMAGE_RGBA32_BYTES 4
#define IMAGE_RGBA32_ALPHA 3
#define IMAGE_RGB24_BYTES  3
#define IMAGE_IA16_BYTES   2

typedef struct {
    const u8 *pixels;
    s32 width, height;
    /* Drawn in its own shades times the primitive colour. Without it a picture is a shape in that colour alone. */
    bool tinted;
} Picture;

typedef struct {
    Picture sizes[IMAGE_SVG_SIZES];
    u32 lastUsed[IMAGE_SVG_SIZES];
    bool missing;
} SvgCache;

void image_begin_frame(void);
/* drops the renderer's cached copy of a texture whose pixels changed */
void image_forget_texture(const void *pixels);
void image_load_texture(const void *pixels, s32 width, s32 format, s32 size);
void image_draw_rect(s32 width, s32 height, f32 left, f32 top, f32 right, f32 bottom, s32 s0, s32 t0, s32 s1, s32 t1);
void image_draw(const Picture *picture, f32 left, f32 top, f32 right, f32 bottom);
bool image_load_colour(const char *path, Picture *picture);
void image_draw_colour(const Picture *picture, f32 left, f32 top, f32 right, f32 bottom);
u8 image_tile_index(const u8 *tile, s32 texel);
u16 image_tile_colour(const u8 *tile, s32 index);
/* Number of stored texels including row padding, excluding the palette. */
u32 image_tile_texels(s32 id);
/* a tile by its place in the tile list, as RGBA bytes in the order a PNG takes them */
bool image_read_tile(s32 id, u8 *pixels);

static inline void image_colour_rgba32(u16 colour, u8 *pixel)
{
    s32 channel;

    /* RGBA 5551 holds red in bits 15 to 11, green in 10 to 6, blue in 5 to 1 and alpha in bit 0 */
    for (channel = 0; channel < 3; channel++)
        pixel[channel] = (u8)(((colour >> (11 - (5 * channel))) & 31) * 255 / 31);
    pixel[IMAGE_RGBA32_ALPHA] = (colour & 1) ? 255 : 0;
}

const Picture *image_get_tile(s16 tile);
const Picture *image_get_svg(SvgCache *cache, const char *path, f32 lines);
const Picture *image_get_svg_colour(SvgCache *cache, const char *path, s32 size);
const Picture *image_get_crosshair(s16 tile, f32 lines);

#ifdef __cplusplus
}
#endif

#endif
