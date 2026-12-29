#ifndef COMPUTER_PANEL_H
#define COMPUTER_PANEL_H

#include "common.h"
#include "draw2d.h"

f32 computer_panel_get_strength(void);
void computer_panel_draw(f32 scale, f32 x, f32 y, Side side, Rise rise);
bool computer_panel_draw_terminal_text(s16 x, s16 y, char *string);

#endif
