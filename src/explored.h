#ifndef EXPLORED_H
#define EXPLORED_H

#include "common.h"

void explored_forget(void);
void explored_see(const u16 *sectors, s32 count);
bool explored_has_seen(s16 sector);

#endif
