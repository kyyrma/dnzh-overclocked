#ifndef TEXTURES_H
#define TEXTURES_H

#include <stdint.h>
#include <stdbool.h>
#include "image.h"

#define TILE_FILENAME "tile_%04d.png"

#ifdef __cplusplus
extern "C" {
#endif

/* The upload callback borrows the pixels. A cropped tile is freed as soon as the callback returns. */
bool textures_replace_ci4(const uint8_t *texels, const uint16_t *palette, uint32_t width, uint32_t height,
                          uint32_t maxSize, bool (*upload)(const uint8_t *, uint32_t, uint32_t));
/* Extend edge colours into fully transparent RGBA texels without changing alpha. */
void textures_bleed_transparent(u8 *pixels, s32 width, s32 height);
struct PropChoices;
const struct PropChoices *textures_duketalk(s32 tile);
const char *textures_cached_pack(int tile);
struct PackPicture;
void textures_scan_pack(const char *root, struct PackPicture *preview);
const Picture *textures_preview(const struct PackPicture *source, bool replacement);
void textures_init(void);
void textures_load_map(void);
void textures_frame(void);

#ifdef __cplusplus
}
#endif

#endif
