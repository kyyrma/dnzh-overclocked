#ifndef IMAGEFILE_H
#define IMAGEFILE_H

#include <stdbool.h>
#include <stddef.h>

#include "common.h"

/* Loaded and decoded images are tightly packed RGBA bytes with straight alpha. */
u8 *imagefile_load(const char *path, s32 *width, s32 *height);
bool imagefile_probe(const char *path);
u8 *imagefile_decode(const u8 *data, size_t size, s32 *width, s32 *height);
/* Reject images above the pixel budget before allocating the output. */
u8 *imagefile_decode_limited(const u8 *data, size_t size, size_t maxPixels, s32 *width, s32 *height);

#endif
