#ifndef ALTFIRE_SCOPE_H
#define ALTFIRE_SCOPE_H

#include "altfire.h"

extern const AltFire gScopeAltFire;

void altfire_scope_cancel_recoil(s16 player);
bool altfire_scope_by_hand(s16 player);
bool altfire_scope_take_raise(s16 player);
bool altfire_scope_take_lower(s16 player);
bool altfire_scope_step_zoom(s16 player, u8 *held);

#endif
