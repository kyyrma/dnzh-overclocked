#ifndef BANTER_H
#define BANTER_H

#include "common.h"

/* Return true to suppress the soldier's immediate reply. */
bool banter_use(s16 player, s16 soldier);
void banter_play_soldier(s16 soldier, u16 picked);
void banter_tick(s16 player);
void banter_load_map(void);

#endif
