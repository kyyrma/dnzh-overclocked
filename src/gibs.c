#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/41940.h"
#include "code0/8EFE0.h"
#include "code0/audio.h"
#include "code0/code0.h"

#include "bloodstains.h"
#include "corpse.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "pixelarc.h"
#include "player_state.h"
#include "port.h"
#include "port_random.h"
#include "posedbody.h"
#include "rigidbody.h"
#include "visible.h"
#include "weapon.h"
#include "gibs.h"

#define REST_HEIGHT          0x200
#define CLIP_RADIUS          64
#define BOUNCE_SPEED_DIVISOR 2
#define FLOOR_SPEED_DIVISOR  3
#define BOUNCE_Z_SPEED_MIN   0x300
#define REST_SPRITES_MAX     2000
#define REST_FADE_PER_TICK   4
#define FREE_SPRITES_MIN     400
#define RANK_UNSEEN          (1 << 30)
#define RANK_PER_CLASS       (1 << 28)

#define FLESH_Z_SPEED_MIN   1500
#define FLESH_Z_SPEED_SPAN  900
#define FLESH_XY_SPEED_MIN  6
#define FLESH_XY_SPEED_SPAN 50
#define SPIN_PERCENT        40

#define PART_LAUNCH_PERCENT  120
#define SHARD_LAUNCH_PERCENT 50

#define PUFF_ONE_TICK_IN       8
#define PUFFS_PER_TICK_MAX     8
#define PUFF_Z_ABOVE_FLOOR_MIN 0x200

#define SFX_SQUISH_FIRST 538
#define SFX_SQUISH_COUNT 3

#define EGG_BLOOD_SPLATS    2
#define EGG_BROODLING_PARTS 4

#define REST_Z_ABOVE_FLOOR(spr) SPRITE_ZVEL(spr)

/* Release unseen sectors' sprites first, then prefer higher classes and more distant sprites. */
enum { RELEASE_POOL_LAST, RELEASE_GIB, RELEASE_DEBRIS_FIRST };

static const GibType sGibTypes[] = {
    { ENFORCER_PARTS_FIRST, PIG_PARTS_LAST, GIBS_FLESH | GIBS_PUFF_TRAIL },
    { ZOMBIE_PARTS_FIRST, ZOMBIE_PARTS_LAST, GIBS_FLESH | GIBS_HALF_PIXEL_BLOOD },
    { BROOD_PARTS_FIRST, BROOD_PARTS_LAST, GIBS_FLESH | GIBS_PUFF_TRAIL },
    { CHIMERA_PARTS_FIRST, BODY_PARTS_LAST, GIBS_FLESH | GIBS_PUFF_TRAIL },
    { MEAT_CHUNK_FIRST, MEAT_CHUNK_LAST, GIBS_FLESH | GIBS_PUFF_TRAIL },
    { CACTUS_PARTS_FIRST, CACTUS_PARTS_LAST, 0, PART_LAUNCH_PERCENT },
    { GIB_FIRE, GIB_FIRE, 0, PART_LAUNCH_PERCENT },
    { CHIP_FINE, CHIP_FINE, 0, SHARD_LAUNCH_PERCENT },
    { WRECKAGE_PARTS_FIRST, WRECKAGE_PARTS_LAST, 0, SHARD_LAUNCH_PERCENT },
    { PROP_DEBRIS_FIRST, PROP_DEBRIS_LAST, 0, SHARD_LAUNCH_PERCENT },
    { CHIPS_FIRST, CHIPS_LAST, 0, SHARD_LAUNCH_PERCENT },
};

const s16 gGibsInFlightStats[GIBS_IN_FLIGHT_STAT_COUNT] = { STAT_GIBS, STAT_FLYING_GIB };
static const s16 sAtRestStats[] = { GIBS_AT_REST_STATS };

static s16 sLastThrown = -1;

static bool is_blood_gib(s16 picnum)
{
    return (picnum == GIB_BLOOD_RED) || (picnum == GIB_BLOOD_GREEN);
}

static void ride_floors(void)
{
    s32 i;
    s16 sprite;

    for (i = 0; i < ARRAY_COUNT(sAtRestStats); i++)
        for (sprite = gHeadSpriteStat[sAtRestStats[i]]; sprite >= 0; sprite = gNextSpriteStat[sprite])
        {
            SpriteType *spr = &gpSprite[sprite];

            if ((spr->sectnum < 0) || ((spr->cstat & CSTAT_FACING_MASK) == CSTAT_FACING_WALL))
                continue;
            if (bloodstains_is_on_ceiling(spr))
                spr->z = getCeilzOfSlope(spr->sectnum, spr->x, spr->y);
            else
                spr->z = getFlorzOfSlope(spr->sectnum, spr->x, spr->y) - REST_Z_ABOVE_FLOOR(spr);
        }
}

static void put_at_rest(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];

    gibs_uncount_effect(sprite);
    REST_Z_ABOVE_FLOOR(spr) =
        (spr->sectnum >= 0) ? clamp_s16(getFlorzOfSlope(spr->sectnum, spr->x, spr->y) - spr->z) : 0;
    changeSpriteStat(sprite, STAT_AT_REST);
}

static s32 rank_release(const SpriteType *spr, s32 class)
{
    s32 player;
    s32 distance = RANK_PER_CLASS - 1;

    for (player = 0; player < gPlayerCount; player++)
        distance = MIN(distance, klabs(gPlayer[player].xpos - spr->x) + klabs(gPlayer[player].ypos - spr->y));
    return (visible_is_sector_seen(spr->sectnum) ? 0 : RANK_UNSEEN) + (class * RANK_PER_CLASS) + distance;
}

static s32 release_class(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];

    if (!(spr->cstat & CSTAT_MODEL))
        return RELEASE_POOL_LAST;
    return bloodstains_is_body_part(spr->picnum) ? RELEASE_GIB : RELEASE_DEBRIS_FIRST;
}

static void puff_in_flight(void)
{
    s32 left = PUFFS_PER_TICK_MAX;
    s32 i;
    s16 sprite;

    if (!configGibbing || !bloodstains_is_shown())
        return;

    for (i = 0; i < ARRAY_COUNT(gGibsInFlightStats); i++)
        for (sprite = gHeadSpriteStat[gGibsInFlightStats[i]]; (sprite >= 0) && (left > 0);
             sprite = gNextSpriteStat[sprite])
        {
            const SpriteType *spr = &gpSprite[sprite];
            const GibType *type = gibs_find_type(spr->picnum);
            bool flying =
                (gGibsInFlightStats[i] == STAT_FLYING_GIB) ? rigidbody_is_in_flight(sprite) : (SPRITE_XVEL(spr) > 0);

            if ((type == NULL) || !(type->flags & GIBS_PUFF_TRAIL) || !flying || (spr->sectnum < 0) ||
                (spr->z >= (getFlorzOfSlope(spr->sectnum, spr->x, spr->y) - PUFF_Z_ABOVE_FLOOR_MIN)) ||
                (port_random_below(PUFF_ONE_TICK_IN) != 0))
                continue;

            spawnEffect(spr->x, spr->y, spr->z, spr->sectnum, EFFECT_BLOOD_PUFF,
                        bloodstains_get_gib_colour(spr->picnum));
            left--;
        }
}

static s32 fade_released(void)
{
    s16 sprite, next;
    s32 fading = 0;

    for (sprite = gHeadSpriteStat[STAT_FADING]; sprite >= 0; sprite = next)
    {
        next = gNextSpriteStat[sprite];
        SPRITE_EXT_FADE(&gSpriteExt[sprite]) += REST_FADE_PER_TICK;
        if (SPRITE_EXT_FADE(&gSpriteExt[sprite]) >= SPRITE_FADED)
            deleteActor(sprite);
        else
            fading++;
    }
    return fading;
}

static void release_rest(void)
{
    s16 sprite;
    s32 resting = 0;
    s32 fading, spare;

    fading = fade_released();
    for (sprite = gHeadSpriteStat[STAT_AT_REST]; sprite >= 0; sprite = gNextSpriteStat[sprite])
        resting++;
    /* effects are short lived, so the sprites they hold count as spare */
    spare = MAXSPRITES - gSpritesInUse + fading + gEffectSpriteCount;
    if ((resting == 0) || ((resting <= REST_SPRITES_MAX) && (spare >= FREE_SPRITES_MIN)))
        return;

    sprite = gibs_pick_release(STAT_AT_REST, NULL, release_class);
    bloodstains_leave_gib_pool(sprite);
    changeSpriteStat(sprite, STAT_FADING);
}

static void spawn_body_gibs(SpriteType *spr, s32 bodyType, s32 count)
{
    const BodyGibs *gibs = &gpBodyGibPicnums[bodyType];
    const s16 chunks[] = { BODY_GIBS_PICNUM1(gibs), BODY_GIBS_PICNUM2(gibs), BODY_GIBS_PICNUM3(gibs),
                           BODY_GIBS_PICNUM4(gibs) };
    s32 i;

    for (i = 0; i < count; i++)
        spawnGibs(spr, chunks[i % ARRAY_COUNT(chunks)], 1, 0);
}

const GibType *gibs_find_type(s16 picnum)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sGibTypes); i++)
        if ((picnum >= sGibTypes[i].first) && (picnum <= sGibTypes[i].last))
            return &sGibTypes[i];
    return NULL;
}

void gibs_tick(void)
{
    release_rest();
    puff_in_flight();
    ride_floors();
}

void gibs_on_thrown(s16 piece, const SpriteType *from)
{
    const GibType *type;
    SpriteType *spr;
    Actor *actor;

    if ((piece < 0) || (piece >= MAXSPRITES))
        return;
    spr = &gpSprite[piece];
    actor = sprite_actor(piece);
    sLastThrown = piece;
    if (configGibbing)
        pixelarc_start_trail(piece);

    if (spr->statnum == STAT_GIBS)
    {
        /* from is not always one of gpSprite: the debris hook passes NULL */
        if ((from >= gpSprite) && (from < &gpSprite[MAXSPRITES]))
        {
            s16 body = (s16)(from - gpSprite);

            posedbody_place_gib(piece, body);
            if (corpse_is_pool_owed(body) && (actor != NULL) && is_blood_gib(spr->picnum))
                actor->flag |= ACTOR_GIB_LEAVES_NO_POOL;
        }
        if (configGibbing && (actor != NULL))
        {
            GIB_PITCH_SPIN(actor) = (GIB_PITCH_SPIN(actor) * SPIN_PERCENT) / 100;
            GIB_ROLL_SPIN(actor) = (GIB_ROLL_SPIN(actor) * SPIN_PERCENT) / 100;
        }
        type = configGibbing ? gibs_find_type(spr->picnum) : NULL;
        if ((type != NULL) && (type->flags & GIBS_FLESH))
        {
            SPRITE_XVEL(spr) = (s16)(FLESH_XY_SPEED_MIN + port_random_below(FLESH_XY_SPEED_SPAN));
            SPRITE_ZVEL(spr) = -(s16)(FLESH_Z_SPEED_MIN + port_random_below(FLESH_Z_SPEED_SPAN));
        }
        else if (type != NULL)
        {
            SPRITE_XVEL(spr) = (s16)CLAMP((SPRITE_XVEL(spr) * type->launchPercent) / 100, 1, INT16_MAX);
            SPRITE_ZVEL(spr) = clamp_s16((SPRITE_ZVEL(spr) * type->launchPercent) / 100);
        }
    }
    rigidbody_take(piece);
}

s16 gibs_throw_one(SpriteType *from, s16 picnum)
{
    sLastThrown = -1;
    spawnGibs(from, picnum, 1, 0);
    return sLastThrown;
}

void gibs_move(s16 sprite, s32 dx, s32 dy)
{
    SpriteType *spr = &gpSprite[sprite];
    s32 z = spr->z - GIBS_CLIP_Z_ABOVE_ORIGIN;
    s16 sector = spr->sectnum;
    s32 hit, ceilz, florz;

    if (!configGibbing || (sector < 0))
    {
        spr->x += dx;
        spr->y += dy;
        return;
    }

    hit = clipMove(&spr->x, &spr->y, &z, &sector, dx * (1 << CLIP_MOVE_SHIFT), dy * (1 << CLIP_MOVE_SHIFT), CLIP_RADIUS,
                   GIBS_CLIP_HEADROOM, GIBS_CLIP_HEADROOM, CLIP_WALLS);
    if (((hit & CLIP_HIT_KIND) == CLIP_HIT_WALL) && is_blood_gib(spr->picnum))
    {
        bloodstains_splat_wall(sprite, (s16)(hit & CLIP_HIT_INDEX));
        spr->xrepeat = 0;
        sprite_enter_sector(sprite, sector);
        return;
    }
    if ((hit & CLIP_HIT_KIND) == CLIP_HIT_WALL)
    {
        const WallType *wall = &gpWall[hit & CLIP_HIT_INDEX];
        s32 along = getAngle(gpWall[wall->point2].x - wall->x, gpWall[wall->point2].y - wall->y);

        spr->ang = ((2 * along) - spr->ang) & ANGLE_MASK;
        SPRITE_XVEL(spr) /= BOUNCE_SPEED_DIVISOR;
    }
    sprite_enter_sector(sprite, sector);

    getzsOfSlope(spr->sectnum, spr->x, spr->y, &ceilz, &florz);
    if ((SPRITE_ZVEL(spr) < 0) && !(gpSector[spr->sectnum].ceilingstat & CEILINGSTAT_SKY) &&
        ((spr->z + SPRITE_ZVEL(spr)) < (ceilz + GIBS_CLIP_HEADROOM)))
        SPRITE_ZVEL(spr) = -SPRITE_ZVEL(spr) / BOUNCE_SPEED_DIVISOR;
}

bool gibs_try_bounce_off_floor(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];

    if (!configGibbing || !(spr->cstat & CSTAT_MODEL) || (spr->sectnum < 0) ||
        (SPRITE_ZVEL(spr) < BOUNCE_Z_SPEED_MIN) || (SECTOR_LOTAG(&gpSector[spr->sectnum]) == SECTOR_WATER))
        return false;

    spr->z = getFlorzOfSlope(spr->sectnum, spr->x, spr->y) - REST_HEIGHT - 1;
    SPRITE_ZVEL(spr) = -SPRITE_ZVEL(spr) / FLOOR_SPEED_DIVISOR;
    SPRITE_XVEL(spr) /= BOUNCE_SPEED_DIVISOR;
    return true;
}

bool gibs_try_land_flying(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Actor *actor = sprite_actor(sprite);
    bool pools;

    if (!configPersistentGibs || (spr->xrepeat == 0) || (spr->sectnum < 0))
        return false;

    if (is_blood_gib(spr->picnum))
    {
        pools = !((actor != NULL) && (actor->flag & ACTOR_GIB_LEAVES_NO_POOL));
        bloodstains_land(sprite, pools);
        return false;
    }

    if (!(spr->cstat & CSTAT_MODEL) || (spr->cstat & CSTAT_INVISIBLE) || (spr->picnum == GIB_SPECIAL) ||
        (spr->picnum == GIB_FIRE))
        return false;

    bloodstains_leave_gib_pool(sprite);
    put_at_rest(sprite);
    return true;
}

void gibs_land_body(s16 sprite)
{
    if ((gpSprite[sprite].sectnum >= 0) && (SECTOR_LOTAG(&gpSector[gpSprite[sprite].sectnum]) != SECTOR_WATER))
        bloodstains_leave_gib_pool(sprite);
    put_at_rest(sprite);
}

bool gibs_try_keep_effect(s16 sprite)
{
    if (!configPersistentGibs)
        return false;

    put_at_rest(sprite);
    return true;
}

bool gibs_try_drop_debris(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];
    s16 sector = spr->sectnum;
    s32 florz;

    if (!configPersistentGibs || !(spr->cstat & CSTAT_MODEL) || (sector < 0))
        return false;

    updateSector(spr->x, spr->y, &sector);
    sprite_enter_sector(sprite, sector);

    florz = getFlorzOfSlope(spr->sectnum, spr->x, spr->y);
    if (spr->z < florz)
        return true;

    spr->z = florz;
    if (SECTOR_LOTAG(&gpSector[spr->sectnum]) == SECTOR_WATER)
        deleteActor(sprite);
    else
        put_at_rest(sprite);
    return true;
}

/* it leaves STAT_EFFECT, so the game's effect cap must stop counting it */
void gibs_uncount_effect(s16 sprite)
{
    if (gpSprite[sprite].statnum == STAT_EFFECT)
        gEffectSpriteCount = CLAMP_MIN(gEffectSpriteCount - 1, 0);
}

s16 gibs_pick_release(s16 stat, bool (*counts)(s16 sprite), s32 (*classOf)(s16 sprite))
{
    s16 sprite;
    s16 chosen = -1;
    s32 rank;
    s32 highest = -1;

    for (sprite = gHeadSpriteStat[stat]; sprite >= 0; sprite = gNextSpriteStat[sprite])
    {
        if ((counts != NULL) && !counts(sprite))
            continue;

        rank = rank_release(&gpSprite[sprite], (classOf != NULL) ? classOf(sprite) : 0);
        if (rank > highest)
        {
            highest = rank;
            chosen = sprite;
        }
    }
    return chosen;
}

bool gibs_is_bmf_burst(s32 damageType)
{
    return configOverclockedBmfDeath && (damageType == WEAPON_THUNDERSTRIKE);
}

bool gibs_is_burst(s32 damageType)
{
    switch (damageType)
    {
    case WEAPON_GRENADE_LAUNCHER:
    case WEAPON_PIPEBOMB:
    case WEAPON_DYNAMITE:
    case WEAPON_BOMB:
    case WEAPON_TRIPBOMB:
    case WEAPON_HAVOC:
    case WEAPON_HAVOC_HEATSEEKERS:
    case 32:
    case 37: /* the tank's shot */
        return true;
    default:
        return gibs_is_bmf_burst(damageType);
    }
}

void gibs_squish(s16 sprite)
{
    playSfxAtSprite(SFX_SQUISH_FIRST + (configGibbing ? (krand() % SFX_SQUISH_COUNT) : 0), sprite);
}

void gibs_throw_green_chunks(s16 sprite, s32 count)
{
    const Actor *actor = sprite_actor(sprite);

    if (!configGibbing)
    {
        spawnGibs(&gpSprite[sprite], MEAT_CHUNK_FIRST, count, 0);
        return;
    }
    if ((actor != NULL) && (ACTOR_TYPE(actor) == BODY_BROODLING))
        return;
    spawn_body_gibs(&gpSprite[sprite], BODY_BROODMOTHER, count);
}

void gibs_on_egg_burst(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];
    Actor *actor = sprite_actor(sprite);

    if (!configGibbing || (spr->picnum != SPOREEGGS) || (actor == NULL) || (actor->flag & ACTOR_EGG_BURST))
        return;

    actor->flag |= ACTOR_EGG_BURST;
    spawnGibs(spr, GIB_BLOOD_GREEN, EGG_BLOOD_SPLATS, 0);
    spawn_body_gibs(spr, BODY_BROODLING, EGG_BROODLING_PARTS);
}
