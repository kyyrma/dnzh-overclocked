#ifndef PICKUPS_H
#define PICKUPS_H

#include "common.h"

void pickups_reset(void);
void pickups_tick(void);
bool pickups_is_laid(s16 sprite);
void pickups_build_matrix(s16 sprite, Mtx *out);

#endif
