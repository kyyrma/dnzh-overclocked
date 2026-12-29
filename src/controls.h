#ifndef CONTROLS_H
#define CONTROLS_H

#include <stdbool.h>
#include "common.h"
#include "code1/code1.h"
#include "gamenames.h"
#include "input.h"

#define BINDINGS_TITLE "KEYS AND BUTTONS"

bool controls_is_menu(const Menu *menu);
void controls_open(const Menu *menu);
void controls_close(void);
void controls_draw(const char *title, f32 flip, u8 glow);
bool controls_handle_input(MenuPresses pressed);

#endif
