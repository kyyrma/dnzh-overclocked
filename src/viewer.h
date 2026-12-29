#ifndef VIEWER_H
#define VIEWER_H

#include "common.h"
#include "code1/code1.h"
#include "gamenames.h"
#include "input.h"
#include "menukit.h"

extern Menu gMenuModelViewer;

void viewer_open(const Menu *menu);
bool viewer_is_menu(const Menu *menu);
void viewer_draw(const char *title, f32 flip, u8 glow);
bool viewer_handle_input(MenuPresses pressed);

void viewer_select_preview(s32 replacement);
void viewer_turn_preview(const MenuPointer *pointer);
MenuStage viewer_preview(bool replacement);

#endif
