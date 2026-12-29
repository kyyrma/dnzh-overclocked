#include "snapshot_sections.h"

#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/41940.h"
#include "code0/8EFE0.h"
#include "code0/9410.h"
#include "code0/code0.h"
#include "static/mapinfo.h"
#include "static/11B300.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "gibs.h"
#include "mist.h"
#include "player_state.h"
#include "port.h"
#include "port_random.h"
#include "rigidbody.h"
#include "weapon.h"
#include "bloodstains.h"

#define POOL_SIZE_FULL           64
#define POOL_WIDTH_FULL          640
#define POOL_SPACING             1024
#define POOL_SAME_FLOOR_Z        0x1000
#define POOL_GROWTH_PER_TICK     1 /* the game's own, up to POOL_SIZE_FULL, added after hurry_pools */
#define POOL_HURRIED_TICKS       12
#define POOLS_HURRIED_MAX        16
#define BODY_WIDTH_FOR_FULL_POOL 600
#define BODY_WIDTH_UNKNOWN       1052
#define MIST_PERCENT_OF_BODY     75

#define BLOOD_SPURT_POOL_ONE_IN  2
#define BLOOD_SPURT_POOL_SPACING 192

#define WALL_BLOOD_MARK          1
#define WALL_BLOOD_SPACING       160
#define WALL_BLOOD_SAME_HEIGHT   0x800
#define WALL_BLOOD_OFF_WALL      2
#define WALL_DRIP_TILE           5749
#define WALL_DRIP_REPEAT         32
#define WALL_DRIP_SLIDE_TICKS    240
#define WALL_DRIP_SLIDE_PER_TICK 16
#define CEILING_BLOOD_MARK       1
#define CEILING_SPLAT_REPEAT     32
#define Z_PER_TEXEL_PER_REPEAT   4

#define POOL_SIZE(spr) SPRITE_XVEL(spr)
#define DRIP_AGE(spr)  SPRITE_XVEL(spr)

typedef struct {
    s16 pool;
    s16 ticksLeft;
} HurriedPool;

static const s16 sGreenBlooded[] = { BODY_CHIMERA, BODY_BROODLING, BODY_PARAPSYCHE, BODY_BROODMOTHER };
static const s16 sPoolStats[] = { STAT_EFFECT, GIBS_AT_REST_STATS };

static HurriedPool sHurried[POOLS_HURRIED_MAX];
static bool sSpawningUncheckedPool;

static s32 body_type_of_gib(s16 picnum)
{
    s32 bodyType;

    for (bodyType = 0; bodyType < BODY_TYPES; bodyType++)
    {
        const BodyGibs *gibs = &gpBodyGibPicnums[bodyType];

        if ((BODY_GIBS_PICNUM1(gibs) != -1) &&
            ((picnum == BODY_GIBS_PICNUM1(gibs)) || (picnum == BODY_GIBS_PICNUM2(gibs)) ||
             (picnum == BODY_GIBS_PICNUM3(gibs)) || (picnum == BODY_GIBS_PICNUM4(gibs))))
            return bodyType;
    }
    return -1;
}

/* Skip the spacing check inside spawnEffect for exempt pools and pools already checked at a wider spacing. */
static s32 spawn_pool(s32 x, s32 y, s32 z, s16 sector, bool green, bool evenBesideAnother)
{
    s32 pool;

    sSpawningUncheckedPool = evenBesideAnother;
    pool = spawnEffect(x, y, z, sector, green ? EFFECT_POOL_GREEN : EFFECT_POOL_RED, 0);
    sSpawningUncheckedPool = false;
    return pool;
}

static bool is_blood_pool(const SpriteType *spr)
{
    return (spr->picnum == TILE_POOL) &&
           ((SPRITE_OWNER(spr) == EFFECT_POOL_RED) || (SPRITE_OWNER(spr) == EFFECT_POOL_GREEN));
}

static void hurry_pool(s32 pool)
{
    s32 i;
    s32 slot = 0;

    if (pool < 0)
        return;
    for (i = 1; i < ARRAY_COUNT(sHurried); i++)
        if (sHurried[i].ticksLeft < sHurried[slot].ticksLeft)
            slot = i;
    sHurried[slot].pool = (s16)pool;
    sHurried[slot].ticksLeft = POOL_HURRIED_TICKS;
}

static void hurry_pools(void)
{
    s32 i, size;

    for (i = 0; i < ARRAY_COUNT(sHurried); i++)
    {
        SpriteType *pool = &gpSprite[sHurried[i].pool];

        if (sHurried[i].ticksLeft <= 0)
            continue;
        if ((pool->statnum != STAT_EFFECT) || !is_blood_pool(pool) || (POOL_SIZE(pool) >= POOL_SIZE_FULL))
        {
            sHurried[i].ticksLeft = 0;
            continue;
        }

        size = POOL_SIZE(pool) + ((POOL_SIZE_FULL - POOL_SIZE(pool)) / sHurried[i].ticksLeft);
        POOL_SIZE(pool) = (s16)CLAMP_MAX(MAX(size - POOL_GROWTH_PER_TICK, POOL_SIZE(pool)), POOL_SIZE_FULL);
        sHurried[i].ticksLeft--;
    }
}

static bool pool_within(s32 x, s32 y, s32 spacing, const s32 *sameFloorZ)
{
    s32 i;
    s16 other;

    for (i = 0; i < ARRAY_COUNT(sPoolStats); i++)
        for (other = gHeadSpriteStat[sPoolStats[i]]; other >= 0; other = gNextSpriteStat[other])
        {
            const SpriteType *pool = &gpSprite[other];

            if (is_blood_pool(pool) && (klabs(pool->x - x) + klabs(pool->y - y) < spacing) &&
                (SPRITE_EXTRA(pool) != CEILING_BLOOD_MARK) &&
                ((sameFloorZ == NULL) || (klabs(pool->z - *sameFloorZ) < POOL_SAME_FLOOR_Z)))
                return true;
        }
    return false;
}

static bool splat_within(s32 x, s32 y, s32 z, s32 spacing, bool onWall)
{
    s32 i;
    s16 other;

    for (i = 0; i < ARRAY_COUNT(sPoolStats); i++)
        for (other = gHeadSpriteStat[sPoolStats[i]]; other >= 0; other = gNextSpriteStat[other])
        {
            const SpriteType *splat = &gpSprite[other];
            bool same = onWall ? (SPRITE_OWNER(splat) == EFFECT_WALL_DRIP) : bloodstains_is_on_ceiling(splat);

            if (same && ((klabs(splat->x - x) + klabs(splat->y - y)) < spacing) &&
                (klabs(splat->z - z) < WALL_BLOOD_SAME_HEIGHT))
                return true;
        }
    return false;
}

static s32 body_width(const SpriteType *spr)
{
    const ModelInfo *model = prop_model(spr->picnum);
    s32 width;

    if (!(spr->cstat & CSTAT_MODEL) || (model == NULL))
        return BODY_WIDTH_UNKNOWN;
    width = MAX(model->xmax - model->xmin, MAX(model->ymax - model->ymin, model->zmax - model->zmin));
    width = (width * spr->xrepeat * (s32)XY_PER_UNIT) / XREPEAT_FULL_SIZE;
    return (width > 0) ? width : BODY_WIDTH_UNKNOWN;
}

static s32 drip_half_height(s32 picnum, s32 yrepeat)
{
    return (gpTileInfo[getTileId(picnum)].sizey * yrepeat * Z_PER_TEXEL_PER_REPEAT) / 2;
}

static bool may_splat(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];

    return bloodstains_is_shown() && (spr->sectnum >= 0) && (SECTOR_LOTAG(&gpSector[spr->sectnum]) != SECTOR_WATER);
}

void bloodstains_load_map(void)
{
    memset(sHurried, 0, sizeof(sHurried));
}

void bloodstains_tick(void)
{
    s16 sprite;

    /* A moving door can bring both planes to the same height. Keep each stain
       on its original plane before flying parts check for nearby splats. */
    for (sprite = gHeadSpriteStat[STAT_EFFECT]; sprite >= 0; sprite = gNextSpriteStat[sprite])
    {
        SpriteType *pool = &gpSprite[sprite];

        if (!is_blood_pool(pool) || (pool->sectnum < 0))
            continue;
        if (SPRITE_EXTRA(pool) == CEILING_BLOOD_MARK)
            pool->z = getCeilzOfSlope(pool->sectnum, pool->x, pool->y);
        else
            pool->z = getFlorzOfSlope(pool->sectnum, pool->x, pool->y);
    }
    hurry_pools();
}

/* the game kills Brainstorm's enemies as ghosts and trails their gibs without blood */
bool bloodstains_is_shown(void)
{
    return gMapNum != MAP_BRAINSTORM;
}

bool bloodstains_is_body_green(s32 bodyType)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sGreenBlooded); i++)
        if (bodyType == sGreenBlooded[i])
            return true;
    return false;
}

s32 bloodstains_get_gib_colour(s16 picnum)
{
    return bloodstains_is_gib_green(picnum) ? BLOOD_COLOUR_GREEN : BLOOD_COLOUR_RED;
}

bool bloodstains_is_gib_green(s16 picnum)
{
    return (picnum == GIB_BLOOD_GREEN) || bloodstains_is_body_green(body_type_of_gib(picnum));
}

bool bloodstains_is_body_part(s16 picnum)
{
    return ((picnum >= MEAT_CHUNK_FIRST) && (picnum <= MEAT_CHUNK_LAST)) || (body_type_of_gib(picnum) >= 0);
}

s32 bloodstains_spill_pool(s16 sprite, bool evenBesideAnother)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Actor *actor = sprite_actor(sprite);
    bool green = bloodstains_is_body_green(ACTOR_TYPE(actor));

    if (!green && (!bloodstains_is_shown() || (ACTOR_DAMAGE_TYPE(actor) == WEAPON_GAS_LAUNCHER)))
        return -1;
    return spawn_pool(spr->x, spr->y, spr->z, spr->sectnum, green, evenBesideAnother);
}

void bloodstains_spill_spaced_pool(s16 sprite)
{
    /* POOL_SPACING already excludes every floor pool within POOL_WIDTH_FULL. */
    if (!pool_within(gpSprite[sprite].x, gpSprite[sprite].y, POOL_SPACING, NULL))
        bloodstains_spill_pool(sprite, true);
}

void bloodstains_on_body_gibbed(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Actor *actor = sprite_actor(sprite);
    bool green;
    s32 width;

    if (!configGibbing)
        return;

    green = (actor != NULL) && bloodstains_is_body_green(ACTOR_TYPE(actor));
    width = (body_width(spr) * MIST_PERCENT_OF_BODY) / 100;
    mist_spawn(MIST_BURSTING, green ? MIST_GREEN : MIST_MAROON, spr->x, spr->y,
               spr->z - ((width * HEIGHT_PER_LENGTH) / 2), spr->sectnum, width, MIST_BLOOD_TICKS);
    if (actor != NULL)
        hurry_pool(bloodstains_spill_pool(sprite, true));
}

void bloodstains_land(s16 sprite, bool mayPool)
{
    const SpriteType *spr = &gpSprite[sprite];

    if (mayPool && bloodstains_is_shown() && (port_random_below(BLOOD_SPURT_POOL_ONE_IN) == 0) &&
        !pool_within(spr->x, spr->y, BLOOD_SPURT_POOL_SPACING, NULL))
        spawn_pool(spr->x, spr->y, spr->z, spr->sectnum, spr->picnum != GIB_BLOOD_RED, false);
}

void bloodstains_leave_gib_pool(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    s32 bodyType = body_type_of_gib(spr->picnum);
    s32 pool, size;

    if ((bodyType < 0) || !bloodstains_is_shown() || pool_within(spr->x, spr->y, POOL_SPACING, NULL))
        return;

    pool = spawn_pool(spr->x, spr->y, spr->z, spr->sectnum, bloodstains_is_body_green(bodyType), true);
    if (pool < 0)
        return;

    size = CLAMP_MAX((rigidbody_get_width(sprite) * POOL_SIZE_FULL) / BODY_WIDTH_FOR_FULL_POOL, POOL_SIZE_FULL);
    POOL_SIZE(&gpSprite[pool]) = (s16)size;
    gpSprite[pool].xrepeat = gpSprite[pool].yrepeat = (u8)size;
}

void bloodstains_splat_wall(s16 sprite, s16 wallnum)
{
    const SpriteType *spr = &gpSprite[sprite];
    const WallType *from = &gpWall[wallnum];
    const WallType *to = &gpWall[from->point2];
    f32 dx = to->x - from->x;
    f32 dy = to->y - from->y;
    f32 lengthSquared = (dx * dx) + (dy * dy);
    f32 along, ax, ay, ox, oy, off;
    s32 x, y, z, ceilz, florz, half;
    s16 sector = spr->sectnum;
    s32 drip;

    if (!may_splat(sprite) || (lengthSquared == 0.0f))
        return;

    along = CLAMP((((spr->x - from->x) * dx) + ((spr->y - from->y) * dy)) / lengthSquared, 0.0f, 1.0f);
    ax = from->x + (dx * along);
    ay = from->y + (dy * along);
    ox = spr->x - ax;
    oy = spr->y - ay;
    off = sqrtf((ox * ox) + (oy * oy));
    if (off == 0.0f)
        return;
    x = lroundf(ax + ((ox / off) * WALL_BLOOD_OFF_WALL));
    y = lroundf(ay + ((oy / off) * WALL_BLOOD_OFF_WALL));
    z = spr->z - GIBS_CLIP_Z_ABOVE_ORIGIN;

    updateSector(x, y, &sector);
    if (sector < 0)
        return;

    getzsOfSlope(sector, x, y, &ceilz, &florz);
    if (from->nextsector >= 0)
        ceilz = MAX(ceilz, getFlorzOfSlope(from->nextsector, x, y));
    half = drip_half_height(WALL_DRIP_TILE, WALL_DRIP_REPEAT);
    if (((florz - ceilz) < (2 * half)) || (z < (ceilz - half)))
        return;
    z = CLAMP(z, ceilz + half, florz - half);
    if (splat_within(x, y, z, WALL_BLOOD_SPACING, true))
        return;

    drip = spawnEffect(x, y, z, sector, EFFECT_WALL_DRIP, bloodstains_get_gib_colour(spr->picnum));
    if (drip < 0)
        return;
    setSprite(drip, x, y, z);
    gpSprite[drip].ang = (getAngle(lroundf(dx), lroundf(dy)) + ANGLE_QUARTER_TURN) & ANGLE_MASK;
    SPRITE_EXTRA(&gpSprite[drip]) = WALL_BLOOD_MARK;
}

void bloodstains_splat_ceiling(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    s32 pool, ceilz, florz;

    if (!may_splat(sprite))
        return;
    if (gpSector[spr->sectnum].ceilingstat & CEILINGSTAT_SKY)
        return;
    getzsOfSlope(spr->sectnum, spr->x, spr->y, &ceilz, &florz);
    if (ceilz >= florz)
        return;
    if (splat_within(spr->x, spr->y, ceilz, BLOOD_SPURT_POOL_SPACING, false))
        return;

    pool = spawn_pool(spr->x, spr->y, ceilz, spr->sectnum, bloodstains_is_gib_green(spr->picnum), true);
    if (pool < 0)
        return;
    setSprite(pool, spr->x, spr->y, ceilz);
    SPRITE_EXTRA(&gpSprite[pool]) = CEILING_BLOOD_MARK;
    POOL_SIZE(&gpSprite[pool]) = CEILING_SPLAT_REPEAT;
    gpSprite[pool].xrepeat = gpSprite[pool].yrepeat = CEILING_SPLAT_REPEAT;
}

bool bloodstains_try_settle_wall_drip(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];

    if ((SPRITE_EXTRA(spr) != WALL_BLOOD_MARK) ||
        ((DRIP_AGE(spr) < WALL_DRIP_SLIDE_TICKS) && (spr->sectnum >= 0) &&
         ((spr->z + drip_half_height(spr->picnum, spr->yrepeat) + WALL_DRIP_SLIDE_PER_TICK) <
          getFlorzOfSlope(spr->sectnum, spr->x, spr->y))))
        return false;

    DRIP_AGE(spr) = MAX(DRIP_AGE(spr), WALL_DRIP_SLIDE_TICKS);
    return gibs_try_keep_effect(sprite);
}

bool bloodstains_is_on_ceiling(const SpriteType *spr)
{
    return is_blood_pool(spr) && (SPRITE_EXTRA(spr) == CEILING_BLOOD_MARK);
}

bool bloodstains_has_pool_near(s32 x, s32 y, s32 sector)
{
    s32 florz;

    if (!configPersistentGibs || (sector < 0) || sSpawningUncheckedPool)
        return false;

    florz = getFlorzOfSlope(sector, x, y);
    return pool_within(x, y, POOL_WIDTH_FULL, &florz);
}
