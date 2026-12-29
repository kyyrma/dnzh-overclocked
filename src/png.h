#ifndef PNG_H
#define PNG_H

#include "common.h"

bool png_write(const char *path, s32 width, s32 height, const u8 *pixels, s32 channels, bool bottomUp);
bool png_write_new(const char *path, s32 width, s32 height, const u8 *pixels, s32 channels, bool bottomUp);

#endif
