#ifndef ARMS_H
#define ARMS_H

#include "common.h"
#include "code0/data/D8D20.h"
#include "gamenames.h"

s16 arms_shot_frame(s16 player, const Anim *from, const Anim *to, s16 frame);
bool arms_play_out_pump(s16 player, Pose *pose, bool weaponBusy, bool *settle);
void arms_settle(Pose *pose);
bool arms_swim_armed(s16 player);
Anim *arms_pick_steady(s16 weapon, Anim *arms);

#endif
