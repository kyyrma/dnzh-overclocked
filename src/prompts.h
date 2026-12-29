#ifndef PROMPTS_H
#define PROMPTS_H

#include "common.h"
#include "image.h"
#include "input.h"
#include "menukit.h"

const Picture *prompts_get_picture(InputCode code, f32 lines);
void prompts_draw_key(s32 action, f32 x, f32 y, f32 size, f32 strength);
void prompts_draw_key_tinted(s32 action, f32 x, f32 y, f32 size, Color colour, u8 alpha);
void prompts_draw_computer_key(f32 x, f32 y);
void prompts_draw_hints(s16 player, const MenuButton *hints, s32 count);
void prompts_draw_item_hint(f32 x, f32 middle, f32 room, bool automatic);

#endif
