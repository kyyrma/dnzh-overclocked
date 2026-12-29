#ifndef OBJECTIVES_H
#define OBJECTIVES_H

#include "common.h"
#include "objectiveinfo.h"

#define OBJECTIVE_SLOTS 8

enum { OBJECTIVES_OFF, OBJECTIVES_ON_DEMAND, OBJECTIVES_ALWAYS };

typedef struct {
    const char *name;
    s32 x, y, z;
    s32 away;
    bool isFinalWaypoint;
} Objective;

void objectives_load_map(void);
void objectives_reset_player(s16 player);
void objectives_activated(s16 sprite);
s32 objectives_checkpoint_count(void);
const ObjectiveChain *objectives_current_chain(s16 player, s32 slot);
s32 objectives_advance(s16 player, s32 slot, const ObjectiveChain *chain);
void objectives_reset_view(void);
void objectives_tick(void);
void objectives_frame(void);
bool objectives_are_shown(s16 player);
const Objective *objectives_mark(s16 player, s32 slot);

#endif
