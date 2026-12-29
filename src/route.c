#include <string.h>

#include "common.h"
#include "code0/engine.h"
#include "code0/code0.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "player_state.h"
#include "route.h"

/* Breadth-first search over sectors, through the portals a bot can cross on foot. */

#define AVOIDED_TICKS (30 * TICKS_PER_SECOND)

static s16 sCameFrom[MAXSECTORS];
static s16 sThrough[MAXSECTORS];
static s16 sQueue[MAXSECTORS];
static s32 sAvoidedUntil[MAXWALLS];

static void wall_middle(s32 wall, s32 *x, s32 *y)
{
    const WallType *start = &gpWall[wall];
    const WallType *end = &gpWall[start->point2];

    *x = (start->x + end->x) / 2;
    *y = (start->y + end->y) / 2;
}

static bool is_passable(s16 from, s32 wall)
{
    s32 x, y, ceilingZ, floorZ, nextCeilingZ, nextFloorZ;

    if ((gpWall[wall].cstat & CSTAT_BLOCKING) || (gGameTicks < sAvoidedUntil[wall]))
        return false;
    wall_middle(wall, &x, &y);
    getzsOfSlope(from, x, y, &ceilingZ, &floorZ);
    getzsOfSlope(gpWall[wall].nextsector, x, y, &nextCeilingZ, &nextFloorZ);
    return ((MIN(floorZ, nextFloorZ) - MAX(ceilingZ, nextCeilingZ)) >= PLAYER_FLOOR_GAP + PLAYER_CEILING_GAP) &&
           ((floorZ - nextFloorZ) <= PLAYER_JUMP_TOP);
}

void route_load_map(void)
{
    memset(sAvoidedUntil, 0, sizeof(sAvoidedUntil));
}

/* Return the goal sector with the fewest crossings, or -1 if unreachable.
   The outputs give the first portal, its midpoint and the rise to the next floor (positive up).
   A goal in the starting sector leaves them untouched. */
s32 route_find_step(s32 from, const u8 *isGoal, s32 *x, s32 *y, s32 *rise, s32 *portal)
{
    s32 head = 0;
    s32 tail = 0;
    s32 sector, first, wall;

    if ((from < 0) || (from >= gNumSectors))
        return -1;
    if (isGoal[from])
        return from;

    memset(sCameFrom, -1, sizeof(sCameFrom));
    sCameFrom[from] = from;
    sQueue[tail++] = from;

    while (head < tail)
    {
        sector = sQueue[head++];
        if (isGoal[sector])
        {
            first = sector;
            while (sCameFrom[first] != from)
                first = sCameFrom[first];
            *portal = sThrough[first];
            wall_middle(*portal, x, y);
            *rise = getFlorzOfSlope(from, *x, *y) - getFlorzOfSlope(gpWall[*portal].nextsector, *x, *y);
            return sector;
        }

        for (wall = gpSector[sector].wallptr; wall < gpSector[sector].wallptr + gpSector[sector].wallnum; wall++)
        {
            s16 next = gpWall[wall].nextsector;

            if ((next < 0) || (sCameFrom[next] >= 0) || !is_passable(sector, wall))
                continue;
            sCameFrom[next] = sector;
            sThrough[next] = wall;
            sQueue[tail++] = next;
        }
    }
    return -1;
}

void route_avoid(s32 portal)
{
    sAvoidedUntil[portal] = gGameTicks + AVOIDED_TICKS;
}
