#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"
#include "static/mapinfo.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "player_state.h"
#include "objectiveinfo.h"
#include "objectives.h"

#define DEFAULT_PROXIMITY 200

/* Only the approach belongs to an individual player. The switches operate the same world for everyone. */
static s16 sNext[MAXPLAYERS][OBJECTIVE_SLOTS];
static u8 sActivated[BIT_BYTES(MAXSPRITES)];

void objectives_load_map(void)
{
    memset(sNext, 0, sizeof(sNext));
    memset(sActivated, 0, sizeof(sActivated));
}

void objectives_reset_player(s16 player)
{
    memset(sNext[player], 0, sizeof(sNext[player]));
}

void objectives_activated(s16 sprite)
{
    s16 other;
    s16 tag = gpSprite[sprite].hitag;

    if (!CAMPAIGN)
        return;
    bit_set(sActivated, sprite);
    /* Up Ship Creek's banks of panels and the controls around the catapult in The Rack have several
       working faces. Using any one trips the same switch. */
    if (tag && ((gMapNum == MAP_UP_SHIP_CREEK) || (gMapNum == MAP_THE_RACK)))
        for (other = gHeadSpriteStat[STAT_SWITCH]; other >= 0; other = gNextSpriteStat[other])
            if (gpSprite[other].hitag == tag)
                bit_set(sActivated, other);
}

/* Count lasting changes to the level. The same count can be recovered from any save,
   even when the player never displayed the markers or took a different route. */
s32 objectives_checkpoint_count(void)
{
    const u8 *keys = gPlayer[0].keys;

    switch (gMapNum)
    {
    case MAP_MEAN_STREETS:
    case MAP_PROBING_THE_DEPTHS:
    case MAP_THE_WHITECHAPEL_KILLINGS:
        return (gObjectiveState[1] == OBJECTIVE_DONE) + (gObjectiveState[3] == OBJECTIVE_DONE);
    case MAP_LIBERTY_OR_DEATH:
        return keys[1] + (gObjectiveState[3] == OBJECTIVE_DONE); /* overflow key, pumping station */
    case MAP_NUCLEAR_WINTER:
        return keys[1] + keys[2] + keys[3]; /* one per power cell, in any order */
    case MAP_WETWORLD:
        return keys[1] + bit_is_set(sActivated, 610); /* guard tower key, sluice */
    case MAP_FALLOUT:
    case MAP_UNDER_SIEGE:
        return (gObjectiveState[1] == OBJECTIVE_DONE) + (gObjectiveState[2] == OBJECTIVE_DONE);
    case MAP_DRY_TOWN:
        return (gObjectiveState[2] == OBJECTIVE_DONE) + (gObjectiveState[4] == OBJECTIVE_DONE);
    case MAP_JAIL_BREAK:
        return (gObjectiveState[1] == OBJECTIVE_DONE) + bit_is_set(sActivated, 1166); /* south wing */
    case MAP_UP_SHIP_CREEK:
        return bit_is_set(sActivated, 245) + bit_is_set(sActivated, 301); /* defences, second power panel */
    case MAP_FORT_ROSWELL:
        return bit_is_set(sActivated, 949) + (gObjectiveState[3] == OBJECTIVE_DONE); /* barracks, Custer */
    case MAP_DAWN_OF_THE_DUKE:
        return (gObjectiveState[1] == OBJECTIVE_DONE) + bit_is_set(sActivated, 1126); /* water lock */
    case MAP_HYDROGEN_BOMB:
        return keys[1] + bit_is_set(sActivated, 659); /* skeleton key, return door */
    case MAP_THE_RACK:
        return bit_is_set(sActivated, 625) + bit_is_set(sActivated, 628); /* Great Hall, catapult */
    case MAP_GOING_DOWN_THE_RACK:
        return bit_is_set(sActivated, 788) + (gObjectiveState[1] == OBJECTIVE_DONE); /* Third Class, hold */
    case MAP_BRAINSTORM:
        return bit_is_set(sActivated, 394) + bit_is_set(sActivated, 347); /* shutdown, final switch */
    case MAP_THE_BROTHERS_NUKEM:
        return gObjectiveState[1] == OBJECTIVE_DONE;
    case MAP_ALIEN_MOTHER:
        return bit_is_set(sActivated, 540) + keys[2]; /* first scanner, bio-emitter */
    default:
        return 0;
    }
}

static bool gated(const ObjectiveWaypoint *at)
{
    return at->sprite || at->key || at->fieldWall;
}

static bool satisfied(const Player *who, const ObjectiveWaypoint *at)
{
    if (at->fieldWall)
        return (at->fieldWall >= gNumWalls) || !(gpWall[at->fieldWall].cstat & WALLSTAT_MASKED);
    return at->sprite ? bit_is_set(sActivated, at->sprite) : (at->key && who->keys[at->key]);
}

static s32 distance_to(const Player *who, const ObjectiveWaypoint *at)
{
    return distance_3d(who->xpos, who->ypos, who->zpos, at->x, at->y, at->z);
}

/* Check the short approach, never the line of sight to a distant destination. A corner is no reason to hide
   the next landmark, but walking past it on the other side of a wall or on another floor shouldn't clear it. */
static bool arrived(const Player *who, const ObjectiveWaypoint *at)
{
    s16 sector = who->cursectnum;
    s32 radius = (at->proximity ? at->proximity : DEFAULT_PROXIMITY) * XY_PER_UNIT;

    if (at->landing && (sector == at->landing))
        return true;
    if (at->waitForLanding)
        return false;
    if ((sector < 0) || (distance_to(who, at) > radius))
        return false;
    updateSectorZ(at->x, at->y, at->z, &sector);
    return (sector >= 0) && ((sector == who->cursectnum) || player_can_see(who, at->x, at->y, at->z, sector));
}

static s32 group_end(const ObjectiveChain *chain, s32 first)
{
    s32 group = chain->points[first].group;
    s32 last = first;

    while (group && (last + 1 < chain->count) && (chain->points[last + 1].group == group))
        last++;
    return last;
}

/* Earlier members are alternative hints. A lock with an available key route should never win by distance. */
static s32 choose_approach(const Player *who, const ObjectiveChain *chain, s32 first)
{
    s32 last = group_end(chain, first);
    s32 best = last;
    s32 nearest = INT32_MAX;
    s32 i;

    if (first == last)
        return first;
    for (i = first; i <= last; i++)
    {
        const ObjectiveWaypoint *at = &chain->points[i];
        s32 distance = distance_to(who, at);

        if (satisfied(who, at))
            continue;
        if (at->key && (i < last))
            return i;
        if (distance < nearest)
        {
            nearest = distance;
            best = i;
        }
    }
    return best;
}

const ObjectiveChain *objectives_current_chain(s16 player, s32 slot)
{
    if (gObjectiveState[slot] != OBJECTIVE_CURRENT)
        return NULL;
    /* The survivors' reveal can re-open an already collected cell if Duke bypassed the meeting. */
    if ((gMapNum == MAP_NUCLEAR_WINTER) && (slot >= 2) && (slot <= 4) && gPlayer[player].keys[slot - 1])
        return NULL;
    return objectiveinfo_find(gMapNum, slot);
}

/* The first two ruins landmarks are shared. Entering either branch by a shortcut puts this player
   beyond both, even if a partner already took the cell on that branch. */
static s32 cell_approach(const Player *who, s32 slot, const ObjectiveWaypoint *points, s32 next)
{
    if (arrived(who, objectiveinfo_find(gMapNum, 1)->points))
        return 0;
    if ((next > 1) && arrived(who, points))
        return 1;
    if ((slot != 2) && (next < 2))
    {
        const ObjectiveChain *other = objectiveinfo_find(gMapNum, (slot == 3) ? 4 : 3);
        s32 i;

        for (i = 2; i < other->count; i++)
            if (arrived(who, &other->points[i]))
                return 2;
    }
    return next;
}

s32 objectives_advance(s16 player, s32 slot, const ObjectiveChain *chain)
{
    const Player *who = &gPlayer[player];
    const ObjectiveWaypoint *points = chain->points;
    s32 next = sNext[player][slot];
    s32 i, last, j;

    if ((gMapNum == MAP_NUCLEAR_WINTER) && (slot >= 2) && (slot <= 4))
        next = cell_approach(who, slot, points, next);

    for (i = next; i < chain->count; i = last + 1)
    {
        last = group_end(chain, i);
        const ObjectiveWaypoint *end = &points[last];
        bool blocked = false;
        bool atGate = false;

        for (j = i; j <= last; j++)
        {
            if (gated(&points[j]) && !satisfied(who, &points[j]))
            {
                blocked = true;
                atGate |= arrived(who, &points[j]);
            }
        }

        /* An ungated far side proves an optional lock was bypassed. A group of switches requires every one. */
        if (gated(end) ? !blocked : ((!chain->strict || (i == next)) && arrived(who, end)))
        {
            next = MIN(last + 1, chain->count - 1);
            if (chain->strict)
                break;
        }
        else if (blocked)
        {
            if (atGate && !chain->strict)
                next = i;
            break;
        }
    }
    /* Remember passing an approach so that moving on does not immediately point back. Wetworld's
       dive and surface hints stay useful until the swimmer actually changes coordinate spaces. */
    if (gMapNum != MAP_WETWORLD)
    {
        last = group_end(chain, next);
        for (i = next; (i < last) && !gated(&points[i]); i++)
            if (arrived(who, &points[i]))
                next = i + 1;
    }
    sNext[player][slot] = next;
    return choose_approach(who, chain, next);
}
