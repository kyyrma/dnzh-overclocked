#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "player_state.h"
#include "flicker.h"

#define SHADE_BLEND_PER_TICK 0.35f

typedef struct {
    s16 sector;
    f32 from, to;
    u8 floor, ceiling;
    bool eased;
} Room;

static Room sRooms[MAXSECTORS];
static s32 sRoomCount;
static f32 sShown[MAXSECTORS];
static s32 sReuseTick[MAXSECTORS]; /* next tick that can reuse sShown, or -1 */
static u8 sWallShade[MAXWALLS];
static bool sApplied;

void flicker_forget(void)
{
    s32 i;

    sRoomCount = 0;
    for (i = 0; i < MAXSECTORS; i++)
        sReuseTick[i] = -1;
}

static bool is_listed(s16 sector)
{
    s32 i;

    for (i = 0; i < sRoomCount; i++)
        if (sRooms[i].sector == sector)
            return true;
    return false;
}

void flicker_after_tick(void)
{
    s16 i;

    sRoomCount = 0;
    if (!configSoftFlicker || (gGameState != GAME_STATE_PLAY) || !gpSprite || !gpSector)
        return;
    for (i = gHeadSpriteStat[STAT_EFFECTOR]; i >= 0; i = gNextSpriteStat[i])
    {
        const SpriteType *spr = &gpSprite[i];
        s16 sector = spr->sectnum;
        f32 shade;
        Room *room;

        if ((spr->lotag != EFFECTOR_LIGHT_FLICKER) && (spr->lotag != EFFECTOR_LIGHT_SWITCHED))
            continue;
        if ((sector < 0) || (sector >= MAXSECTORS) || is_listed(sector))
            continue;
        shade = gpSector[sector].floorshade;
        room = &sRooms[sRoomCount++];
        room->sector = sector;
        room->from = (sReuseTick[sector] == gGameTicks) ? sShown[sector] : shade;
        room->to = room->from + ((shade - room->from) * SHADE_BLEND_PER_TICK);
        sShown[sector] = room->to;
        sReuseTick[sector] = gGameTicks + 1;
    }
}

static void shade_room(const Room *room, u8 floor, u8 ceiling, bool keep)
{
    SectorType *sec = &gpSector[room->sector];
    s16 wall;

    sec->floorshade = floor;
    sec->ceilingshade = ceiling;
    for (wall = sec->wallptr; wall < sec->wallptr + sec->wallnum; wall++)
    {
        if (keep)
            sWallShade[wall] = gpWall[wall].shade;
        gpWall[wall].shade = keep ? floor : sWallShade[wall];
    }
}

void flicker_apply(f32 blend)
{
    s32 i;

    if (!configSoftFlicker || (gGameState != GAME_STATE_PLAY))
        return;
    for (i = 0; i < sRoomCount; i++)
    {
        Room *room = &sRooms[i];
        u8 shade = (u8)(room->from + ((room->to - room->from) * blend) + 0.5f);

        room->floor = gpSector[room->sector].floorshade;
        room->ceiling = gpSector[room->sector].ceilingshade;
        /* A settled room keeps the shades its level gave each wall. Only the game's own changes are eased, and
           those set the whole room to one shade. */
        room->eased = (shade != room->floor);
        if (room->eased)
            shade_room(room, shade, shade, true);
    }
    sApplied = true;
}

void flicker_restore(void)
{
    s32 i;

    if (!sApplied)
        return;
    for (i = 0; i < sRoomCount; i++)
        if (sRooms[i].eased)
            shade_room(&sRooms[i], sRooms[i].floor, sRooms[i].ceiling, false);
    sApplied = false;
}
