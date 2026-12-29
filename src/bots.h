#ifndef BOTS_H
#define BOTS_H

#include "common.h"

s32 bots_count_humans(void);
bool bots_is_bot(s16 player);
f32 bots_get_action_value(s16 player, s32 action);
void bots_request(s32 count);
void bots_load_map(void);
void bots_tick(void);

#endif
