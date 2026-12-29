#ifndef ALTFIRE_PAIR_H
#define ALTFIRE_PAIR_H

#include "altfire.h"

extern const AltFire gPairAltFire;

void altfire_pair_start(s16 player);
bool altfire_pair_is_carried(s16 player, s16 weapon);
s32 altfire_pair_spread(s16 player, s16 shot, s32 spread);

#endif
