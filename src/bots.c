#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/7A430.h"
#include "code0/8E670.h"
#include "code0/code0.h"

#include "coop.h"
#include "corpse.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "route.h"
#include "weapon.h"
#include "bots.h"

#define GOAL_OPPONENT (-1)
#define DUKE_SKINS                                                                                                     \
    (SKIN_DUKENUKEM | SKIN_APOCALYPSEDUKE | SKIN_COWBOYDUKE | SKIN_VICTORIANDUKE | SKIN_POSHDUKE |                     \
     SKIN_BATTLEDRESSDUKE | SKIN_DOGTAGDUKE | SKIN_EVILDUKE | SKIN_XTERMINATOR)

#define FULL_STICK_ANGLE    96.0f
#define AIM_CONE_ANGLE      40
#define TOO_FAR_UNITS       2500
#define TOO_NEAR_UNITS      1200
#define STRAFE_TICKS        40
#define STRAFE_WAY_COUNT    3
#define ROAM_TICKS          45
#define RAY_COUNT           16
#define RAY_LENGTH_UNITS    16384
#define TURN_COST           2
#define WHIM_UNITS          512
#define JUMP_REACH_UNITS    900
#define STEP_UP_Z_UNITS     (STANDING_HEIGHT - PLAYER_FLOOR_GAP)
#define STUCK_AFTER_TICKS   20
#define UNSTICK_EVERY_TICKS 20
#define PATIENCE_TICKS      75
#define PROGRESS_UNITS      150
#define IGNORE_TICKS        1800
#define CONFIRM_EVERY_TICKS 8
#define RESPAWN_AFTER_TICKS (2 * TICKS_PER_SECOND)
#define SWITCH_EVERY_TICKS  4
#define PRESS_TICKS         2
#define GOALS_MAX           80
#define FAVOURITE_WORTH     4
#define MIN_WEAPON_WORTH    3
#define MIN_HEALTH          40

enum { TOWARD_PORTAL, TOWARD_SPRITE, TOWARD_HEADING };

typedef struct {
    f32 values[ACT_COUNT];
    bool hasSkin;
    s32 heading;
    s32 roamTicks;
    s32 roamX, roamY;
    s32 strafe;
    s32 strafeTicks;
    s32 towardKind;
    s32 towardId;
    s32 nearest;
    s32 stalledTicks;
    s32 deadTicks;
} Bot;

typedef struct {
    s16 sector;
    s16 sprite;
    s32 x, y;
} BotGoal;

static const u8 sWorth[WEAPON_COUNT] = {
    [WEAPON_BLASTER] = 2,       [WEAPON_PEACEKEEPER] = 3,  [WEAPON_SAWED_OFF] = 4,
    [WEAPON_RIFLE] = 4,         [WEAPON_CLAW_12] = 5,      [WEAPON_GAS_LAUNCHER] = 5,
    [WEAPON_FREEZETHROWER] = 5, [WEAPON_MP_10] = 6,        [WEAPON_GRENADE_LAUNCHER] = 6,
    [WEAPON_VOLT_CANNON] = 7,   [WEAPON_GATLING_GUN] = 8,  [WEAPON_THUNDERSTRIKE] = 8,
    [WEAPON_HAVOC] = 9,         [WEAPON_GAMMA_CANNON] = 9,
};

static const struct {
    s16 picnum;
    u8 weapon;
} sFavourites[] = {
    { COWBOYDUKE, WEAPON_PEACEKEEPER }, { APOCALYPSEDUKE, WEAPON_MP_10 }, { POSHDUKE, WEAPON_VOLT_CANNON },
    { BATTLEDRESSDUKE, WEAPON_HAVOC },  { EVILDUKE, WEAPON_RIFLE },       { XTERMINATOR, WEAPON_GAMMA_CANNON },
};

static Bot sBots[MAXPLAYERS];
static s32 sIgnoredUntil[MAXPLAYERS][MAXSPRITES];
static s32 sRequested;
static s32 sBotCount;
static u8 sIsGoal[MAXSECTORS];

static f32 press_every(s32 ticks)
{
    return ((gGameTicks % ticks) < PRESS_TICKS) ? 1.0f : 0.0f;
}

static void turn(Bot *bot, s16 player, s32 heading)
{
    s32 off = angle_delta(gPlayer[player].ang, heading);

    bot->values[(off > 0) ? ACT_TURN_RIGHT : ACT_TURN_LEFT] = MIN(klabs(off) / FULL_STICK_ANGLE, 1.0f);
}

static void look(Bot *bot, s16 player, s32 pitch)
{
    s32 off = pitch - PLAYER_LOOK_PITCH(&gPlayer[player]);

    bot->values[(off > 0) ? ACT_LOOK_DOWN : ACT_LOOK_UP] = MIN(klabs(off) / FULL_STICK_ANGLE, 1.0f);
}

static s32 distance_to(s16 player, s32 x, s32 y)
{
    return findDistance2D(x - gPlayer[player].xpos, y - gPlayer[player].ypos);
}

static bool is_skin_taken(s16 player, s32 skin)
{
    s16 other;

    for (other = 0; other < gPlayerCount; other++)
    {
        bool settled = bots_is_bot(other) ? sBots[other].hasSkin : (gCharacterSelect[other] != CHARACTER_SELECT_SKIN);

        if ((other != player) && settled && (gPlayer[other].skin == skin))
            return true;
    }
    return false;
}

static void pick_skin(s16 player)
{
    s32 choices[SKIN_COUNT];
    s32 count = 0;
    s32 skin;

    for (skin = 0; skin < SKIN_COUNT; skin++)
        if ((DUKE_SKINS & gUnlockedSkin & (1u << skin)) && !is_skin_taken(player, skin))
            choices[count++] = skin;

    if (count > 0)
        gPlayer[player].skin = choices[krand() % count];
    sBots[player].hasSkin = true;
}

static u8 pick_smaller_team(s16 player)
{
    s32 members[TEAM_COUNT] = { 0 };
    s16 other;

    for (other = 0; other < gPlayerCount; other++)
        if ((other != player) &&
            ((gCharacterSelect[other] == CHARACTER_SELECT_DONE) || (bots_is_bot(other) && (other < player))))
            members[gPlayerTeam[other] != 0]++;
    return members[1] < members[0];
}

static void choose_in_lobby(Bot *bot, s16 player)
{
    s16 human;

    for (human = 0; human < bots_count_humans(); human++)
        if (gCharacterSelect[human] != CHARACTER_SELECT_DONE)
            return;

    if (!bot->hasSkin)
    {
        pick_skin(player);
        return;
    }
    if (gCharacterSelect[player] == CHARACTER_SELECT_TEAM)
        gPlayerTeam[player] = pick_smaller_team(player);
    bot->values[ACT_MENU_CONFIRM] = press_every(CONFIRM_EVERY_TICKS);
}

static bool is_opponent(s16 player, s16 other)
{
    if ((other == player) || player_is_dead(&gPlayer[other]) || (gCharacterSelect[other] != CHARACTER_SELECT_DONE))
        return false;
    return (gGameType != GAME_TYPE_TEAM) || (gPlayerTeam[other] != gPlayerTeam[player]);
}

static s16 find_opponent(s16 player)
{
    s16 best = -1;
    s16 other;

    for (other = 0; other < gPlayerCount; other++)
    {
        const Player *them = &gPlayer[other];

        if (!is_opponent(player, other) ||
            !player_can_see(&gPlayer[player], them->xpos, them->ypos, them->zpos, them->cursectnum))
            continue;
        if ((best < 0) ||
            (distance_to(player, them->xpos, them->ypos) < distance_to(player, gPlayer[best].xpos, gPlayer[best].ypos)))
            best = other;
    }
    return best;
}

static void fight(Bot *bot, s16 player, s16 target)
{
    const Player *me = &gPlayer[player];
    const Player *them = &gPlayer[target];
    s32 away = distance_to(player, them->xpos, them->ypos);
    s32 heading = getAngle(them->xpos - me->xpos, them->ypos - me->ypos);
    f32 drop = (f32)(them->zpos - me->zpos) / HEIGHT_PER_LENGTH;

    turn(bot, player, heading);
    look(bot, player, (s32)(atan2f(drop, (f32)MAX(away, 1)) * ANGLE_PER_RADIAN));
    if (klabs(angle_delta(me->ang, heading)) < AIM_CONE_ANGLE)
        bot->values[ACT_FIRE] = 1.0f;

    if (away > TOO_FAR_UNITS)
        bot->values[ACT_MOVE_FORWARD] = 1.0f;
    else if (away < TOO_NEAR_UNITS)
        bot->values[ACT_MOVE_BACK] = 1.0f;

    if (--bot->strafeTicks <= 0)
    {
        bot->strafe = (krand() % STRAFE_WAY_COUNT) - 1;
        bot->strafeTicks = STRAFE_TICKS;
    }
    if (bot->strafe != 0)
        bot->values[(bot->strafe > 0) ? ACT_STRAFE_RIGHT : ACT_STRAFE_LEFT] = 1.0f;
    bot->heading = heading;
    bot->roamTicks = 0;
}

static s32 track_progress(Bot *bot, s16 player, s32 towardKind, s32 towardId, s32 x, s32 y)
{
    s32 away = distance_to(player, x, y);

    if ((towardKind != bot->towardKind) || (towardId != bot->towardId) || (away < bot->nearest - PROGRESS_UNITS))
    {
        bot->towardKind = towardKind;
        bot->towardId = towardId;
        bot->nearest = away;
        bot->stalledTicks = 0;
    }
    return bot->stalledTicks++;
}

static void walk(Bot *bot, s16 player, s32 heading, bool jumpAndUse)
{
    turn(bot, player, heading);
    look(bot, player, 0);
    bot->values[ACT_MOVE_FORWARD] = 1.0f;
    if (jumpAndUse)
        bot->values[ACT_JUMP] = bot->values[ACT_USE] = press_every(UNSTICK_EVERY_TICKS);
}

static s32 find_open_heading(const Bot *bot, s16 player)
{
    const Player *me = &gPlayer[player];
    s32 best = bot->heading;
    s32 bestScore = -1;
    s32 ray;

    for (ray = 0; ray < RAY_COUNT; ray++)
    {
        s32 heading = (ray * ANGLE_FULL_TURN) / RAY_COUNT;
        s16 sector, wall, sprite;
        s32 x, y, z, score;

        hitScan(me->xpos, me->ypos, me->zpos, me->cursectnum, (table_cos(heading) * RAY_LENGTH_UNITS) >> SINE_SHIFT,
                (table_sin(heading) * RAY_LENGTH_UNITS) >> SINE_SHIFT, 0, &sector, &wall, &sprite, &x, &y, &z,
                CLIPMASK_HITSCAN);
        if (sector < 0)
            continue;

        score = distance_to(player, x, y) - (klabs(angle_delta(bot->heading, heading)) * TURN_COST) +
                (krand() % WHIM_UNITS);
        if (score > bestScore)
        {
            bestScore = score;
            best = heading;
        }
    }
    return best;
}

static void roam(Bot *bot, s16 player)
{
    const Player *me = &gPlayer[player];

    if (--bot->roamTicks <= 0)
    {
        bot->heading = find_open_heading(bot, player);
        bot->roamTicks = ROAM_TICKS;
    }
    if ((bot->roamTicks == ROAM_TICKS) || (bot->towardKind != TOWARD_HEADING) ||
        (distance_to(player, bot->roamX, bot->roamY) > PROGRESS_UNITS))
    {
        bot->towardKind = TOWARD_HEADING;
        bot->roamX = me->xpos;
        bot->roamY = me->ypos;
        bot->stalledTicks = 0;
    }
    walk(bot, player, bot->heading, bot->stalledTicks++ > STUCK_AFTER_TICKS);
}

static s32 collect_goals(s16 player, BotGoal *list)
{
    const Actor *actor = player_actor(player);
    bool chaseKing = (gGameType == GAME_TYPE_KING) && (gKingPlayer >= 0) && (gKingPlayer != player);
    s32 count = 0;
    s16 other, sprite;

    for (other = 0; other < gPlayerCount; other++)
        if (is_opponent(player, other) && (!chaseKing || (other == gKingPlayer)))
            list[count++] =
                (BotGoal){ gPlayer[other].cursectnum, GOAL_OPPONENT, gPlayer[other].xpos, gPlayer[other].ypos };

    if ((sWorth[ACTOR_WEAPON(actor)] >= MIN_WEAPON_WORTH) && (ACTOR_HEALTH(actor) >= MIN_HEALTH))
        return count;

    for (sprite = gHeadSpriteStat[STAT_PICKUP]; (sprite >= 0) && (count < GOALS_MAX); sprite = gNextSpriteStat[sprite])
        if (gGameTicks >= sIgnoredUntil[player][sprite])
            list[count++] = (BotGoal){ gpSprite[sprite].sectnum, sprite, gpSprite[sprite].x, gpSprite[sprite].y };
    return count;
}

static bool travel(Bot *bot, s16 player)
{
    BotGoal list[GOALS_MAX];
    const Player *me = &gPlayer[player];
    s32 count = collect_goals(player, list);
    s32 x = 0;
    s32 y = 0;
    s32 rise = 0;
    s32 portal = -1;
    s32 goal = -1;
    s32 sector, stalled, i;

    if (count == 0)
        return false;
    memset(sIsGoal, 0, sizeof(sIsGoal));
    for (i = 0; i < count; i++)
        if ((list[i].sector >= 0) && (list[i].sector < gNumSectors))
            sIsGoal[list[i].sector] = 1;

    sector = route_find_step(me->cursectnum, sIsGoal, &x, &y, &rise, &portal);
    if (sector < 0)
        return false;

    if (sector == me->cursectnum)
        for (i = 0; i < count; i++)
            if ((list[i].sector == sector) &&
                ((goal < 0) || (distance_to(player, list[i].x, list[i].y) < distance_to(player, x, y))))
            {
                goal = i;
                x = list[i].x;
                y = list[i].y;
            }

    if (goal < 0)
        stalled = track_progress(bot, player, TOWARD_PORTAL, portal, x, y);
    else
        stalled = track_progress(bot, player, TOWARD_SPRITE, list[goal].sprite, x, y);
    if ((stalled > PATIENCE_TICKS) && (goal < 0))
        route_avoid(portal);
    if ((stalled > PATIENCE_TICKS) && (goal >= 0) && (list[goal].sprite != GOAL_OPPONENT))
        sIgnoredUntil[player][list[goal].sprite] = gGameTicks + IGNORE_TICKS;

    walk(bot, player, getAngle(x - me->xpos, y - me->ypos),
         (stalled > STUCK_AFTER_TICKS) ||
             ((goal < 0) && (rise > STEP_UP_Z_UNITS) && (distance_to(player, x, y) < JUMP_REACH_UNITS)));
    bot->heading = me->ang;
    return true;
}

static s16 get_favourite_weapon(s16 player)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sFavourites); i++)
        if (sFavourites[i].picnum == gCharacterSkins[gPlayer[player].skin].picnum)
            return sFavourites[i].weapon;
    return SKIN_WEAPON(&gCharacterSkins[gPlayer[player].skin]);
}

static s16 find_best_weapon(s16 player)
{
    s16 best = WEAPON_FISTS;
    s32 bestWorth = -1;
    s16 favourite = get_favourite_weapon(player);
    s16 weapon;

    for (weapon = 0; weapon < WEAPON_COUNT; weapon++)
    {
        s32 worth = sWorth[weapon] + ((weapon == favourite) ? FAVOURITE_WORTH : 0);

        if (((weapon != WEAPON_FISTS) && (sWorth[weapon] == 0)) || !canUseWeapon(player, weapon))
            continue;
        if (worth > bestWorth)
        {
            bestWorth = worth;
            best = weapon;
        }
    }
    return best;
}

static void think(s16 player)
{
    Bot *bot = &sBots[player];
    s16 target;

    memset(bot->values, 0, sizeof(bot->values));
    if (gCharacterSelect[player] != CHARACTER_SELECT_DONE)
    {
        choose_in_lobby(bot, player);
        return;
    }
    if (player_is_dead(&gPlayer[player]))
    {
        bot->deadTicks++;
        /* The ice shatters a second after this delay, and a respawn would skip it. */
        if ((bot->deadTicks >= RESPAWN_AFTER_TICKS) && !(player_actor(player)->flag & ACTOR_FROZEN))
            bot->values[ACT_MENU_CONFIRM] = 1.0f;
        return;
    }
    bot->deadTicks = 0;

    if (player_weapon(player) != find_best_weapon(player))
        bot->values[ACT_NEXT_WEAPON] = press_every(SWITCH_EVERY_TICKS);
    target = find_opponent(player);
    if (target >= 0)
        fight(bot, player, target);
    else if (!travel(bot, player))
        roam(bot, player);
}

s32 bots_count_humans(void)
{
    return gPlayerCount - sBotCount;
}

bool bots_is_bot(s16 player)
{
    return (player >= bots_count_humans()) && (player < gPlayerCount);
}

f32 bots_get_action_value(s16 player, s32 action)
{
    return sBots[player].values[action];
}

void bots_request(s32 count)
{
    sRequested = count;
}

void bots_load_map(void)
{
    memset(sBots, 0, sizeof(sBots));
    memset(sIgnoredUntil, 0, sizeof(sIgnoredUntil));
    route_load_map();
    sBotCount = ((gPlayerCount > 1) && !gCoop) ? MIN(sRequested, gPlayerCount) : 0;
}

void bots_tick(void)
{
    s16 player;

    for (player = bots_count_humans(); player < gPlayerCount; player++)
        think(player);
}
