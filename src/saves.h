#ifndef SAVES_H
#define SAVES_H

#include "common.h"
#include "code1/code1.h"
#include "gamenames.h"
#include "input.h"

extern Menu gMenuLoadGame, gMenuSaveGame;

void saves_open(const Menu *menu);
void saves_close(void);
bool saves_is_menu(const Menu *menu);
void saves_draw(const char *title, f32 flip, u8 glow);
bool saves_handle_input(MenuPresses pressed);

#endif
