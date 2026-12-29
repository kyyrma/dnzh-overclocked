#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/code0.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "sweep.h"

/* how far past the step a contact may lie, for the trace's rounding */
#define SLACK_LENGTH 64

static bool is_within(s32 from, s32 step, s32 at, s32 slack)
{
    return klabs(at - from) <= klabs(step) + slack;
}

s16 sweep_find_enemy(s16 sprite, s32 fromX, s32 fromY, s32 fromZ, s16 fromSector)
{
    SpriteType *spr = &gpSprite[sprite];
    SpriteType *owner = ((u16)spr->hitag < MAXSPRITES) ? &gpSprite[spr->hitag] : NULL;
    s32 dx = spr->x - fromX;
    s32 dy = spr->y - fromY;
    s32 dz = spr->z - fromZ;
    u16 cstat = spr->cstat;
    u16 ownerCstat = (owner != NULL) ? owner->cstat : 0;
    s16 hitSector, hitWall, hitSprite;
    s32 hitX, hitY, hitZ;

    if ((fromSector < 0) || ((dx == 0) && (dy == 0)))
        return -1;

    spr->cstat = cstat & ~CSTAT_SOLID;
    if (owner != NULL)
        owner->cstat = ownerCstat & ~CSTAT_SOLID;
    hitScan(fromX, fromY, fromZ, fromSector, dx, dy, dz, &hitSector, &hitWall, &hitSprite, &hitX, &hitY, &hitZ,
            CLIPMASK_HITSCAN);
    spr->cstat = cstat;
    if (owner != NULL)
        owner->cstat = ownerCstat;

    if ((hitSprite < 0) || (hitSprite == sprite) || (gpSprite[hitSprite].statnum != STAT_ENEMY) ||
        !(gpSprite[hitSprite].cstat & CSTAT_MODEL))
        return -1;
    if (!is_within(fromX, dx, hitX, SLACK_LENGTH) || !is_within(fromY, dy, hitY, SLACK_LENGTH) ||
        !is_within(fromZ, dz, hitZ, SLACK_LENGTH * HEIGHT_PER_LENGTH))
        return -1;

    setSprite(sprite, hitX, hitY, hitZ);
    return hitSprite;
}
