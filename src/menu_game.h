#ifndef MENU_GAME_H
#define MENU_GAME_H

#include "common.h"
#include "code1/code1.h"
#include "gamenames.h"

extern Menu gMenuMain;
extern Menu gMenuPauseOptions;
extern Menu gMenuPauseSolo;
extern Menu gMenuPauseCoop;
extern Menu gMenuDeathSolo;
extern Menu gMenuDeathCoop;
extern Menu gMenuTally;

void menu_game_show(Menu *menu);
void menu_game_hide(void);
bool menu_game_is_settings_open(void);
void menu_game_draw(void);
void menu_game_handle_input(void);
void menu_game_open_main(void);
void menu_game_start_map(s16 mapnum);
void menu_game_play_multiplayer(void);
bool menu_game_start_requested_map(void);
bool menu_game_divert_new_game(void);
u16 menu_game_read_buttons(s32 pads);
void menu_game_take_buttons(s32 pads, u16 buttons);
void menu_game_give_buttons(s32 pads, u16 buttons);

#endif
