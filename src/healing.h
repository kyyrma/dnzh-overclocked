#ifndef HEALING_H
#define HEALING_H

#include "common.h"

bool healing_pending(s16 sprite);
void healing_use(s16 player, s16 sprite);
void healing_forget_sprite(s16 sprite);
void healing_tick(s16 player);
void healing_load_map(void);

#endif
