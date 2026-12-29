#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/4600.h"
#include "code0/17B30.h"
#include "code0/pragmas.h"
#include "code0/code0.h"
#include "static/mapinfo.h"

#include "anim.h"
#include "configfile.h"
#include "crouch_walk.h"
#include "framing.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "weapon.h"
#include "crouch.h"

#define SETTLED_WITHIN   0x100
#define HEIGHT_EASE      6
#define LEAP_HEIGHT_EASE 2
#define BLEND_TICKS      6
/* The game sinks a wading player twice as far as it holds a floating player's eyes above water. */
#define WADING_DEPTH     (2 * CROUCHED_HEIGHT)
#define TILE_WATER_LEVEL 15
#define STAT_TELEPORTER  9

typedef enum {
    PHASE_STANDING,
    PHASE_DOWN,
    PHASE_RISING,
    PHASE_LEAPING,
} Phase;

typedef struct {
    Phase phase;
    bool moving, wasHeld, cramped;
} Stance;

typedef struct {
    s16 map;
    s16 sector;
    s32 floorOffsetZ;
    s32 ceilingOffsetZ;
} Patch;

static const Patch sPatches[] = {
    /* closes the window overlooking the balloon at the start of the level */
    { MAP_WETWORLD, 124, -6144, 0 },
    { MAP_WETWORLD, 125, -6144, 0 },
    { MAP_WETWORLD, 126, -6144, 0 },
    /* closes the jail window overlooking the courtyard at the start of the level */
    { MAP_JAIL_BREAK, 108, -5120, 2048 },
    /* opens a path around the fort, where the player could get trapped */
    { MAP_FORT_ROSWELL, 383, 40000, 0 },
};

static Stance sStances[MAXPLAYERS];
static bool sPatched;

static void patch_level(bool wanted)
{
    s32 sign = wanted ? 1 : -1;
    s32 i;

    if (wanted == sPatched)
        return;

    sPatched = wanted;
    for (i = 0; i < ARRAY_COUNT(sPatches); i++)
    {
        const Patch *patch = &sPatches[i];

        if (patch->map != gMapNum)
            continue;

        gpSector[patch->sector].floorz += sign * patch->floorOffsetZ;
        gpSector[patch->sector].ceilingz += sign * patch->ceilingOffsetZ;
        floorUpdateZ(patch->sector);
        updateCeilZ(patch->sector);
    }
}

static bool winding_up(s16 player)
{
    return (sStances[player].phase == PHASE_LEAPING) && (gJumpWindup[player] > 0);
}

static s16 squat_frame(void)
{
    Anim *jump = &gAnimJumpStanding;
    s16 frame;
    s16 lowest = 0;

    loadAnim(jump);
    for (frame = 1; frame < anim_frames(jump); frame++)
        if (ROOT_KEY_Z(&ANIM_ROOT_KEYS(jump)[frame]) < ROOT_KEY_Z(&ANIM_ROOT_KEYS(jump)[lowest]))
            lowest = frame;
    return lowest;
}

static void hold_pose(s16 player)
{
    Pose *pose = player_pose(player);
    s16 settled = anim_frames(&gAnimCrouch) - 1;
    s16 blend = BLEND_TICKS;

    if (POSE_LOWER_ANIM(pose) == &gAnimCrouch)
        POSE_LOWER_FRAME(pose) = settled;
    if (POSE_UPPER_ANIM(pose) == &gAnimCrouch)
        POSE_UPPER_FRAME(pose) = settled;
    if (winding_up(player))
    {
        s16 squat = squat_frame();
        s16 windup = JUMP_STANDING_WINDUP_TICKS - 1 - gJumpWindup[player];
        s16 frame = MAX(windup, squat);

        blend = MAX(blend, squat - windup);
        if (POSE_LOWER_ANIM(pose) == &gAnimJumpStanding)
            POSE_LOWER_FRAME(pose) = frame;
        if (POSE_UPPER_ANIM(pose) == &gAnimJumpStanding)
            POSE_UPPER_FRAME(pose) = frame;
    }

    anim_hurry_blend(pose, false, blend);
    anim_hurry_blend(pose, true, blend);
}

static void keep_view(s16 player)
{
    Player *who = &gPlayer[player];
    Stance *stance = &sStances[player];
    bool cramped = (stance->phase == PHASE_DOWN) && !player_has_room_to_stand(who);

    if (cramped && !stance->cramped)
        PLAYER_CAMERA_DISTANCE(who) = 0;
    if (cramped)
        who->third_person = false;
    else if (stance->cramped && !player_is_scoped(who))
        who->third_person = PLAYER_THIRD_PERSON_SETTING(who);
    stance->cramped = cramped;
}

/* the game's getWaterLevel also notes the water's flow, which only the game's own tick should set */
static bool water_level(s16 sector, s32 *level)
{
    s16 i;

    for (i = gHeadSpriteSect[sector]; i >= 0; i = gNextSpriteSect[i])
    {
        if (gpSprite[i].picnum == TILE_WATER_LEVEL)
        {
            *level = gpSprite[i].z;
            return true;
        }
    }
    return false;
}

/* Crouching in a shallow pool can set the same surface flag as floating in deep water. */
static bool is_afloat(const Player *who)
{
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(who)];
    s32 level;
    s16 i;

    if (!player_is_at_surface(who) || (who->cursectnum < 0))
        return false;
    switch (SECTOR_LOTAG(&gpSector[who->cursectnum]))
    {
    case SECTOR_WATER_SURFACE:
        for (i = gHeadSpriteSect[who->cursectnum]; i >= 0; i = gNextSpriteSect[i])
            if (gpSprite[i].statnum == STAT_TELEPORTER)
                return true;
        return false;
    case SECTOR_UNDERWATER: /* any water with a level marker, pools included */
        return !water_level(who->cursectnum, &level) ||
               (getFlorzOfSlope(who->cursectnum, body->x, body->y) - level >= WADING_DEPTH);
    default:
        return true;
    }
}

void crouch_tick(s16 player, bool controlled)
{
    Player *who = &gPlayer[player];
    Stance *stance = &sStances[player];
    bool able = player_can_act(who) && !player_is_on_ladder(who);
    bool swimming = player_is_underwater(who) || is_afloat(who);
    bool canCrouch = able && !swimming;
    bool held = controlled && !player_is_scoped(who) && input_player_down(player, ACT_CROUCH);
    bool pressed = input_went_down(held, &stance->wasHeld);

    patch_level(configManualCrouch);
    if (stance->phase == PHASE_DOWN)
    {
        player_hold_off_taunt(who);
        if (!canCrouch || ((!configManualCrouch || pressed) && player_has_room_to_stand(who)))
            stance->phase = PHASE_RISING;
    }
    else if (configManualCrouch && canCrouch && pressed)
        stance->phase = PHASE_DOWN;

    if (configManualCrouch && able && swimming && held)
        who->zvect = MIN(who->zvect + PLAYER_DIVE_STEP, PLAYER_DIVE_MAX);
    if ((stance->phase != PHASE_STANDING) && player_has_actor(player))
        hold_pose(player);
    keep_view(player);
}

s32 crouch_speed(s16 player, s32 top)
{
    const Player *who = &gPlayer[player];

    /* The game has already slowed a wading player as much as a crawl would. */
    if (!crouch_is_on(player) || player_is_in_vent(who) || player_is_at_surface(who))
        return top;
    return top / PLAYER_CRAWL_SLOWDOWN;
}

void crouch_legs(s16 player, Anim **moving, Anim **still)
{
    if (sStances[player].phase == PHASE_DOWN)
        *moving = *still = sStances[player].moving ? crouch_walk_anim() : &gAnimCrouch;
}

bool crouch_is_on(s16 player)
{
    return (sStances[player].phase == PHASE_DOWN) || winding_up(player);
}

void crouch_load_map(void)
{
    memset(sStances, 0, sizeof(sStances));
    sPatched = false;
    patch_level(configManualCrouch);
}

bool crouch_is_cramped(s16 player)
{
    return sStances[player].cramped;
}

bool crouch_ease_height(s16 player, s32 height)
{
    Stance *stance = &sStances[player];
    s32 target = crouch_is_on(player) ? CROUCHED_HEIGHT : height;
    s32 ease = (stance->phase == PHASE_LEAPING) ? LEAP_HEIGHT_EASE : HEIGHT_EASE;
    s32 step = (target - PLAYER_EYE_HEIGHT(&gPlayer[player])) / ease;

    if (stance->phase == PHASE_STANDING)
        return false;

    PLAYER_EYE_HEIGHT(&gPlayer[player]) += step;
    gPlayer[player].zpos -= step;
    if (!crouch_is_on(player) && (klabs(height - PLAYER_EYE_HEIGHT(&gPlayer[player])) < SETTLED_WITHIN))
        stance->phase = PHASE_STANDING;
    return true;
}

/* Wading sinks the player by exactly the height a crouch takes off. Crouching trades one for the other, so
   the eye stays where wading put it instead of dropping through the floor, and only the body gets shorter. */
s32 crouch_wading_depth(s16 player, s32 depth)
{
    if (sStances[player].phase == PHASE_STANDING)
        return depth;
    return MAX(depth - MAX(STANDING_HEIGHT - PLAYER_EYE_HEIGHT(&gPlayer[player]), 0), 0);
}

void crouch_leap(s16 player)
{
    if (sStances[player].phase != PHASE_DOWN)
        return;

    if (!player_has_room_to_stand(&gPlayer[player]))
    {
        gJumpWindup[player] = NO_JUMP;
        gJumpStarted[player] = 0;
        return;
    }
    sStances[player].phase = PHASE_LEAPING;
}

s32 crouch_camera_rise(s16 player)
{
    const Player *who = &gPlayer[player];

    if ((sStances[player].phase == PHASE_STANDING) || !who->third_person || framing_is_over_shoulder())
        return 0;
    return STANDING_HEIGHT - PLAYER_EYE_HEIGHT(who);
}

void crouch_keep_stature(s16 player)
{
    if (sStances[player].phase == PHASE_DOWN)
        gpSprite[PLAYER_SPRITE(&gPlayer[player])].yrepeat = STANDING_HEIGHT / HEIGHT_PER_REPEAT;
}

void crouch_show_true_heights(bool shown)
{
    s16 player;

    for (player = 0; player < gPlayerCount; player++)
    {
        if (!shown)
            crouch_keep_stature(player);
        else if (sStances[player].phase == PHASE_DOWN)
            gpSprite[PLAYER_SPRITE(&gPlayer[player])].yrepeat = PLAYER_EYE_HEIGHT(&gPlayer[player]) / HEIGHT_PER_REPEAT;
    }
}

u8 crouch_claim_strides(s16 player, u8 strides)
{
    Stance *stance = &sStances[player];

    stance->moving = (strides != 0);
    return ((stance->phase == PHASE_DOWN) || (stance->phase == PHASE_LEAPING)) ? 0 : strides;
}

bool crouch_swings_limb(s16 sprite, s16 limb)
{
    s16 player = sprite_player(sprite);

    if ((player < 0) || !limb_is_in_left_arm(limb))
        return false;
    if ((sStances[player].phase != PHASE_DOWN) || !crouch_walk_is_stride(POSE_LOWER_ANIM(sprite_pose(sprite))))
        return false;

    return weapon_is_single(player, ACTOR_WEAPON(sprite_actor(sprite)));
}
