#ifndef SVG_H
#define SVG_H

#include "image.h"

bool svg_load(const char *path, s32 size, Picture *picture);
bool svg_load_colour(const char *path, s32 size, Picture *picture);

#endif
