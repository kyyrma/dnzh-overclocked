#ifndef TILEVIEWER_H
#define TILEVIEWER_H

#include "common.h"
#include "code1/code1.h"
#include "gamenames.h"
#include "input.h"

extern Menu gMenuTextureViewer;

void tileviewer_open(const Menu *menu);
bool tileviewer_is_menu(const Menu *menu);
void tileviewer_draw(const char *title, f32 flip, u8 glow);
bool tileviewer_handle_input(MenuPresses pressed);

#endif
