#ifndef SCREENS_H
#define SCREENS_H

#include "common.h"

struct PackPicture;
s32 screens_level_block(s32 map, s32 *entry);
void screens_scan_pack(const char *root, struct PackPicture *pictures, bool chapters);
s32 screens_prepare_title(const char *root, s32 remainingPixels);
void screens_finish_scan(void);
void screens_reset_images(unsigned dirty);

void screens_note_loaded(const void *original, s32 block, s32 entry);
bool screens_draw(const void *original, f32 x, f32 y);
f32 screens_get_picture_top(const void *original, f32 y);
const void *screens_get_level_picture(s32 level);

#endif
