#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/tile.h"
#include "code0/37090.h"
#include "code0/41940.h"
#include "code0/6ACA0.h"
#include "code0/7A430.h"
#include "code0/code0.h"
#include "code1/EB300.h"

#include "anim.h"
#include "computer.h"
#include "configfile.h"
#include "coop.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "healing.h"
#include "input.h"
#include "mathutil.h"
#include "model.h"
#include "player_state.h"
#include "port_random.h"
#include "propmodel.h"
#include "duketalk.h"
#include "replacements.h"
#include "samples.h"
#include "tickclock.h"
#include "toilet.h"
#include "tripbomb_pickup.h"
#include "weapon.h"
#include "use.h"

#define PUT_AWAY_TICKS 3
#define REACH_TICKS    13
#define HAND_OUT_TICK  7
#define SETTLE_TICKS   10
#define BLEND_TICKS    5
#define PROP_REACH     768 /* Vanilla use range */
#define LOOK_REACH     1024
#define LOOK_SLACK     32
#define WALLHUMP_DELAY          18
#define WALLHUMP_COMMENT_CHANCE 20 /* 1 in 20 */

#define SWING_CLEARANCE 164 /* Match the player clearance in moveEffectors. */

#define HASH_MULTIPLIER 2654435761u /* Knuth's multiplier */

#define TILE_PISTOL_AMMO   1794
#define TILE_CLAW_SHELLS   1799
#define TILE_SMG_AMMO      1805
#define TILE_REVOLVER_AMMO 1854
#define TILE_BUCKSHOT      1860
#define TILE_BANDAGE       1889

typedef enum { REACH_FOR_SWITCH, REACH_FOR_PROP, REACH_FOR_TRIPBOMB } ReachFor;

typedef struct {
    s16 ticks, settling, sprite, wall;
    ReachFor what;
    s16 picnum;
    s32 usedAt;
    bool working;
} Use;

/* sprites useNearby acts on */
static const s16 sWorkedStats[] = { STAT_SWITCH, STAT_LOCKED, STAT_SOUND_ON_USE, STAT_SPRITE_SWITCH };
static const s16 sWorkedPics[] = {
    TILE_USE_SOUND_FIRST, TILE_USE_SOUND_FIRST + 1, TILE_USE_SOUND_FIRST + 2, TILE_LOCK, TILE_THREE_KEY_LOCK,
};

static const s16 sLootAmmo[] = {
    TILE_PISTOL_AMMO, TILE_REVOLVER_AMMO, TILE_SMG_AMMO, TILE_CLAW_SHELLS, TILE_BUCKSHOT,
};
static const s16 sPickupStats[] = { STAT_PICKUP, STAT_HIDDEN_PICKUP };

static Use sUsing[MAXPLAYERS];
static bool sPhysicalKey[MAXKEYS];
static bool sDoorOpened[MAXSECTORS];
static bool sReopeningSwing[MAXSECTORS];
static s32 sUsedAt[MAXSPRITES]; /* one past the game tick a port prop was last used on, 0 for never */
static bool sWallUsed[MAXWALLS];
static bool sSwitchedOn[MAXSPRITES];
static s32 sSwitchedOnAt[MAXSPRITES];
static PropVoice sSounding[MAXSPRITES];
/* A loop retains its sound ID out of earshot and never blocks another press of Use. */
static struct {
    PropVoice voice;
    u32 id;
} sLoops[MAXSPRITES];
static s32 sLoopEnd;
static s32 sMissedAt[MAXPLAYERS];
static s16 sLoot[MAXSPRITES]; /* the pickup a prop holds until it is first opened, 0 for none */

static u32 hash(s32 number)
{
    return (u32)number * HASH_MULTIPLIER >> 16;
}

const PropProperties *use_prop(s16 sprite)
{
    static const PropProperties scenery = { 0 };
    const PropProperties *prop;
    const SpriteType *spr;

    if (!configMoreInteractions || (sprite < 0) || (sprite >= MAXSPRITES))
        return &scenery;
    spr = &gpSprite[sprite];
    if (sprite_is_free(spr) || (spr->cstat & CSTAT_INVISIBLE) || !(spr->cstat & CSTAT_MODEL))
        return &scenery;
    prop = model_prop_properties(replacements_get_prop(spr->picnum));
    return prop ? prop : &scenery;
}

const PropSound *use_pick_sound(const PropChoices *choices, u32 skip)
{
    s32 count, i, pick;

    count = choices->count;
    for (i = 0; i < choices->count; i++)
        count -= choices->items[i].id == skip;
    if (!count)
        return NULL;
    pick = port_random_below(count);
    if (count > PORT_RANDOM_MAX)
        pick = (s32)(gPortSeed % (u32)count);
    for (i = 0; i < choices->count; i++)
        if ((choices->items[i].id != skip) && (pick-- == 0))
            return &choices->items[i];
    return NULL;
}

u32 use_sound_id(s16 sprite, PropEvent event)
{
    const PropSound *sound = use_pick_sound(&use_prop(sprite)->sounds[event], 0);

    return sound ? sound->id : 0;
}

static void stop_loop(s16 sprite)
{
    samples_stop_prop(sLoops[sprite].voice);
    memset(&sLoops[sprite], 0, sizeof(sLoops[sprite]));
}

static void replay(s16 sprite)
{
    sSounding[sprite] = samples_play_prop(use_sound_id(sprite, PROP_SOUND_USE), sprite);
}

static bool is_worked_pic(s16 picnum)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sWorkedPics); i++)
        if (picnum == sWorkedPics[i])
            return true;
    return false;
}

static bool is_worked_by_hand(s16 sprite, s16 wall)
{
    s32 i;

    if (!configAnimatedInteraction)
        return false;
    if ((wall != -1) && ((WALL_LOTAG(&gpWall[wall]) == WALL_SWITCH) || (WALL_LOTAG(&gpWall[wall]) == WALL_LOCKED)))
        return true;
    if ((sprite == -1) || (use_prop(sprite)->type == PROP_TOILET))
        return false;

    for (i = 0; i < ARRAY_COUNT(sWorkedStats); i++)
        if (gpSprite[sprite].statnum == sWorkedStats[i])
            return true;
    return is_worked_pic(gpSprite[sprite].picnum);
}

static bool can_reach(s16 player)
{
    const Player *who = &gPlayer[player];

    return player_has_hands_free(who) && (PLAYER_TOILET_TICKS(who) <= 0);
}

static void hurry(s16 player)
{
    Pose *pose = player_pose(player);
    bool leaving = (POSE_UPPER_FADING_FRAME(pose) != -1) && (POSE_UPPER_FADING_ANIM(pose) == &gAnimReach);

    if ((POSE_UPPER_ANIM(pose) == &gAnimReach) && (POSE_UPPER_FRAME(pose) < anim_frames(&gAnimReach) - 1))
        POSE_UPPER_FRAME(pose)++;
    if ((POSE_UPPER_ANIM(pose) == &gAnimReach) || leaving)
        anim_hurry_blend(pose, true, BLEND_TICKS);
}

static bool holds_hidden_pickup(s16 sprite)
{
    s16 i;

    if ((gpSprite[sprite].lotag != 0) || (gpSprite[sprite].hitag == 0))
        return false;
    for (i = gHeadSpriteStat[STAT_HIDDEN_PICKUP]; i >= 0; i = gNextSpriteStat[i])
        if (gpSprite[i].hitag == gpSprite[sprite].hitag)
            return true;
    return false;
}

/* Drop the hidden pickups at Duke's feet. Clear the prop's hitag so breaking it
   later cannot release the same pickups again. */
static bool hand_over_hidden_pickup(s16 player, s16 sprite)
{
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    s16 i, next;

    if (!holds_hidden_pickup(sprite))
        return false;
    for (i = gHeadSpriteStat[STAT_HIDDEN_PICKUP]; i >= 0; i = next)
    {
        next = gNextSpriteStat[i];
        if (gpSprite[i].hitag != gpSprite[sprite].hitag)
            continue;
        gpSprite[i].cstat &= ~(CSTAT_INVISIBLE | CSTAT_HITSCAN | CSTAT_BLOCKING);
        changeSpriteStat(i, STAT_PICKUP);
        SPRITE_XVEL(&gpSprite[i]) = PICKUP_LANDED;
        setSprite(i, body->x, body->y, body->z);
    }
    gpSprite[sprite].hitag = 0;
    return true;
}

static bool level_places(s16 picnum)
{
    s32 stat;
    s16 i;

    for (stat = 0; stat < ARRAY_COUNT(sPickupStats); stat++)
        for (i = gHeadSpriteStat[sPickupStats[stat]]; i >= 0; i = gNextSpriteStat[i])
            if (gpSprite[i].picnum == picnum)
                return true;
    return false;
}

static s32 list_level_ammo(s16 kinds[ARRAY_COUNT(sLootAmmo)])
{
    bool western = gMapChapter[gMapNum].chapter == WESTERN;
    s32 count = 0;
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sLootAmmo); i++)
    {
        s16 kind = sLootAmmo[i];

        if (western && (kind == TILE_CLAW_SHELLS))
            continue;
        if (level_places(kind) || (western && (kind == TILE_BUCKSHOT) && level_places(TILE_CLAW_SHELLS)))
            kinds[count++] = kind;
    }
    return count;
}

static void deal_loot(void)
{
    s16 kinds[ARRAY_COUNT(sLootAmmo)];
    s32 kindCount = list_level_ammo(kinds);
    s32 holders = 0, filled = 0;
    s16 i;

    memset(sLoot, 0, sizeof(sLoot));
    for (i = 0; i < MAXSPRITES; i++)
    {
        const SpriteType *spr = &gpSprite[i];
        const PropProperties *prop;
        PropLoot loot;

        if (sprite_is_free(spr) || spr->lotag || spr->hitag || (spr->cstat & CSTAT_INVISIBLE) ||
            !(spr->cstat & CSTAT_MODEL))
            continue;
        prop = model_prop_properties(replacements_get_prop(spr->picnum));
        if ((prop == NULL) || (prop->type != PROP_CONTAINER))
            continue;
        loot = prop->loot;
        if (loot == LOOT_DEFAULT)
        {
            if (holders++ % 2)
                continue;
            loot = (filled++ % 2 == 0) ? LOOT_HEALTH : LOOT_AMMO;
        }
        if (!kindCount || (loot == LOOT_HEALTH))
            sLoot[i] = TILE_BANDAGE;
        else if (loot == LOOT_RANDOM)
        {
            u32 pick = hash(i);

            sLoot[i] = (pick % 2 == 0) ? TILE_BANDAGE : kinds[(pick / 2) % kindCount];
        }
        else
            sLoot[i] = kinds[hash(i) % kindCount];
    }
}

static bool hand_over_loot(s16 player, s16 pickup)
{
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    s16 item = spawnSprite(body->x, body->y, body->z, body->sectnum, STAT_PICKUP);
    SpriteType *spr;

    if (item < 0)
        return false;
    spr = &gpSprite[item];
    spr->picnum = pickup;
    spr->cstat = CSTAT_MODEL;
    spr->xrepeat = spr->yrepeat = XREPEAT_FULL_SIZE;
    spr->ang = body->ang;
    spr->lotag = spr->hitag = 0;
    SPRITE_XVEL(spr) = SPRITE_ZVEL(spr) = 0;
    SPRITE_EXTRA(spr) = SPRITE_PAL(spr) = 0;
    return true;
}

static bool is_port_prop(s16 sprite)
{
    PropType type = use_prop(sprite)->type;
    const SpriteType *spr;

    if (type == PROP_UNTYPED)
        return !duketalk_is_waiting() && !use_prop_was_used(sprite) && duketalk_is_prop(sprite);
    spr = &gpSprite[sprite];
    if (is_worked_pic(spr->picnum) || sprite_actor(sprite) ||
        ((spr->statnum != 0) && (spr->statnum != STAT_PROP) && (spr->statnum != STAT_DAMAGEABLE)))
        return false;
    if (spr->lotag || spr->hitag)
        return ((type == PROP_CONTAINER) || (type == PROP_SWITCH)) && holds_hidden_pickup(sprite);
    return true;
}

static bool is_busy(s16 sprite)
{
    if (use_prop(sprite)->type == PROP_HEAL)
        return healing_pending(sprite);
    return propmodel_is_playing(sprite) || samples_prop_playing(sSounding[sprite]);
}

static void flip_switch(s16 sprite)
{
    bool on = !sSwitchedOn[sprite];

    sSwitchedOn[sprite] = on;
    sSounding[sprite] = samples_play_prop(use_sound_id(sprite, on ? PROP_SOUND_ON : PROP_SOUND_OFF), sprite);
    if (on)
    {
        u32 running = use_sound_id(sprite, PROP_SOUND_RUNNING);

        sSwitchedOnAt[sprite] = gGameTicks + 1;
        if (running)
        {
            sLoops[sprite].id = running;
            sLoopEnd = MAX(sLoopEnd, sprite + 1);
        }
    }
    else
        stop_loop(sprite);
}

static void use_port_prop(s16 player, s16 sprite)
{
    PropType type = use_prop(sprite)->type;

    if ((type == PROP_SWITCH) || (type == PROP_CONTAINER))
    {
        bool found = false;

        if (!use_prop_was_used(sprite))
        {
            /* Map pickups take priority. If the sprite list is full, leave the
               container closed and its assigned pickup available for another try. */
            found = hand_over_hidden_pickup(player, sprite);
            if (!found && sLoot[sprite])
            {
                if (!hand_over_loot(player, sLoot[sprite]))
                    return;
                found = true;
            }
            sLoot[sprite] = 0;
        }
        flip_switch(sprite);
        duketalk_use(player, sprite, !found && (type == PROP_CONTAINER));
    }
    else
    {
        if (type == PROP_HEAL)
            healing_use(player, sprite);
        else if (type == PROP_USE)
            replay(sprite);
        duketalk_use(player, sprite, false);
    }
    sUsedAt[sprite] = gGameTicks + 1;
}

static bool is_in_reach(const SpriteType *body, const SpriteType *spr, s32 *distance, s32 *middle)
{
    const ModelInfo *model = (spr->cstat & CSTAT_MODEL) ? prop_model(spr->picnum) : NULL;
    s32 top, bottom, ahead, across;
    s32 gap = approxDistance2d(spr->x, spr->y, body->x, body->y);

    if (model != NULL)
    {
        gap -= (((model->xmax - model->xmin) + (model->ymax - model->ymin)) * spr->xrepeat) / 64;
        top = spr->z - (model->zmax * spr->yrepeat);
        bottom = spr->z - (model->zmin * spr->yrepeat);
    }
    else
    {
        top = spr->z - (getTileSizeY(spr->picnum) * spr->yrepeat * 2);
        bottom = spr->z;
    }
    gap = MAX(gap, 0);
    if ((gap >= PROP_REACH) || (bottom < body->z - STANDING_HEIGHT) || (body->z < top))
        return false;

    rotatePoint(0, 0, spr->x - body->x, spr->y - body->y, ANGLE_FULL_TURN - body->ang, &ahead, &across);
    /* Less than 45 degrees to either side of the player's heading. */
    if ((ahead <= 0) || (klabs(across) >= ahead))
        return false;

    *distance = gap;
    *middle = (top + bottom) / 2;
    return true;
}

static s16 find_in_reach(s16 player, bool (*eligible)(s16))
{
    const Player *who = &gPlayer[player];
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(who)];
    s32 nearest = PROP_REACH;
    s16 found = -1;
    s16 i;

    for (i = 0; i < MAXSPRITES; i++)
    {
        const SpriteType *spr = &gpSprite[i];
        s32 distance, middle;

        if (sprite_is_free(spr) || (spr->cstat & CSTAT_INVISIBLE) || (spr->picnum < 0) || (spr->picnum >= MAXTILES))
            continue;
        if (!is_in_reach(body, spr, &distance, &middle) || (distance >= nearest))
            continue;
        if (!eligible(i) || !player_can_see(who, spr->x, spr->y, middle, spr->sectnum))
            continue;
        nearest = distance;
        found = i;
    }
    return found;
}

static bool is_game_switch(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];

    if (sprite_is_free(spr) || (spr->cstat & CSTAT_INVISIBLE))
        return false;
    if (spr->statnum == STAT_SPRITE_SWITCH)
        return SPRITE_STATE(spr) == 0;
    return (spr->statnum == STAT_SWITCH) || (spr->statnum == STAT_LOCKED) || (spr->picnum == TILE_THREE_KEY_LOCK);
}

static bool is_door_effector(const SpriteType *spr)
{
    return (spr->statnum == STAT_EFFECTOR) && (spr->lotag >= EFFECTOR_DOOR_FIRST) &&
           (spr->lotag <= EFFECTOR_DOOR_SLIDING);
}

void use_door_opened(s16 sector)
{
    if (gCoop)
        sDoorOpened[sector] = true;
}

/* Only a manual co-op swing waits for players. Scripted doors keep their timing. */
bool use_swing_blocked(s16 sprite)
{
    const SpriteType *door = &gpSprite[sprite];
    const SectorType *sec = &gpSector[door->sectnum];
    s16 travel, step;
    s16 p, wall;

    if (!sReopeningSwing[door->sectnum])
        return false;
    travel = SPRITE_YVEL(door);
    step = CLAMP(SPRITE_XVEL(door), -travel, ANGLE_QUARTER_TURN - travel);
    for (p = 0; p < gPlayerCount; p++)
    {
        const Player *player = &gPlayer[p];
        s32 x, y;

        if (player_is_dead(player) || (player->cursectnum == door->sectnum))
            continue;
        /* Test the next angle against the current walls by rotating the player
           back one step. Waiting until pushMove fails can pin them against a wall. */
        rotatePoint(door->x, door->y, player->xpos, player->ypos, -step, &x, &y);
        for (wall = sec->wallptr; wall < sec->wallptr + sec->wallnum; wall++)
        {
            s16 outside = gpWall[wall].nextsector;

            /* A player on another storey can share the same map coordinates. */
            if ((outside >= 0) && ((player->zpos >= gpSector[outside].floorz) ||
                                   (player->zpos + PLAYER_EYE_HEIGHT(player) <= gpSector[outside].ceilingz)))
                continue;
            if (clipInsideBox(x, y, wall, SWING_CLEARANCE))
                return true;
        }
    }
    return false;
}

void use_swing_finished(s16 sector)
{
    sReopeningSwing[sector] = false;
}

static bool can_reopen(const SpriteType *door, bool targeted)
{
    const SectorType *sec = &gpSector[door->sectnum];

    if (!sDoorOpened[door->sectnum])
        return false;
    if (door->lotag < EFFECTOR_DOOR_SWINGING)
        return (SPRITE_ZVEL(door) == 0) && (sec->floorz == sec->ceilingz);

    /* A swing can start against the wall and finish across the doorway.
       Allow the player to reverse it by aiming at it, but don't pull an
       already open leaf shut when reopening another part of the door. */
    return (SPRITE_XVEL(door) == 0) && (!SPRITE_PAL(door) || (targeted && (door->lotag == EFFECTOR_DOOR_SWINGING)));
}

/* Some doors pair a swinging panel with a separate barrier. The two
   effectors may have different tags but their sector relays share one. */
static bool share_door_control(const SpriteType *a, const SpriteType *b)
{
    s16 i, j;

    if (a->hitag && (a->hitag == b->hitag))
        return true;
    for (i = gHeadSpriteSect[a->sectnum]; i >= 0; i = gNextSpriteSect[i])
    {
        const SpriteType *relay = &gpSprite[i];

        if ((relay->statnum != STAT_RELAY) || !relay->hitag ||
            ((relay->picnum != RELAY_SECTOR) && (relay->picnum != RELAY_TIMER)))
            continue;
        for (j = gHeadSpriteSect[b->sectnum]; j >= 0; j = gNextSpriteSect[j])
            if ((gpSprite[j].statnum == STAT_RELAY) && (gpSprite[j].picnum == relay->picnum) &&
                (gpSprite[j].hitag == relay->hitag))
                return true;
    }
    return false;
}

/* A tag can also operate a distant door. Join only leaves that meet,
   allowing for small gaps between the edges of sliding and swinging doors. */
static bool leaves_meet(const SectorType *a, const SectorType *b)
{
    s16 i, j;

    for (i = a->wallptr; i < a->wallptr + a->wallnum; i++)
        for (j = b->wallptr; j < b->wallptr + b->wallnum; j++)
            if (clipInsideBox(gpWall[i].x, gpWall[i].y, j, 128))
                return true;
    return false;
}

static bool reopen_leaves(s16 sprite)
{
    const SpriteType *door = &gpSprite[sprite];
    s16 i;

    /* Let timed sequences such as the airlock finish their cycle. */
    for (i = gHeadSpriteStat[STAT_RELAY]; i >= 0; i = gNextSpriteStat[i])
    {
        const SpriteType *relay = &gpSprite[i];

        if ((relay->picnum == RELAY_TIMER) && SPRITE_PAL(relay) &&
            ((relay->sectnum == door->sectnum) || (door->hitag && (relay->hitag == door->hitag))))
            return false;
    }
    operateDoorLeaf(sprite);
    /* Moving leaves fail can_reopen, so each connected leaf starts once. */
    if (can_reopen(door, true))
        return false;
    if (door->lotag == EFFECTOR_DOOR_SWINGING)
        sReopeningSwing[door->sectnum] = true;
    for (i = gHeadSpriteStat[STAT_EFFECTOR]; i >= 0; i = gNextSpriteStat[i])
    {
        const SpriteType *other = &gpSprite[i];

        if (is_door_effector(other) && can_reopen(other, false) &&
            leaves_meet(&gpSector[door->sectnum], &gpSector[other->sectnum]) && share_door_control(door, other))
            reopen_leaves(i);
    }
    return true;
}

static bool reopen_door(s16 sector, bool wallSwitch)
{
    s16 i;

    if (!gCoop || (sector < 0) || !sDoorOpened[sector])
        return false;
    for (i = gHeadSpriteSect[sector]; i >= 0; i = gNextSpriteSect[i])
    {
        const SpriteType *door = &gpSprite[i];

        /* Keep the native Use action unless a relay has disabled the door since it opened. */
        if (is_door_effector(door) && (!wallSwitch || (door->cstat & CSTAT_INVISIBLE)) && can_reopen(door, true))
            return reopen_leaves(i);
    }
    return false;
}

/* A keyhole can signal the door effector directly or trip a relay in each leaf's sector. */
static bool unlocks_door(const SpriteType *panel, s16 sector)
{
    bool door = false, relay = false;
    s16 i;

    for (i = gHeadSpriteSect[sector]; i >= 0; i = gNextSpriteSect[i])
    {
        const SpriteType *spr = &gpSprite[i];

        if (is_door_effector(spr))
        {
            if (spr->hitag == panel->hitag)
                return true;
            door = true;
        }
        if ((spr->statnum == STAT_RELAY) && (spr->picnum == RELAY_SECTOR) && (spr->hitag == panel->hitag))
            relay = true;
    }
    return door && relay;
}

/* Reach applies to the door. If both sides have a keyhole, prefer the nearer one. */
static s16 door_keyhole(s16 player, s16 sector)
{
    const Player *who = &gPlayer[player];
    s32 nearest = 0;
    s16 found = -1;
    s16 i;

    for (i = gHeadSpriteStat[STAT_SWITCH]; i >= 0; i = gNextSpriteStat[i])
    {
        const SpriteType *panel = &gpSprite[i];
        u8 key = SPRITE_PAL(panel);
        s32 distance;

        if ((panel->picnum != TILE_KEYHOLE) && (panel->picnum != TILE_KEYHOLE_ALT))
            continue;
        if ((panel->cstat & CSTAT_INVISIBLE) || !panel->hitag || (key >= MAXKEYS) || !sPhysicalKey[key] ||
            !unlocks_door(panel, sector))
            continue;
        distance = approxDistance2d(panel->x, panel->y, who->xpos, who->ypos);
        if ((found < 0) || (distance < nearest))
        {
            nearest = distance;
            found = i;
        }
    }
    return found;
}

/* A trace can hit the wall behind a poster. Check for a sprite around the hit point. */
s16 use_find_sprite_at(s32 x, s32 y, s32 z, bool dukeTalkOnly)
{
    s16 i;

    for (i = 0; i < MAXSPRITES; i++)
    {
        const SpriteType *spr = &gpSprite[i];
        s32 half, top, bottom;

        if (sprite_is_free(spr) || (spr->cstat & (CSTAT_MODEL | CSTAT_INVISIBLE)) ||
            (spr->picnum < 0) || (spr->picnum >= MAXTILES))
            continue;
        if (!dukeTalkOnly && ((spr->cstat & CSTAT_FACING_MASK) != CSTAT_FACING_WALL))
            continue;
        half = (getTileSizeX(spr->picnum) * spr->xrepeat / 8) + LOOK_SLACK;
        bottom = spr->z;
        top = spr->z - (getTileSizeY(spr->picnum) * spr->yrepeat * 2);
        if (spr->cstat & CSTAT_CENTRED)
        {
            top += (bottom - top) / 2;
            bottom += (bottom - top);
        }
        if ((klabs(spr->x - x) <= half) && (klabs(spr->y - y) <= half) &&
            (z >= top - (LOOK_SLACK * HEIGHT_PER_LENGTH)) && (z <= bottom + (LOOK_SLACK * HEIGHT_PER_LENGTH)) &&
            (!dukeTalkOnly || (!use_prop_was_used(i) && duketalk_is_prop(i))))
            return i;
    }
    return -1;
}

s32 use_look(s16 player, bool doors, s16 *hitSector, s16 *hitWall, s16 *hitSprite, s32 *hitX, s32 *hitY, s32 *hitZ)
{
    const Player *who = &gPlayer[player];
    SpriteType *body = &gpSprite[PLAYER_SPRITE(who)];
    f32 pitch = PLAYER_LOOK_PITCH(who) / ANGLE_PER_RADIAN;
    s32 vz = (s32)(tanf(pitch) * SINE_ONE * HEIGHT_PER_LENGTH);
    /* Barred gates can block movement while letting shots through. */
    u32 mask = doors ? CLIPMASK_HITSCAN | CLIP_WALLS : CLIPMASK_HITSCAN;
    u16 cstat = body->cstat;
    s32 offset;

    body->cstat = cstat & ~CSTAT_SOLID;
    for (offset = 0; offset >= -1; offset--)
    {
        f32 heading = (who->ang + offset) / ANGLE_PER_RADIAN;

        hitScan(who->xpos, who->ypos, who->zpos, who->cursectnum, (s32)(cosf(heading) * SINE_ONE),
                (s32)(sinf(heading) * SINE_ONE), vz, hitSector, hitWall, hitSprite, hitX, hitY, hitZ, mask);
        /* Exactly along a sector seam the ray can miss the whole map. Retry one angle unit over. */
        if (!doors || (*hitSector >= 0))
            break;
    }
    body->cstat = cstat;
    return approxDistance2d(who->xpos, who->ypos, *hitX, *hitY);
}

/* nearTag misses untagged door faces. Co-op can reopen a sealed entrance directly.
   For keyholes let the normal switch path check the key, animate the reach and record the activation. */
static bool reopen_door_or_find_switch(s16 player, s16 *sprite, s16 *wall)
{
    s16 found = -1, sector, hitWall, hitSprite;
    s32 x, y, z;
    bool wallSwitch = (*wall >= 0) && (WALL_LOTAG(&gpWall[*wall]) == WALL_SWITCH);

    if ((!configMoreInteractions && !gCoop) || !player_has_actor(player))
        return false;
    /* Keep a real switch's priority. nearTag can also find an enemy behind the door. */
    if ((*sprite >= 0) && (!gCoop || is_game_switch(*sprite)))
        return false;
    if ((*wall >= 0) && (WALL_LOTAG(&gpWall[*wall]) != WALL_LOCKED) && !(gCoop && wallSwitch))
        return false;
    if ((use_look(player, true, &sector, &hitWall, &hitSprite, &x, &y, &z) < PROP_REACH) && (hitWall >= 0) &&
        (gpWall[hitWall].nextsector >= 0))
    {
        /* Bars can block on the far face, with the ray already inside the leaf. */
        if (reopen_door(gpWall[hitWall].nextsector, wallSwitch) || reopen_door(sector, wallSwitch))
            return true;
        if (configMoreInteractions && !wallSwitch && (*sprite == -1))
            found = door_keyhole(player, gpWall[hitWall].nextsector);
    }
    if (configMoreInteractions && (found < 0) && (*wall == -1) && (*sprite == -1))
        found = find_in_reach(player, is_game_switch);
    if (found >= 0)
    {
        *sprite = found;
        *wall = -1;
    }
    return false;
}

static bool find_looked_at(s16 player, s16 *sprite, s16 *wall)
{
    s16 sector, hitWall, hitSprite;
    s32 hitX, hitY, hitZ;

    *sprite = *wall = -1;
    if (use_look(player, false, &sector, &hitWall, &hitSprite, &hitX, &hitY, &hitZ) >= LOOK_REACH)
        return false;
    if ((hitSprite >= 0) && duketalk_is_prop(hitSprite) && !use_prop_was_used(hitSprite))
        *sprite = hitSprite;
    else
        *sprite = use_find_sprite_at(hitX, hitY, hitZ, true);
    if ((*sprite < 0) && (hitWall >= 0) && !sWallUsed[hitWall] && duketalk_is_wall(hitWall))
        *wall = hitWall;
    return (*sprite >= 0) || (*wall >= 0);
}

static void touch(s16 player, const Use *use)
{
    if ((use->sprite < 0) && (use->wall < 0))
        return;
    if (use->what == REACH_FOR_TRIPBOMB)
        tripbomb_pickup_take(player, use->sprite);
    else if (use->what == REACH_FOR_PROP)
    {
        s16 sprite = use->sprite;

        /* Another player may have used the prop, or its sprite been reused, during the reach. */
        if ((gpSprite[sprite].picnum == use->picnum) && (sUsedAt[sprite] == use->usedAt) && is_port_prop(sprite))
            use_port_prop(player, sprite);
    }
    else if (is_worked_by_hand(use->sprite, use->wall))
    {
        /* useNearby calls use_start_reach, which must let it through to work the switch */
        sUsing[player].working = true;
        useNearby(PLAYER_SPRITE(&gPlayer[player]));
        sUsing[player].working = false;
    }
}

/* Return true to consume the press. If Duke can't reach, let the game operate
   its own switches immediately. Leave props and tripbombs alone. */
static bool reach(s16 player, ReachFor what, s16 sprite, s16 wall)
{
    Use *use = &sUsing[player];

    if (use->ticks > 0)
        return true;
    if (!can_reach(player) || (gWeaponBusy[player] != 0) ||
        (gWeaponState[player][player_weapon(player)][WEAPON_STATE_RELOAD_TICKS] != 0))
        return what != REACH_FOR_SWITCH;

    *use = (Use){ .ticks = 1, .sprite = sprite, .wall = wall, .what = what };
    if (what == REACH_FOR_PROP)
    {
        use->picnum = gpSprite[sprite].picnum;
        use->usedAt = sUsedAt[sprite];
    }
    return true;
}

static bool reach_or_touch(s16 player, ReachFor what, s16 sprite, bool reaches)
{
    if (reaches && configAnimatedInteraction)
        return reach(player, what, sprite, -1);
    if (what == REACH_FOR_TRIPBOMB)
        tripbomb_pickup_take(player, sprite);
    else
        use_port_prop(player, sprite);
    return true;
}

static bool is_against_something(s16 player)
{
    s16 sector, hitWall, hitSprite;
    s32 hitX, hitY, hitZ;

    return (use_look(player, false, &sector, &hitWall, &hitSprite, &hitX, &hitY, &hitZ) < PROP_REACH) &&
           ((hitWall >= 0) || (hitSprite >= 0));
}

bool use_start_reach(s16 player, s16 *sprite, s16 *wall)
{
    bool foundNothing;
    s16 ride, tripbomb, prop, lookedSprite, lookedWall;

    if (player < 0)
        return false;
    if (sUsing[player].working)
    {
        *sprite = sUsing[player].sprite;
        *wall = sUsing[player].wall;
        return false;
    }
    if (reopen_door_or_find_switch(player, sprite, wall))
        return true;
    foundNothing = (*sprite == -1) && (*wall == -1);

    /* The moving cart and its attached panels can cross the use ray between ticks.
       They are not switches and must not consume the rider's reload press. */
    ride = PLAYER_RIDE_SPRITE(&gPlayer[player]);
    if ((ride >= 0) && (*sprite >= 0) &&
        ((*sprite == ride) ||
         ((gpSprite[*sprite].statnum == STAT_CART_PART) && (SPRITE_OWNER(&gpSprite[*sprite]) == ride))))
    {
        *sprite = -1;
        return false;
    }

    tripbomb = configMoreInteractions ? tripbomb_pickup_find(player) : -1;
    if (tripbomb >= 0)
        return reach_or_touch(player, REACH_FOR_TRIPBOMB, tripbomb, true);
    if (is_worked_by_hand(*sprite, *wall))
        return reach(player, REACH_FOR_SWITCH, *sprite, *wall);

    if (!configMoreInteractions)
        return false;

    prop = is_port_prop(*sprite) ? *sprite : (foundNothing ? find_in_reach(player, is_port_prop) : -1);
    if (prop >= 0)
    {
        PropType type = use_prop(prop)->type;

        if (type == PROP_TOILET)
        {
            toilet_use(player, prop);
            return true;
        }
        if (is_busy(prop))
            return true;
        return reach_or_touch(player, REACH_FOR_PROP, prop, type != PROP_UNTYPED);
    }

    if (!foundNothing || duketalk_is_waiting() || !find_looked_at(player, &lookedSprite, &lookedWall))
        return false;
    if (lookedSprite >= 0)
        use_port_prop(player, lookedSprite);
    else
    {
        sWallUsed[lookedWall] = true;
        duketalk_use_wall(player, lookedWall);
    }
    return true;
}

void use_tick(s16 player, bool controlled)
{
    Use *use = &sUsing[player];

    if (!player_has_actor(player))
        return;

    if (use->ticks > 0)
    {
        if (!can_reach(player) || (controlled && input_player_down(player, ACT_FIRE)) ||
            (++use->ticks > PUT_AWAY_TICKS + REACH_TICKS))
        {
            use->ticks = 0;
            use->settling = SETTLE_TICKS;
        }
        else if (use->ticks == PUT_AWAY_TICKS + HAND_OUT_TICK)
            touch(player, use);
    }
    else if (use->settling > 0)
        use->settling--;
    hurry(player);
}

void use_tick_sounds(void)
{
    s32 i;

    for (i = 0; i < sLoopEnd; i++)
    {
        if (sLoops[i].id)
        {
            /* The prop can break or lose its replacement while switched on. */
            const PropProperties *prop = use_prop(i);
            const PropChoices *choices = &prop->sounds[PROP_SOUND_RUNNING];
            s32 j = 0;

            while ((j < choices->count) && (choices->items[j].id != sLoops[i].id))
                j++;
            if ((j == choices->count) || ((prop->type != PROP_SWITCH) && (prop->type != PROP_CONTAINER)))
                stop_loop(i);
            else
                samples_run_prop(&sLoops[i].voice, sLoops[i].id, i);
        }
    }
    while (sLoopEnd && !sLoops[sLoopEnd - 1].id)
        sLoopEnd--;
}

void use_missed(s16 player)
{
    if (!configMoreInteractions || (player < 0) || !player_has_actor(player) || gPlayerReloading[player] ||
        (PLAYER_RIDE_SPRITE(&gPlayer[player]) >= 0) || computer_is_open(player) ||
        ((player_weapon(player) == WEAPON_PIPEBOMB) && (countPlayerProjectiles(player, WEAPON_PIPEBOMB) > 0)) ||
        (gTotalClockLock - sMissedAt[player] < WALLHUMP_DELAY) || !is_against_something(player))
        return;
    sMissedAt[player] = gTotalClockLock;
    playPlayerSfx(player, (port_random_below(WALLHUMP_COMMENT_CHANCE) == 0) ? SOUND_DUKE_WHERE_IS_IT : SOUND_DUKE_UNF);
}

/* Prefer the map's target. A nearby trigger can also intercept Use
   while Duke is facing an untagged prop. */
void use_replay_faced_prop(s16 player, s16 target)
{
    if (!configMoreInteractions || (player < 0) || !player_has_actor(player))
        return;
    if (use_prop(target)->type != PROP_USE)
    {
        target = find_in_reach(player, is_port_prop);
        if (use_prop(target)->type != PROP_USE)
            return;
    }
    if (is_busy(target))
        return;
    replay(target);
    sUsedAt[target] = gGameTicks + 1;
}

/* The next insertion can reuse this index, even for an identical prop. */
void use_forget_sprite(s16 sprite)
{
    s16 player;

    for (player = 0; player < MAXPLAYERS; player++)
        if (sUsing[player].sprite == sprite)
            sUsing[player].sprite = -1;
    sUsedAt[sprite] = 0;
    stop_loop(sprite);
    sSwitchedOn[sprite] = false;
    sSwitchedOnAt[sprite] = 0;
    sSounding[sprite] = (PropVoice){ 0 };
    sLoot[sprite] = 0;
    healing_forget_sprite(sprite);
}

void use_load_map(void)
{
    s16 i;

    /* Some entrances start open and close behind the first player. */
    memset(sDoorOpened, 0, sizeof(sDoorOpened));
    memset(sReopeningSwing, 0, sizeof(sReopeningSwing));
    if (gCoop)
    {
        for (i = gHeadSpriteStat[STAT_EFFECTOR]; i >= 0; i = gNextSpriteStat[i])
        {
            const SpriteType *spr = &gpSprite[i];
            const SectorType *sec = &gpSector[spr->sectnum];

            if (is_door_effector(spr) && (spr->lotag < EFFECTOR_DOOR_SWINGING) && (sec->floorz != sec->ceilingz))
                sDoorOpened[spr->sectnum] = true;
        }
    }

    /* Key slots also hold passes and mission items. Remember the physical keys before pickup deletes them. */
    memset(sPhysicalKey, 0, sizeof(sPhysicalKey));
    for (i = gHeadSpriteStat[STAT_KEY]; i >= 0; i = gNextSpriteStat[i])
    {
        const SpriteType *spr = &gpSprite[i];
        u8 key = SPRITE_PAL(spr);

        if ((key > 0) && (key < MAXKEYS) && ((spr->picnum == TILE_KEY) || (spr->picnum == TILE_KEY_ALT)))
            sPhysicalKey[key] = true;
    }
    memset(sUsing, 0, sizeof(sUsing));
    memset(sUsedAt, 0, sizeof(sUsedAt));
    memset(sWallUsed, 0, sizeof(sWallUsed));
    memset(sSwitchedOn, 0, sizeof(sSwitchedOn));
    memset(sSwitchedOnAt, 0, sizeof(sSwitchedOnAt));
    memset(sSounding, 0, sizeof(sSounding));
    for (i = 0; i < sLoopEnd; i++)
        stop_loop(i);
    sLoopEnd = 0;
    memset(sMissedAt, 0, sizeof(sMissedAt));
    deal_loot();
}

bool use_prop_is_on(s16 sprite)
{
    return (sprite >= 0) && (sprite < MAXSPRITES) && sSwitchedOn[sprite];
}

bool use_prop_was_used(s16 sprite)
{
    return (sprite >= 0) && (sprite < MAXSPRITES) && (sUsedAt[sprite] != 0);
}

bool use_get_prop_used_ticks(s16 sprite, f32 *since)
{
    if (!configMoreInteractions || !use_prop_was_used(sprite))
        return false;
    *since = (f32)(gGameTicks - (sUsedAt[sprite] - 1)) + tickclock_get_blend();
    return true;
}

bool use_prop_was_switched_on(s16 sprite)
{
    return (sprite >= 0) && (sprite < MAXSPRITES) && (sSwitchedOnAt[sprite] != 0);
}

u32 use_get_prop_switch_seed(s16 sprite)
{
    return hash(sSwitchedOnAt[sprite]);
}

Anim *use_pick_arms(s16 player)
{
    return (sUsing[player].ticks > PUT_AWAY_TICKS) ? &gAnimReach : NULL;
}

bool use_is_reaching(s16 player)
{
    return (sUsing[player].ticks > 0) || (sUsing[player].settling > 0);
}

bool use_empties_hands(s16 player)
{
    return sUsing[player].ticks > 0;
}

bool use_hides_weapon(s16 sprite)
{
    s16 player = sprite_player(sprite);

    return (player >= 0) && (use_pick_arms(player) != NULL);
}
