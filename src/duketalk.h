#ifndef DUKETALK_H
#define DUKETALK_H

#include "common.h"

bool duketalk_is_waiting(void);
bool duketalk_is_prop(s16 sprite);
void duketalk_use(s16 player, s16 sprite, bool empty);
bool duketalk_is_wall(s16 wall);
void duketalk_use_wall(s16 player, s16 wall);
void duketalk_load_map(void);
void duketalk_tick(void);
void duketalk_on_gib(s16 by);
u16 duketalk_friendly_fire_line(void);

#endif
