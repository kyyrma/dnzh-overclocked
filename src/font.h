#ifndef FONT_H
#define FONT_H

#include <stdbool.h>
#include "common.h"
#include "gamenames.h"

typedef enum {
    FONT_LEFT,
    FONT_CENTRE,
    FONT_RIGHT,
} FontAlign;

#define FONT_HINT_CAP   4.5f
#define FONT_LABEL_SIZE 0.6f

/* Positions use the game's 320 by 240 layout unless specified otherwise.
   A false return leaves the caller to draw the original font. */
void font_frame(void);
bool font_draw_digits(s16 x, s16 y, const char *text);
bool font_draw_text(s16 x, s16 y, const char *text);
/* Offset x by width in native pixels and return the edge in RDP subpixels. */
s32 font_glyph_edge(s32 x, f32 width);

/* Scaled text is centred on x. */
void font_draw_scaled_game(f32 x, f32 y, f32 size, char *text, void (*drawGame)(s16, s16, char *));
void font_draw_text_scaled(f32 x, f32 y, f32 size, const char *text);
bool font_draw_digits_scaled(f32 x, f32 y, f32 size, const char *text);

bool font_prepare_hint(void);
/* Returns -1 if the hint font is unavailable. */
f32 font_hint_width(f32 size, const char *text);
bool font_draw_hint(f32 x, f32 y, f32 size, const char *text, FontAlign align);

/* Position and capital dimensions use native pixels. A turn of -1 mirrors each glyph. */
bool font_draw_menu(f32 x, f32 y, f32 capWidth, f32 capHeight, f32 turn, const char *text, FontAlign align);
void font_draw_object(MenuObject *object);
f32 font_screen_text_width(const char *text);
void font_draw_screen_text(f32 x, f32 middle, const char *text, FontAlign align, f32 scaleX, u8 r, u8 g, u8 b, u8 a);
void font_draw_menu_letters(const char *text, f32 x, f32 y, f32 scale, FontAlign align, u8 r, u8 g, u8 b, u8 a);
bool font_draw_letters_object(MenuObject *object);
void font_to_capitals(char *text);

#endif
