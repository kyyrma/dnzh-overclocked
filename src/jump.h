#ifndef JUMP_H
#define JUMP_H

#include "common.h"
#include "code0/data/D8D20.h"
#include "gamenames.h"

void jump_load_map(void);
void jump_note_ground(s16 player);
s16 jump_windup(s16 player, s16 ticks);
s32 jump_launch(s16 player, s32 speed);
void jump_land_and_fall(s16 player);
void jump_push(s16 player);
void jump_steer(s16 player);
s32 jump_landing_speed(s16 player, s32 speed);
bool jump_is_duke3d(s16 player);
bool jump_runs_on(s16 player);
void jump_legs(s16 player, bool leaving, Anim **moving, Anim **still);

#endif
