#include "snapshot_sections.h"

#include <float.h>
#include <math.h>
#include <string.h>

#include "common.h"
#include "names.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/41940.h"
#include "code0/8EFE0.h"
#include "code0/code0.h"

#include "bloodstains.h"
#include "difficulty.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gibs.h"
#include "mathutil.h"
#include "player_state.h"
#include "port.h"
#include "pose.h"
#include "posedbody.h"
#include "duketalk.h"
#include "smooth.h"
#include "soldier.h"
#include "wounds.h"
#include "corpse.h"

#define CORPSE_PHASE_CHOOSING 0
#define CORPSE_PHASE_LYING    2
#define CORPSE_FADE_START     2

#define CORPSES_MAX                      48
#define CORPSE_SETTLE_TICKS_MAX          150
#define CORPSE_CLOCK_LIMIT_TICKS         30000
#define WEAPON_DROP_XY_FROM_BODY         384
#define LYING_BOX_HALF_LENGTH_PER_HEIGHT 0.5f
#define FALL_SIGHT_Z                     0x1000
#define CLIPMASK_HITSCAN_WALLS           (CLIPMASK_HITSCAN & 0xFFFF)
#define BLAST_SIGHT_Z_ABOVE_BODY         0x800
#define BLAST_SIGHT_Z_ABOVE_BLAST        0xC00

#define CORPSE_PHASE(spr) SPRITE_XVEL(spr)
#define CORPSE_CLOCK(spr) SPRITE_YVEL(spr)

#define RETURN_DELAY_TICKS (CORPSE_RETURN_SECONDS * TICKS_PER_SECOND)
#define RETURN_RETRY_TICKS (TICKS_PER_SECOND / 2)
#define TELEPORT_CLEARANCE 500 /* the game's minimum distance from a player in func_8004EB60 */
#define RETURN_ABOVE_FLOOR 0x200
#define ACTOR_SCRIPT_COPY  0x01000000
#define CSTAT_UNCOUNTED    8
#define ACTOR_FALLS        0x2

/* The clock starts on the lethal hit, before the death script changes the model or the sprite list. */
static u32 sReturnAt[MAXSPRITES];
static bool sReturned[MAXSPRITES];

void corpse_load_map(void)
{
    memset(sReturnAt, 0, sizeof(sReturnAt));
    memset(sReturned, 0, sizeof(sReturned));
}

void corpse_forget_sprite(s16 sprite)
{
    sReturnAt[sprite] = 0;
    sReturned[sprite] = false;
}

bool corpse_has_returned(s16 sprite)
{
    return sReturned[sprite];
}

bool corpse_will_return(s16 sprite)
{
    return sReturnAt[sprite] != 0;
}

/* DNZHGraphicsTweaks' ordinary enemies. Use the living model saved by wounds.c even after a headshot.
   Cyborgs, scripted copies and the rival Dukes have their own death or spawn rules. */
static bool can_return(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Actor *actor = sprite_actor(sprite);

    if ((actor == NULL) || (actor->flag & ACTOR_SCRIPT_COPY) || (SPRITE_STATE(spr) == 2) ||
        (gMapNum == MAP_BRAINSTORM) || ((gMapNum == MAP_UP_SHIP_CREEK) && (spr->hitag == KEY_HITAG_UP_SHIP_CREEK)) ||
        ((gMapNum == MAP_THE_RACK) && (spr->hitag == KEY_HITAG_THE_RACK)) ||
        ((gMapNum == MAP_ALIEN_MOTHER) &&
         ((spr->hitag == KEY_HITAG_ALIEN_MOTHER_A) || (spr->hitag == KEY_HITAG_ALIEN_MOTHER_B))))
        return false;

    switch (wounds_living_picnum(sprite))
    {
    case PARAPSYCHE:
        /* Palette 6 selects the 750 HP mission variant, including Whitechapel's target. */
        return SPRITE_PAL(spr) != 6;
    case CHIMERA:
    case ENFORCER:
    case ENFORCERCAPTAIN:
    case BATTLEENFORCER:
    case PIGCOP:
    case COWBOYGRUNT:
    case CAPITALISTPIG:
    case RIOTPIG:
    case SAVAGEGRUNT:
    case SOLDIERGRUNT:
    case SENTRYDRONE:
    case EXTERMINATIONDRONE:
    case AQUADRONE:
    case SPOREEGGS:
    case ZOMBIE1:
    case ZOMBIE2:
    case ZOMBIE3:
    case ZOMBIE4:
    case ZOMBIE5:
    case ZOMBIE6:
    case ZOMBIE7:
    case ROADHOG:
    case WARPIG:
        return true;
    default:
        return false;
    }
}

void corpse_on_death(s16 sprite)
{
    if (difficulty_enemies_respawn() && !corpse_will_return(sprite) && can_return(sprite))
        sReturnAt[sprite] = (u32)gGameTicks + RETURN_DELAY_TICKS;
}

enum {
    DEATH_FALL_ON_FACE_SLOW = 6,
    DEATH_THROWN_ON_BACK = 7,
    DEATH_THROWN_ON_BACK_2 = 8,
    DEATH_THROWN_ON_BACK_3 = 43,
    DEATH_FALL_FAR_ON_BACK_SLOW = 46,
    DEATH_FALL_ON_BACK_SLOW = 47,
    DEATH_ON_KNEES_THEN_FACE = 48,
    DEATH_SPIN_BACK_ON_FACE = 54,
    DEATH_SHOT_IN_THE_NUTS = 55,
    DEATH_STUMBLE_FAR_ON_FACE = 59,
    DEATH_CHOKING = 65,
    DEATH_FROM_THE_GROUND = 100,
};

static const s16 sQuickFalls[] = {
    DEATH_THROWN_ON_BACK,        DEATH_THROWN_ON_BACK_2,  DEATH_THROWN_ON_BACK_3,
    DEATH_FALL_FAR_ON_BACK_SLOW, DEATH_FALL_ON_BACK_SLOW, DEATH_SPIN_BACK_ON_FACE,
};

static const s16 sSoldierFalls[] = {
    DEATH_THROWN_ON_BACK,      DEATH_THROWN_ON_BACK_2,   DEATH_THROWN_ON_BACK_3,  DEATH_FALL_FAR_ON_BACK_SLOW,
    DEATH_FALL_ON_BACK_SLOW,   DEATH_ON_KNEES_THEN_FACE, DEATH_SPIN_BACK_ON_FACE, DEATH_SHOT_IN_THE_NUTS,
    DEATH_STUMBLE_FAR_ON_FACE, DEATH_CHOKING,            DEATH_FROM_THE_GROUND,
};

static bool take_owed(Actor *actor, u32 owed)
{
    if (!(actor->flag & owed))
        return false;
    actor->flag &= ~owed;
    return true;
}

static void body_offset(s16 sprite, f32 rootX, f32 rootY, s32 *x, s32 *y)
{
    f32 heading = ((gpSprite[sprite].ang + SPRITE_EXT_YAW(&gSpriteExt[sprite])) * RADIANS_PER_ANGLE) + (PI / 2);
    f32 scale = sprite_scale(&gpSprite[sprite]) * XY_PER_UNIT;

    *x = lroundf(((rootX * cosf(heading)) - (rootY * sinf(heading))) * scale);
    *y = lroundf(((rootX * sinf(heading)) + (rootY * cosf(heading))) * scale);
}

static f32 room_along(const SpriteType *spr, s32 x, s32 y, f32 length)
{
    s16 hitSector, hitWall, hitSprite;
    s32 hitX, hitY, hitZ;

    hitScan(spr->x, spr->y, spr->z - FALL_SIGHT_Z, spr->sectnum, lroundf((x / length) * SINE_ONE),
            lroundf((y / length) * SINE_ONE), 0, &hitSector, &hitWall, &hitSprite, &hitX, &hitY, &hitZ,
            CLIPMASK_HITSCAN_WALLS);
    if (hitWall < 0)
        return FLT_MAX;
    return sqrtf(((f32)(hitX - spr->x) * (hitX - spr->x)) + ((f32)(hitY - spr->y) * (hitY - spr->y)));
}

static bool has_room_for(s16 sprite, const ModelInfo *model, f32 rootX, f32 rootY)
{
    const SpriteType *spr = &gpSprite[sprite];
    f32 length, reach;
    s32 x, y;

    body_offset(sprite, rootX, rootY, &x, &y);
    length = sqrtf(((f32)x * x) + ((f32)y * y));
    if (length < 1.0f)
        return true;
    reach = length + ((model->zmax - model->zmin) * LYING_BOX_HALF_LENGTH_PER_HEIGHT * XY_PER_UNIT * sprite_scale(spr));
    return room_along(spr, x, y, length) >= reach;
}

static s32 quick_fall(s32 animation)
{
    s32 i;

    if ((animation == DEATH_FALL_ON_FACE_SLOW) || (animation == CORPSE_ANIMATION_SLUMP_FORWARD))
        return CORPSE_ANIMATION_SLUMP_FORWARD;
    for (i = 0; i < ARRAY_COUNT(sQuickFalls); i++)
        if (animation == sQuickFalls[i])
            return animation;
    return sQuickFalls[krand() % ARRAY_COUNT(sQuickFalls)];
}

static void fall_forward_instead(s16 sprite)
{
    Actor *actor = sprite_actor(sprite);
    s32 i;

    if ((actor == NULL) || (ACTOR_ANIMATION(actor) & ACTOR_ANIMATION_REQUESTED))
        return;
    for (i = 0; i < ARRAY_COUNT(sSoldierFalls); i++)
        if (ACTOR_ANIMATION(actor) == sSoldierFalls[i])
        {
            ACTOR_ANIMATION(actor) =
                (s16)(corpse_death_animation(sprite, DEATH_FALL_ON_FACE_SLOW) | ACTOR_ANIMATION_REQUESTED);
            return;
        }
}

/* A soldier can stagger back through a wall and roll forward again before the fall ends. */
static void fall_clear_of_walls(s16 sprite)
{
    const ModelInfo *model = prop_model(gpSprite[sprite].picnum);
    f32 rootX, rootY;

    if ((model == NULL) || !pose_has_started(sprite))
        return;
    if ((pose_get_root_farthest(sprite, &rootX, &rootY) && !has_room_for(sprite, model, rootX, rootY)) ||
        (pose_get_root_ahead(sprite, &rootX, &rootY) && !has_room_for(sprite, model, rootX, rootY)))
        fall_forward_instead(sprite);
}

static void follow_body(s16 sprite, Actor *actor)
{
    SpriteType *spr = &gpSprite[sprite];
    s16 sector = spr->sectnum;
    f32 rootX, rootY, length;
    s32 x, y;
    bool fromOrigin = !(actor->flag & ACTOR_BODY_FOLLOWED);

    pose_get_root_step(sprite, fromOrigin, &rootX, &rootY);
    actor->flag |= ACTOR_BODY_FOLLOWED;
    body_offset(sprite, rootX, rootY, &x, &y);
    length = sqrtf(((f32)x * x) + ((f32)y * y));
    if ((length < 1.0f) || (room_along(spr, x, y, length) <= length))
        return;

    if (fromOrigin)
        smooth_mark_teleported(sprite);

    spr->x += x;
    spr->y += y;
    updateSector(spr->x, spr->y, &sector);
    sprite_enter_sector(sprite, sector);
}

/* insertSprite puts a new sprite at the head of its stat list */
static void drop_weapon_at(s16 sprite, s32 x, s32 y)
{
    s16 newest = gHeadSpriteStat[STAT_PICKUP];
    s16 sector = gpSprite[sprite].sectnum;

    dropActorWeapon(sprite);
    if (gHeadSpriteStat[STAT_PICKUP] == newest)
        return;

    updateSector(x, y, &sector);
    if (sector >= 0)
        setSprite(gHeadSpriteStat[STAT_PICKUP], x, y, gpSprite[gHeadSpriteStat[STAT_PICKUP]].z);
}

static bool mark_owed(s16 sprite, u32 owed)
{
    Actor *actor = sprite_actor(sprite);

    if (!configPersistentCorpses || (actor == NULL))
        return false;

    actor->flag |= owed;
    return true;
}

static void pay_pool(s16 sprite, Actor *actor)
{
    if (take_owed(actor, ACTOR_POOL_OWED))
        bloodstains_spill_pool(sprite, false);
}

static bool is_ghostly(const SpriteType *spr)
{
    return (spr->cstat & CSTAT_PALETTE) && (SPRITE_PAL(spr) == PALETTE_GHOST);
}

static const Actor *kept_corpse(s16 sprite)
{
    if ((!configPersistentCorpses && !corpse_will_return(sprite)) || (gpSprite[sprite].statnum != STAT_CORPSE))
        return NULL;
    return sprite_actor(sprite);
}

static bool is_settled(s16 sprite)
{
    const Actor *actor = kept_corpse(sprite);

    return (actor != NULL) && (actor->flag & ACTOR_SETTLED);
}

static bool is_hittable(s16 sprite)
{
    const Actor *actor = kept_corpse(sprite);

    return (actor != NULL) && (actor->flag & ACTOR_HITTABLE) && (SPRITE_EXT_FADE(&gSpriteExt[sprite]) == 0);
}

static void gib_corpse(s16 sprite, s16 by)
{
    Actor *actor = sprite_actor(sprite);

    duketalk_on_gib(by);
    pay_pool(sprite, actor);
    gibActor(sprite);
    deleteActor(sprite);
}

static bool releasable(s16 sprite)
{
    return !corpse_will_return(sprite) && is_settled(sprite);
}

static void release_corpse(void)
{
    s16 sprite = gibs_pick_release(STAT_CORPSE, releasable, NULL);

    bloodstains_spill_spaced_pool(sprite);
    sprite_actor(sprite)->flag &= ~(ACTOR_SETTLED | ACTOR_HITTABLE);
    gpSprite[sprite].cstat &= ~CSTAT_HITSCAN;
    SPRITE_EXT_FADE(&gSpriteExt[sprite]) = CORPSE_FADE_START;
}

/* a body with no skeleton has no pose to take a box from, so a tall one that has settled is taken to lie flat */
static bool lay_box_flat(s16 sprite, ModelInfo *box)
{
    s16 height = box->zmax - box->zmin;
    s16 width = MAX(box->xmax - box->xmin, box->ymax - box->ymin);
    s16 reach = (s16)(height * LYING_BOX_HALF_LENGTH_PER_HEIGHT);

    if (!is_settled(sprite) || (height <= width))
        return false;

    box->xmin = box->ymin = -reach;
    box->xmax = box->ymax = reach;
    box->zmin = 0;
    box->zmax = width;
    return true;
}

/* getzRange can miss a body straddling its sample height, including another return this tick. */
static bool enemy_blocks_return(s16 stat, s32 x, s32 y, s32 floor, s32 radius, s32 height)
{
    s16 sprite;

    for (sprite = gHeadSpriteStat[stat]; sprite >= 0; sprite = gNextSpriteStat[sprite])
    {
        const SpriteType *other = &gpSprite[sprite];

        if ((other->cstat & CSTAT_BLOCKING) && (klabs(other->z - floor) < height) &&
            (klabs(other->x - x) + klabs(other->y - y) < radius + other->clipdist * 4))
            return true;
    }
    return false;
}

static bool return_enemy(s16 body)
{
    const SpriteType *spr = &gpSprite[body];
    s16 pic = wounds_living_picnum(body);
    const ModelInfo *model = prop_model(pic);
    s32 x = spr->x, y = spr->y, z = spr->z;
    s16 sector = spr->sectnum;
    s32 radius, height, ceiling, floor, ceilingHit, floorHit;
    s16 sprite, player;

    /* The game can defer only one teleport. Leave its slot alone and retry occupied positions later. */
    if ((model == NULL) || (gPendingTeleport >= 0) || (sector < 0) || (sector >= gNumSectors))
        return false;
    updateSector(x, y, &sector);
    if (sector < 0)
        return false;
    radius = (model->xmax - model->xmin) * 2;
    height = (model->zmax - model->zmin) * HEIGHT_PER_UNIT;
    z -= height / 2;
    if ((pushMove(&x, &y, &z, &sector, radius, 1024, 1024, CLIPMASK_BLOCKING) < 0) || (sector < 0))
        return false;
    getzRange(x, y, z, sector, &ceiling, &ceilingHit, &floor, &floorHit, radius, CLIPMASK_BLOCKING);
    if ((floor - ceiling < height) ||
        (((floorHit & CLIP_HIT_KIND) == CLIP_HIT_SPRITE) &&
         ((gpSprite[floorHit & CLIP_HIT_INDEX].cstat & CSTAT_FACING_MASK) != CSTAT_FACING_FLAT)))
        return false;
    for (player = 0; player < gPlayerCount; player++)
        if (!player_is_dead(&gPlayer[player]) &&
            (klabs(x - gPlayer[player].xpos) + klabs(y - gPlayer[player].ypos) < TELEPORT_CLEARANCE))
            return false;

    if (enemy_blocks_return(STAT_ENEMY, x, y, floor, radius, height) ||
        enemy_blocks_return(STAT_ASLEEP, x, y, floor, radius, height))
        return false;

    z = floor - RETURN_ABOVE_FLOOR;
    sprite = spawnSprite(x, y, z, sector, STAT_ENEMY);
    if (sprite < 0)
        return false;

    /* The free list reuses sprite memory. Start with no mission tags, owner, velocity or wounds.
       Suppress the population increment only during spawn. Scripts can rewrite cstat later. */
    gpSprite[sprite] = (SpriteType){ .x = x,
                                     .y = y,
                                     .z = z,
                                     .sectnum = sector,
                                     .statnum = STAT_ENEMY,
                                     .cstat = CSTAT_UNCOUNTED,
                                     .picnum = pic,
                                     .ang = spr->ang,
                                     .clipdist = spr->clipdist,
                                     .xrepeat = XREPEAT_FULL_SIZE,
                                     .yrepeat = XREPEAT_FULL_SIZE };
    SPRITE_OWNER(&gpSprite[sprite]) = -1;
    spawnActor(pic, sprite);
    gpSprite[sprite].cstat &= ~CSTAT_UNCOUNTED;
    sReturned[sprite] = true;
    teleportActor(sprite);
    deleteActor(body);
    return true;
}

void corpse_tick(void)
{
    s16 sprite, next;
    s32 count = 0;

    for (sprite = gHeadSpriteStat[STAT_CORPSE]; sprite >= 0; sprite = next)
    {
        next = gNextSpriteStat[sprite];
        if (!corpse_will_return(sprite))
            count += is_settled(sprite);
        else if (!difficulty_enemies_respawn() || is_ghostly(&gpSprite[sprite]) || (sprite_actor(sprite) == NULL))
            sReturnAt[sprite] = 0;
        else if (((s32)((u32)gGameTicks - sReturnAt[sprite]) >= 0) && !return_enemy(sprite))
            sReturnAt[sprite] = (u32)gGameTicks + RETURN_RETRY_TICKS;
    }
    if (count > CORPSES_MAX)
        release_corpse();
}

void corpse_tick_body(s16 sprite, bool mapRespawnsDukes)
{
    SpriteType *spr = &gpSprite[sprite];
    Actor *actor = sprite_actor(sprite);
    bool unfaded = (SPRITE_EXT_FADE(&gSpriteExt[sprite]) == 0);
    bool respawns, settles;

    if (actor == NULL)
        return;
    if (CORPSE_PHASE(spr) == CORPSE_PHASE_CHOOSING)
        actor->flag &= ~(ACTOR_BODY_FOLLOWED | ACTOR_SETTLED | ACTOR_HITTABLE);

    /* The map flag is shared. Only the six rival Dukes take the game's respawn path after fading. */
    respawns = mapRespawnsDukes && (ACTOR_TYPE(actor) >= BODY_COWBOY_DUKE) && (ACTOR_TYPE(actor) <= BODY_XTERMINATOR);
    if ((!corpse_will_return(sprite) && (respawns || !configPersistentCorpses)) || is_ghostly(spr) ||
        (spr->picnum == CYBORGENFORCER) || (actor->flag & ACTOR_PLAYER_BODY))
    {
        corpse_drop_weapon(sprite);
        pay_pool(sprite, actor);
        return;
    }

    follow_body(sprite, actor);
    fall_clear_of_walls(sprite);
    if (CORPSE_PHASE(spr) != CORPSE_PHASE_CHOOSING)
        corpse_drop_weapon_beside(sprite);

    settles = unfaded && !(actor->flag & ACTOR_SETTLED) && (CORPSE_PHASE(spr) == CORPSE_PHASE_LYING) &&
              pose_has_ended(sprite);
    if (unfaded && (CORPSE_PHASE(spr) != CORPSE_PHASE_CHOOSING))
        actor->flag |= ACTOR_HITTABLE;
    if (settles)
    {
        actor->flag |= ACTOR_SETTLED;
        spr->hitag = 0;
        pay_pool(sprite, actor);
    }

    if (unfaded && (actor->flag & ACTOR_HITTABLE))
        spr->cstat |= CSTAT_HITSCAN;
    if (actor->flag & ACTOR_SETTLED)
        CORPSE_CLOCK(spr) = CLAMP_MAX(CORPSE_CLOCK(spr), CORPSE_CLOCK_LIMIT_TICKS);
}

/* Marines and Sergeants stay on the prop lists until their death animations end. */
void corpse_tick_dying(s16 sprite)
{
    Actor *actor = sprite_actor(sprite);

    if (!configPersistentCorpses || (actor == NULL))
        return;
    follow_body(sprite, actor);
    fall_clear_of_walls(sprite);
}

bool corpse_is_kept(s16 sprite)
{
    const Actor *actor = sprite_actor(sprite);

    if (corpse_will_return(sprite))
        return true;
    if (!configPersistentCorpses || (actor == NULL) || (SPRITE_EXT_FADE(&gSpriteExt[sprite]) != 0) ||
        is_ghostly(&gpSprite[sprite]) || (actor->flag & ACTOR_PLAYER_BODY))
        return false;
    return (actor->flag & ACTOR_SETTLED) || pose_is_playing(sprite) ||
           (CORPSE_CLOCK(&gpSprite[sprite]) < CORPSE_SETTLE_TICKS_MAX);
}

s32 corpse_death_animation(s16 sprite, s32 animation)
{
    return wounds_has_lost_leg(sprite) ? quick_fall(animation) : animation;
}

void corpse_fall_without_leg(s16 sprite)
{
    Actor *actor = sprite_actor(sprite);
    s32 animation = ACTOR_ANIMATION_ID(actor);
    s32 fall;

    if ((gpSprite[sprite].statnum != STAT_CORPSE) ||
        (!(ACTOR_ANIMATION(actor) & ACTOR_ANIMATION_REQUESTED) && !pose_is_playing(sprite)))
        return;
    fall = quick_fall(animation);
    if (fall != animation)
        ACTOR_ANIMATION(actor) = (s16)(fall | ACTOR_ANIMATION_REQUESTED);
}

bool corpse_is_root_carried(s16 sprite)
{
    const Actor *actor = sprite_actor(sprite);

    return (actor != NULL) && (actor->flag & ACTOR_BODY_FOLLOWED) &&
           ((gpSprite[sprite].statnum == STAT_CORPSE) || soldier_is_dying(sprite));
}

void corpse_carry_dying(s16 sprite)
{
    Actor *actor = sprite_actor(sprite);

    if ((actor != NULL) && !(actor->flag & ACTOR_BODY_FOLLOWED) && soldier_is_dying(sprite))
        follow_body(sprite, actor);
}

bool corpse_try_owe_pool(s16 sprite)
{
    return mark_owed(sprite, ACTOR_POOL_OWED);
}

bool corpse_is_pool_owed(s16 body)
{
    const Actor *actor = sprite_actor(body);

    return (actor != NULL) && (actor->flag & ACTOR_POOL_OWED);
}

bool corpse_try_owe_weapon(s16 sprite)
{
    return mark_owed(sprite, ACTOR_WEAPON_OWED);
}

void corpse_drop_weapon(s16 sprite)
{
    Actor *actor = sprite_actor(sprite);

    if ((actor != NULL) && take_owed(actor, ACTOR_WEAPON_OWED))
        dropActorWeapon(sprite);
}

void corpse_drop_weapon_beside(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    Actor *actor = sprite_actor(sprite);
    f32 rootX, rootY, stepX, stepY, length;
    s32 x = 0;
    s32 y = 0;
    bool ahead;

    if ((actor == NULL) || !(actor->flag & ACTOR_WEAPON_OWED))
        return;

    /* a body still dying where it fell has not been moved to its root yet, so the root so far is added */
    ahead = pose_get_root_ahead(sprite, &rootX, &rootY);
    if (!(actor->flag & ACTOR_BODY_FOLLOWED))
    {
        if (!ahead)
            return;
        pose_get_root_step(sprite, true, &stepX, &stepY);
        rootX += stepX;
        rootY += stepY;
    }
    take_owed(actor, ACTOR_WEAPON_OWED);
    if (ahead)
        body_offset(sprite, rootX, rootY, &x, &y);

    length = sqrtf(((f32)x * x) + ((f32)y * y));
    if (length < 1.0f)
    {
        drop_weapon_at(sprite, spr->x + x + ((WEAPON_DROP_XY_FROM_BODY * table_sin(spr->ang)) >> SINE_SHIFT),
                       spr->y + y - ((WEAPON_DROP_XY_FROM_BODY * table_cos(spr->ang)) >> SINE_SHIFT));
        return;
    }

    drop_weapon_at(sprite, spr->x + x - lroundf((y / length) * WEAPON_DROP_XY_FROM_BODY),
                   spr->y + y + lroundf((x / length) * WEAPON_DROP_XY_FROM_BODY));
}

bool corpse_try_take_hit(s16 sprite, s16 source, u32 hitMask)
{
    const SpriteType *from = &gpSprite[source];
    bool dying = soldier_is_dying(sprite);

    if (!dying && !is_hittable(sprite))
        return false;

    if (hitMask != 0)
        wounds_mark_damage(sprite, hitMask, ATTACK_UNKNOWN);
    if (bloodstains_is_shown())
        spawnEffect(from->x, from->y, from->z, from->sectnum, EFFECT_BLOOD_PUFF,
                    bloodstains_is_body_green(ACTOR_TYPE(sprite_actor(sprite))) ? BLOOD_COLOUR_GREEN : BLOOD_COLOUR_RED);
    if (!wounds_is_torso_broken(sprite))
        wounds_sever(sprite);
    else if (dying)
        soldier_burst_dying(sprite);
    else
        gib_corpse(sprite, from->hitag);
    return true;
}

bool corpse_is_in_blast(const SpriteType *from, const SpriteType *spr, s32 reach)
{
    return (dist(from, spr) < reach) && canSee(spr->x, spr->y, spr->z - BLAST_SIGHT_Z_ABOVE_BODY, spr->sectnum, from->x,
                                               from->y, from->z - BLAST_SIGHT_Z_ABOVE_BLAST, from->sectnum);
}

void corpse_blast(s16 blast, s32 reach)
{
    SpriteType *from = &gpSprite[blast];
    s16 sprite, next;

    for (sprite = gHeadSpriteStat[STAT_CORPSE]; sprite >= 0; sprite = next)
    {
        next = gNextSpriteStat[sprite];
        if (is_hittable(sprite) && corpse_is_in_blast(from, &gpSprite[sprite], reach))
        {
            ACTOR_DAMAGE_TYPE(sprite_actor(sprite)) = (u8)from->lotag;
            gib_corpse(sprite, from->hitag);
        }
    }
    soldier_blast(blast, reach);
}

void corpse_burst_player(s16 player)
{
    s16 sprite = PLAYER_SPRITE(&gPlayer[player]);

    if (!configGibbing || (gPlayerCount == 1))
        return;
    gibActor(sprite);
    gpSprite[sprite].cstat |= CSTAT_INVISIBLE;
}

void corpse_leave_player(s16 player)
{
    s16 from = PLAYER_SPRITE(&gPlayer[player]);
    const SpriteType *spr = &gpSprite[from];
    s16 sprite, sector, actor;

    if (!configPersistentCorpses || (spr->cstat & CSTAT_INVISIBLE))
        return;
    sprite = spawnSprite(spr->x, spr->y, spr->z, spr->sectnum, STAT_CORPSE);
    if (sprite < 0)
        return;
    actor = allocActor();
    if (actor < 0)
    {
        deleteSprite(sprite);
        return;
    }

    /* spawnSprite can link the new sprite to another sector than the player's */
    sector = gpSprite[sprite].sectnum;
    gpSprite[sprite] = *spr;
    gpSprite[sprite].sectnum = sector;
    gpSprite[sprite].statnum = STAT_CORPSE;
    SPRITE_OWNER(&gpSprite[sprite]) = -1;
    CORPSE_PHASE(&gpSprite[sprite]) = CORPSE_PHASE_LYING;
    CORPSE_CLOCK(&gpSprite[sprite]) = PLAYER_IDLE_TICKS(&gPlayer[player]);
    SPRITE_EXT_FADE(&gSpriteExt[sprite]) = SPRITE_EXT_FADE(&gSpriteExt[from]);

    gActorSpriteMap[sprite] = actor;
    gActor[actor].flag |= ACTOR_PLAYER_BODY | ACTOR_FALLS | (player_actor(player)->flag & ACTOR_FROZEN);
    gActorPose[actor] = *player_pose(player);
}

ModelInfo *corpse_get_hit_box(s16 sprite, ModelInfo *model, ModelInfo *box)
{
    bool posed = is_hittable(sprite) || soldier_is_dying(sprite);

    if (!posed && !is_settled(sprite))
        return model;
    *box = *model;
    if ((posed && posedbody_get_box(sprite, box)) || lay_box_flat(sprite, box))
        return box;
    return model;
}
