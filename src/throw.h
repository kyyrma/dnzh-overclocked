#ifndef THROW_H
#define THROW_H

#include "common.h"
#include "code0/code0.h"
#include "gamenames.h"

void throw_load_map(void);
void throw_tick(s16 player, Pose *arms);
bool throw_waits(s16 player, const Pose *arms);
void throw_launch(s16 sprite, s16 player);
f32 throw_strength(s16 player);
void throw_mark_hand_empty(s16 player);
bool throw_empties_hand(s16 sprite);
bool throw_fetches_next(s16 player);
bool throw_is_under_way(s16 player);

#endif
