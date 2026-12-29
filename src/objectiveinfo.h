#ifndef OBJECTIVEINFO_H
#define OBJECTIVEINFO_H

#include "common.h"

typedef struct {
    s32 x, y, z;
    const char *label; /* NULL inherits the chain label */
    s16 sprite, key; /* require a successful activation or a key pickup */
    s16 fieldWall; /* wait for this force field to switch off */
    s16 proximity; /* in units of 4 horizontal or 64 vertical map coordinates, zero uses the default */
    s16 group; /* consecutive points with the same nonzero number belong to one step */
    s16 landing; /* reaching this sector also proves the transition was taken */
    bool waitForLanding; /* stay on the opening until the player transfers to the far side */
    bool shared; /* use the point label only while multiple goals share this approach */
} ObjectiveWaypoint;

typedef struct {
    const ObjectiveWaypoint *points;
    s16 count;
    const char *label;
    bool strict; /* a return trip can pass close to later landmarks on the way out */
} ObjectiveChain;

const ObjectiveChain *objectiveinfo_find(s16 map, s32 slot);

#endif
