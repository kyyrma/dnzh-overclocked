#ifndef COMPUTER_H
#define COMPUTER_H

#include "common.h"

void computer_load_map(void);
void computer_frame(void);
void computer_tick(void);
bool computer_is_open(s16 player);
f32 computer_news_strength(s16 player);

#endif
