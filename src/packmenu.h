#ifndef PACKMENU_H
#define PACKMENU_H

#include "common.h"
#include "code1/code1.h"
#include "gamenames.h"
#include "input.h"

extern Menu gMenuReplacements;

bool packmenu_is_menu(const Menu *menu);
void packmenu_open(const Menu *menu);
void packmenu_draw(const char *title, f32 flip, u8 glow);
bool packmenu_handle_input(MenuPresses pressed);

#endif
