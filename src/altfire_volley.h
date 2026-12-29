#ifndef ALTFIRE_VOLLEY_H
#define ALTFIRE_VOLLEY_H

#include "altfire.h"

extern const AltFire gVolleyAltFire;

bool altfire_volley_fires_one(s16 player);
void altfire_volley_launched(s16 rocket, s16 player);
bool altfire_volley_flies_straight(s16 rocket);

#endif
