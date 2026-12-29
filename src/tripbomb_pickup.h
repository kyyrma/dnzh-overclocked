#ifndef TRIPBOMB_PICKUP_H
#define TRIPBOMB_PICKUP_H

#include "common.h"

/* A recoverable tripbomb the player aims at and has room for, or -1 for none. */
s16 tripbomb_pickup_find(s16 player);
void tripbomb_pickup_take(s16 player, s16 sprite);

#endif
