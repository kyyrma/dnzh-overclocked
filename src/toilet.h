#ifndef TOILET_H
#define TOILET_H

#include "common.h"

void toilet_use(s16 player, s16 sprite);
bool toilet_is_in_use(s16 player);
bool toilet_holds_view(s16 player);
void toilet_player_tick(s16 player);
void toilet_load_map(void);
void toilet_tick(void);

#endif
