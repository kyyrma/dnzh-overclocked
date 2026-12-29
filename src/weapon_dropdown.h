#ifndef WEAPON_DROPDOWN_H
#define WEAPON_DROPDOWN_H

#include "common.h"

#define WEAPON_DROPDOWN_NO_GROUP -1

void weapon_dropdown_show(s16 player, s16 weapon, s32 group);
void weapon_dropdown_close(void);
void weapon_dropdown_draw(void);

#endif
