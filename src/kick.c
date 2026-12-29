#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/41940.h"
#include "code0/6D9E0.h"
#include "code0/code0.h"
#include "code0/pragmas.h"

#include "anim.h"
#include "configfile.h"
#include "coop.h"
#include "corpse.h"
#include "crouch.h"
#include "firstperson.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "kick_anim.h"
#include "player_state.h"
#include "pose.h"
#include "weapon.h"
#include "kick.h"

#define STRIKE_TICK       12
#define REST_TICKS        3
/* a held kick jumps from the first of these frames back to the second. The leg is about as low in both */
#define REPEAT_FROM_FRAME 20
#define REPEAT_TO_FRAME   3

#define PUNCH_TICKS       16
#define PUNCH_COCKED_TICK 4.0f
#define PUNCH_THROWN_TICK 8.0f
#define PUNCH_HUNG_TICK   10.0f
#define PUNCH_STRIKE_TICK 7
#define PUNCH_LEAD_TICKS  2.0f
#define BLEND_IN_TICKS    3
#define BLEND_OUT_TICKS   7

#define SMASH_LIFTED_DEGREES (-30.0f)
#define SMASH_BACK_DEGREES   (-35.0f)
#define SMASH_ACROSS_DEGREES 35.0f
#define SWING_AXES           3

#define FIST_REACH        0x200
#define KICK_REACH_SCALE  2
#define KICK_HALF_ANGLE   171 /* About 30 degrees to either side. */
#define KICK_MOST_TARGETS 32
#define DEFAULT_MID_HEIGHT 0x2000
#define SIGHT_HEIGHT      0x2000
#define SLOPE_ONE         16384
#define PUFF_STANDOFF     120

typedef struct {
    s16 limb;
    bool added;
    f32 cocked[SWING_AXES], thrown[SWING_AXES];
} Swing;

typedef enum { BLOW_PUNCH, BLOW_SMASH, BLOW_COUNT } Blow;

typedef struct {
    s16 ticks, resting;
    bool swingsArms;
    Blow blow;
} Kick;

/* the arm is frames 6 and 11 of the game's own fist animation */
static const Swing sPunch[] = {
    { LIMB_TORSO, true, { -20.0f, 2.0f, -13.0f }, { 18.0f, 13.0f, 10.0f } },
    { LIMB_RIGHT_UPPER_ARM, false, { -48.0f, -26.0f, 27.0f }, { 58.0f, -32.0f, 76.0f } },
    { LIMB_RIGHT_FOREARM, false, { 11.0f, -134.0f, -12.0f }, { 2.0f, -28.0f, 27.0f } },
};

static const Swing sSmash[] = {
    { LIMB_TORSO, true, { -35.0f, 0.0f, 0.0f }, { 35.0f, 8.0f, 0.0f } },
    { LIMB_LEFT_UPPER_ARM,
      false,
      { -5.0f + SMASH_BACK_DEGREES, -50.0f + SMASH_LIFTED_DEGREES, 24.0f },
      { -5.0f + SMASH_ACROSS_DEGREES, -50.0f + SMASH_LIFTED_DEGREES, 24.0f } },
    { LIMB_LEFT_FOREARM, false, { 56.0f, -16.0f, 32.0f }, { 56.0f, -16.0f, 32.0f } },
    { LIMB_RIGHT_UPPER_ARM,
      false,
      { SMASH_BACK_DEGREES, 7.0f + SMASH_LIFTED_DEGREES, 5.0f },
      { SMASH_ACROSS_DEGREES, 7.0f + SMASH_LIFTED_DEGREES, 5.0f } },
    { LIMB_RIGHT_FOREARM, false, { 0.0f, -98.0f, -28.0f }, { 0.0f, -98.0f, -28.0f } },
};

static const struct {
    const Swing *swings;
    s32 count;
} sBlows[BLOW_COUNT] = {
    [BLOW_PUNCH] = { sPunch, ARRAY_COUNT(sPunch) },
    [BLOW_SMASH] = { sSmash, ARRAY_COUNT(sSmash) },
};

static Kick sKicking[MAXPLAYERS];
static bool sStriking;
static bool sSweeping;
static s16 sAimAt = -1;
static s16 sStruck[KICK_MOST_TARGETS];
static s32 sStruckCount;

static const s16 sTargetStats[] = { STAT_ENEMY, STAT_PLAYER, STAT_BOSS };

static bool is_grounded(s16 player)
{
    return player_is_on_floor(&gPlayer[player]) && (gJumpWindup[player] == NO_JUMP);
}

static bool is_at_water_surface(const Player *who)
{
    return player_can_act(who) && player_is_at_surface(who) && !player_is_underwater(who) && !player_is_on_ladder(who);
}

static bool can_swing(const Player *who)
{
    return player_has_hands_free(who) || (is_at_water_surface(who) && !player_is_in_vent(who) &&
                                          !player_is_scoped(who) && !player_is_knocked_down(who));
}

static bool shows_kick(const Anim *anim, s16 fadingFrame, const Anim *fading)
{
    return kick_anim_is_kick(anim) || ((fadingFrame != -1) && kick_anim_is_kick(fading));
}

static s32 body_middle(const SpriteType *spr, s16 sprite)
{
    ModelInfo box;
    ModelInfo *model = (spr->cstat & CSTAT_MODEL) ? prop_model(spr->picnum) : NULL;

    if (model == NULL)
        return spr->z - DEFAULT_MID_HEIGHT;
    model = corpse_get_hit_box(sprite, model, &box);
    return spr->z - (((model->zmin + model->zmax) * spr->yrepeat * (s32)HEIGHT_PER_UNIT) / (2 * XREPEAT_FULL_SIZE));
}

static bool in_arc(const SpriteType *kicker, s16 heading, s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    s32 x = spr->x - kicker->x, y = spr->y - kicker->y;
    s32 reach = FIST_REACH * KICK_REACH_SCALE;

    if ((sprite == kicker - gpSprite) || !(spr->cstat & CSTAT_HITSCAN) || (spr->cstat & CSTAT_INVISIBLE))
        return false;
    if ((spr->statnum == STAT_PLAYER) &&
        (player_is_dead(&gPlayer[SPRITE_OWNER(spr)]) || coop_blocks_damage(SPRITE_OWNER(spr), kicker - gpSprite)))
        return false;
    if (((klabs_(x) + klabs_(y)) >= reach) ||
        (klabs_(body_middle(spr, sprite) - kicker->z) >= (reach * HEIGHT_PER_LENGTH)))
        return false;
    if (klabs_(getAngleDelta(heading, getAngle(x, y))) > KICK_HALF_ANGLE)
        return false;
    return canSee(spr->x, spr->y, spr->z - SIGHT_HEIGHT, spr->sectnum, kicker->x, kicker->y, kicker->z - SIGHT_HEIGHT,
                  kicker->sectnum);
}

static s32 find_targets(s16 player, s16 *targets)
{
    const SpriteType *kicker = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    s32 count = 0;
    s32 i;
    s16 j;

    for (i = 0; i < ARRAY_COUNT(sTargetStats); i++)
        for (j = gHeadSpriteStat[sTargetStats[i]]; (j >= 0) && (count < KICK_MOST_TARGETS); j = gNextSpriteStat[j])
            if (in_arc(kicker, gPlayer[player].ang, j))
                targets[count++] = j;
    return count;
}

static void strike(s16 player, bool sweeps)
{
    Actor *actor = player_actor(player);
    u32 lit = actor->flag & ACTOR_MUZZLE_LIGHT;
    s16 targets[KICK_MOST_TARGETS];
    s32 count = sweeps ? find_targets(player, targets) : 0;
    s32 i = 0;

    sStriking = true;
    sSweeping = sweeps;
    sStruckCount = 0;
    do
    {
        sAimAt = (i < count) ? targets[i] : -1;
        fireWeapon(PLAYER_SPRITE(&gPlayer[player]), WEAPON_FISTS, 0, 0, 0);
    } while (++i < count);
    sAimAt = -1;
    sSweeping = false;
    sStriking = false;
    /* fireWeapon lit the muzzle flash of the held gun */
    actor->flag = (actor->flag & ~ACTOR_MUZZLE_LIGHT) | lit;
}

static void hurry(s16 player, s16 blend)
{
    Pose *pose = player_pose(player);

    if (kick_shows_leg(PLAYER_SPRITE(&gPlayer[player])))
        anim_hurry_blend(pose, false, blend);
    if (shows_kick(POSE_UPPER_ANIM(pose), POSE_UPPER_FADING_FRAME(pose), POSE_UPPER_FADING_ANIM(pose)))
        anim_hurry_blend(pose, true, blend);
}

static bool repeat(s16 player)
{
    Pose *pose = player_pose(player);

    if (!kick_anim_is_kick(POSE_LOWER_ANIM(pose)) || (POSE_LOWER_FRAME(pose) != REPEAT_FROM_FRAME))
        return false;

    POSE_LOWER_FRAME(pose) = REPEAT_TO_FRAME;
    if (kick_anim_is_kick(POSE_UPPER_ANIM(pose)))
        POSE_UPPER_FRAME(pose) = REPEAT_TO_FRAME;
    return true;
}

void kick_tick(s16 player, bool controlled)
{
    Kick *kick = &sKicking[player];
    bool held = controlled && configQuickMelee && input_player_down(player, ACT_KICK);

    if (!player_has_actor(player))
        return;

    if (kick->ticks > 0)
    {
        s16 length = kick->swingsArms ? PUNCH_TICKS : KICK_FRAMES;

        if (!can_swing(&gPlayer[player]) || (gJumpWindup[player] != NO_JUMP))
            kick->ticks = length;
        else if (kick->ticks == (kick->swingsArms ? PUNCH_STRIKE_TICK : STRIKE_TICK))
            strike(player, !kick->swingsArms);
        else if (!kick->swingsArms && held && is_grounded(player) && repeat(player))
            kick->ticks -= REPEAT_FROM_FRAME - REPEAT_TO_FRAME;
        if (++kick->ticks > length)
        {
            kick->ticks = 0;
            kick->resting = held ? 0 : REST_TICKS;
        }
    }
    else if (kick->resting > 0)
        kick->resting--;
    else if (held && can_swing(&gPlayer[player]) && (is_grounded(player) || is_at_water_surface(&gPlayer[player])))
    {
        kick->swingsArms = crouch_is_on(player) || is_at_water_surface(&gPlayer[player]);
        kick->blow = firstperson_holds_long(player) ? BLOW_SMASH : BLOW_PUNCH;
        kick->ticks = 1;
    }

    hurry(player, (kick->ticks > 0) ? BLEND_IN_TICKS : BLEND_OUT_TICKS);
}

void kick_load_map(void)
{
    memset(sKicking, 0, sizeof(sKicking));
}

void kick_legs(s16 player, Anim **moving, Anim **still)
{
    Hold hold;

    if ((sKicking[player].ticks > 0) && !sKicking[player].swingsArms && anim_hold_of(*still, &hold))
        *moving = *still = kick_anim_of(hold, KICK_OUTSIDE);
}

bool kick_is_striking(void)
{
    return sStriking;
}

s32 kick_fist_reach(s32 reach)
{
    return sSweeping ? (reach * KICK_REACH_SCALE) : reach;
}

void kick_aim_fist(s32 x, s32 y, s32 z, s16 *heading, s32 *slope)
{
    const SpriteType *spr;
    s32 along;

    if (sAimAt < 0)
        return;
    spr = &gpSprite[sAimAt];
    along = findDistance2D(spr->x - x, spr->y - y);
    if (along < 1)
        along = 1;
    *heading = getAngle(spr->x - x, spr->y - y);
    *slope = (s32)(((s64)(body_middle(spr, sAimAt) - z) * SLOPE_ONE) / along);
}

void kick_fist_puff(s32 x, s32 y, s32 z, s16 sector, s16 back, s16 sprite, s16 wall)
{
    if (sStriking && configQuickMelee && ((sprite >= 0) || (wall >= 0)))
        spawnEffectAhead(x, y, z, sector, PUFF_STANDOFF, back, EFFECT_BULLET_PUFF, 0);
}

bool kick_fist_lands(s16 sprite)
{
    s32 i;

    if (!sSweeping || (sprite < 0))
        return true;
    for (i = 0; i < sStruckCount; i++)
        if (sStruck[i] == sprite)
            return false;
    if (sStruckCount < KICK_MOST_TARGETS)
        sStruck[sStruckCount++] = sprite;
    return true;
}

bool kick_shows_leg(s16 sprite)
{
    const Pose *pose = sprite_pose(sprite);

    return shows_kick(POSE_LOWER_ANIM(pose), POSE_LOWER_FADING_FRAME(pose), POSE_LOWER_FADING_ANIM(pose));
}

Anim *kick_from_inside(const Anim *shown, const Anim *stand)
{
    Hold held;

    return (kick_anim_is_kick(shown) && anim_hold_of(stand, &held)) ? kick_anim_of(held, KICK_INSIDE) : NULL;
}

void kick_punch_pose(s16 sprite, s16 limb, u16 *angles)
{
    s16 player = sprite_player(sprite);
    const Kick *kick;
    const Swing *swing;
    f32 at, weight, thrown;
    s32 i, turn;

    if (player < 0)
        return;

    kick = &sKicking[player];
    if (!kick->swingsArms || (kick->ticks == 0))
        return;

    at = kick->ticks - PUNCH_LEAD_TICKS + pose_get_blend();
    weight = anim_ease(at, 0.0f, PUNCH_COCKED_TICK - 1.0f) - anim_ease(at, PUNCH_HUNG_TICK, PUNCH_TICKS - 1.0f);
    thrown = anim_ease(at, PUNCH_COCKED_TICK - 1.0f, PUNCH_THROWN_TICK);
    swing = sBlows[kick->blow].swings;
    for (i = 0; i < sBlows[kick->blow].count; i++, swing++)
    {
        if (swing->limb != limb)
            continue;

        for (turn = 0; turn < SWING_AXES; turn++)
        {
            f32 aimed = ANIM_TURN(swing->cocked[turn] + ((swing->thrown[turn] - swing->cocked[turn]) * thrown));

            if (swing->added)
                angles[turn] += (s16)(aimed * weight);
            else
                angles[turn] = lerpAngle(angles[turn], (u16)(s16)aimed, weight);
        }
    }
}
