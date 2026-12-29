#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/audio.h"
#include "code0/9410.h"
#include "code0/17B30.h"
#include "code0/7A430.h"
#include "code0/FDE0.h"
#include "code0/graphics.h"
#include "code0/pragmas.h"
#include "code0/code0.h"

#include "anim.h"
#include "casings.h"
#include "computer.h"
#include "configfile.h"
#include "crouch.h"
#include "framing.h"
#include "gamenames.h"
#include "gfx_modes.h"
#include "kick.h"
#include "lights.h"
#include "mathutil.h"
#include "movement.h"
#include "player_state.h"
#include "pose.h"
#include "replacements.h"
#include "throw.h"
#include "toilet.h"
#include "use.h"
#include "vec3.h"
#include "walk_sidestep.h"
#include "weapon.h"
#include "weaponmodel.h"
#include "firstperson.h"

/* First-person arms use a second draw of the player's body with most limbs hidden. */

#define ARMS_VIEW_DEGREES 80.0f
#define NEAR_PLANE        5.0f
#define FAR_PLANE         16384.0f
#define WORLD_AMBIENT     0.25f
#define ARMS_AMBIENT      0.4f

#define RUN_EASE            0.2f
#define RUN_LENGTH_PER_TICK 103.0f
#define BOB_SWAY            2.5f
#define BOB_DIP             (-3.0f)
#define BREATH_TICKS        100.0f
#define BREATH_RISE         0.6f
#define BREATH_TILT_DEGREES 0.4f
#define FOLLOW_BLEND_TICKS  10.0f

#define LOWER_TICKS           3.0f
#define RAISE_TICKS           5.0f
#define SWAP_DROP             (-160.0f)
#define SWAP_TILT_DEGREES     (-35.0f)
#define DETONATOR_RAISE_TICKS 8.0f
#define DETONATOR_LOWER_TICKS 24.0f

#define RECOIL_DECAY 0.7f
#define RECOIL_REST  0.01f
#define RECOIL_MAX   3.0f

#define REST_TILT_DEGREES   (-10.0f)
#define REST_BACK           (-8.0f)
#define THROWN_TILT_DEGREES (-7.0f)
#define THROWN_INWARD       14.0f
#define THROWN_AHEAD        (-12.0f)
#define THROWN_RISE         5.0f

#define LAUNCHER_SEAT { 100.0f, 120.0f, 100.0f }

#define BARREL_RISE            15.0f
#define BARREL_LENGTH          80.0f
#define BARREL_CONVERGE_LENGTH 1500.0f
#define BARREL_PASSES          6
#define BARREL_PROBE_DEGREES   2.0f
#define BARREL_CLOSE_DEGREES   0.05f
#define TILT_MIN_DEGREES       (-60.0f)
#define TILT_MAX_DEGREES       30.0f
#define TURN_MAX_DEGREES       30.0f

#define ARM_REACH_SPARE 0.999f
#define ARM_BEND_LEAST  0.001f

#define KICK_ACROSS 20.0f
#define KICK_RISE   38.0f

#define LAUNCH_CLIP_RADIUS 164
#define LAUNCH_CLIP_HEIGHT 0x80

#define FULL_PACE        0x1000
#define VIEW_REACH       256.0f
#define VIEW_PER_LENGTH  0.5f
#define TWO_PI           ((f32)(2.0 * PI))
#define SHOT_SLOPE_SCALE (16384.0f * 16.0f)

enum { VIEW_ACROSS, VIEW_BELOW, VIEW_AHEAD };
enum { ARM_ACROSS, ARM_BACK, ARM_UP };
enum { ARM_UPPER, ARM_FORE, ARM_WRIST, ARM_PARTS };

typedef enum {
    ARMS_HOLD_BARE = HOLD_BARE,
    ARMS_HOLD_ONE_HANDED = HOLD_ONE_HANDED,
    ARMS_HOLD_PAIR = HOLD_PAIR,
    ARMS_HOLD_LONG = HOLD_LONG,
    ARMS_HOLD_THROWN,
    ARMS_HOLD_COUNT,
} ArmsHold;

typedef struct {
    f32 run, stride, breath, following, raised, detonator;
    f32 recoil[HAND_COUNT];
} Sway;

typedef struct {
    Sway before, now;
    s16 held;
    bool heldPaired, recoiled, fired[HAND_COUNT];
    s32 lastX, lastY;
} Viewer;

typedef struct {
    f32 tilt, shift[3];
    s16 turn; /* Game angle units. Tilt and both Placement angles are in degrees. */
    ArmsHold hold;
    s16 weapon, picnum;
    f32 leftArm[3];
    const Model *model;
} Aim;

typedef struct {
    f32 arms[3], leftArm[3];
    f32 recoil[HAND_COUNT];
    f32 tilt, turn;
    f32 reached[HAND_COUNT][ARM_PARTS][3][3], setBack[HAND_COUNT][3];
    bool reaches[HAND_COUNT], setsBack;
    bool coversLeftHand;
} Placement;

static const u16 sDrawSounds[WEAPON_COUNT] = {
    [WEAPON_BLASTER] = 598,
    [WEAPON_PEACEKEEPER] = 599,
    [WEAPON_CLAW_12] = 598,
    [WEAPON_SAWED_OFF] = 599,
    [WEAPON_MP_10] = 598,
    [WEAPON_RIFLE] = 599,
    [WEAPON_GRENADE_LAUNCHER] = 598,
    [WEAPON_GAS_LAUNCHER] = 598,
    [WEAPON_FREEZETHROWER] = 1572,
    [WEAPON_GATLING_GUN] = 598,
    [WEAPON_GAMMA_CANNON] = 1566,
    [WEAPON_HAVOC] = 253,
    [WEAPON_VOLT_CANNON] = 58,
    [WEAPON_THUNDERSTRIKE] = SOUND_ZOOM_OUT,
    [WEAPON_SNIPER_RIFLE] = 598,
};

/* a seat is where a weapon's grip sits in the view: across, below and ahead of the eye in the map's lengths
   the arms of a hold with no seat stay at rest */
static const f32 sHoldSeats[ARMS_HOLD_COUNT][3] = {
    [ARMS_HOLD_ONE_HANDED] = { 150.0f, 112.0f, 225.0f },
    [ARMS_HOLD_PAIR] = { 150.0f, 112.0f, 225.0f },
    [ARMS_HOLD_LONG] = { 100.0f, 130.0f, 62.0f },
};

/* Foregrip offsets are across, back and up in arm space. Seats use view space. */
static const struct {
    f32 recoil, recoilSingle;
    bool launches, coversHand, leftHandDetonator, reloadTakesLeftHand;
    f32 foregrip[3], seat[3];
    f32 itemRoll, itemPitch, itemHeading, itemMove[3];
} sWeapons[WEAPON_COUNT] = {
    [WEAPON_BLASTER] = { .recoil = 0.2f, .reloadTakesLeftHand = true },
    [WEAPON_PEACEKEEPER] = { .recoil = 0.4f },
    [WEAPON_SAWED_OFF] = { .recoil = 0.4f, .coversHand = true },
    [WEAPON_MP_10] = { .recoil = 0.25f,
                       .recoilSingle = 0.125f,
                       .foregrip = { 0.0f, 0.0f, -6.0f },
                       .seat = { 100.0f, 140.0f, 190.0f } },
    [WEAPON_RIFLE] = { .recoil = 0.4f, .foregrip = { -3.0f, -18.0f, -6.0f } },
    [WEAPON_GRENADE_LAUNCHER] = { .recoil = 0.4f,
                                  .launches = true,
                                  .foregrip = { 0.0f, 0.0f, -16.0f },
                                  .seat = LAUNCHER_SEAT },
    [WEAPON_GAS_LAUNCHER] = { .recoil = 0.4f,
                              .launches = true,
                              .foregrip = { 0.0f, 0.0f, -16.0f },
                              .seat = LAUNCHER_SEAT },
    [WEAPON_PIPEBOMB] = { .leftHandDetonator = true, .itemMove = { -3.0f, 0.0f, -3.0f } },
    [WEAPON_PIPEBOMB_REMOTE] = { .itemMove = { 4.0f, 9.0f, -2.0f } },
    [WEAPON_BOMB] = { .itemRoll = 90.0f, .itemHeading = -18.0f, .itemMove = { 10.0f, 7.0f, -5.0f } },
    [WEAPON_TRIPBOMB] = { .itemPitch = 180.0f, .itemMove = { 37.0f, 0.0f, 0.0f } },
    [WEAPON_FREEZETHROWER] = { .launches = true, .foregrip = { 9.0f, 9.0f, -6.0f }, .seat = LAUNCHER_SEAT },
    [WEAPON_GATLING_GUN] = { .recoil = 0.1f },
    [WEAPON_GAMMA_CANNON] = { .recoil = 0.1f,
                              .launches = true,
                              .coversHand = true,
                              .foregrip = { 6.0f, 18.0f, -10.0f },
                              .seat = LAUNCHER_SEAT },
    [WEAPON_HAVOC] = { .recoil = 0.4f, .launches = true, .seat = { 100.0f, 165.0f, 110.0f } },
    [WEAPON_THUNDERSTRIKE] = { .recoil = 0.4f, .launches = true },
    [WEAPON_SNIPER_RIFLE] = { .recoil = 0.8f, .coversHand = true },
};

static const Aim sAtRest[ARMS_HOLD_COUNT] = {
    [ARMS_HOLD_BARE] = { .tilt = REST_TILT_DEGREES, .hold = ARMS_HOLD_BARE, .weapon = WEAPON_COUNT, .picnum = -1 },
    [ARMS_HOLD_ONE_HANDED] = { .tilt = REST_TILT_DEGREES,
                               .hold = ARMS_HOLD_ONE_HANDED,
                               .weapon = WEAPON_COUNT,
                               .picnum = -1 },
    [ARMS_HOLD_PAIR] = { .tilt = REST_TILT_DEGREES, .hold = ARMS_HOLD_PAIR, .weapon = WEAPON_COUNT, .picnum = -1 },
    [ARMS_HOLD_LONG] = { .tilt = REST_TILT_DEGREES, .hold = ARMS_HOLD_LONG, .weapon = WEAPON_COUNT, .picnum = -1 },
    [ARMS_HOLD_THROWN] = { .tilt = THROWN_TILT_DEGREES,
                           .shift = { THROWN_INWARD, THROWN_AHEAD, THROWN_RISE },
                           .hold = ARMS_HOLD_THROWN,
                           .weapon = WEAPON_COUNT,
                           .picnum = -1 },
};

static const f32 sBarrelEnds[2] = { 0.0f, -BARREL_LENGTH };

/* how far the shoulders sit across, back and up from where the body has them, so the upper arms stay
   out of the view. The hands stay where the game's pose puts them and the arms bend to reach. A long weapon's
   front arm is already stretched to its grip, so its shoulders only drop */
static const f32 sShoulderSetBack[ARMS_HOLD_COUNT][3] = {
    [ARMS_HOLD_ONE_HANDED] = { 0.0f, 30.0f, -10.0f },
    [ARMS_HOLD_PAIR] = { 0.0f, 30.0f, -10.0f },
    [ARMS_HOLD_LONG] = { 0.0f, 0.0f, -30.0f },
};

static const s16 sArmLimbs[HAND_COUNT][ARM_PARTS] = {
    [HAND_RIGHT] = { LIMB_RIGHT_UPPER_ARM, LIMB_RIGHT_FOREARM, LIMB_RIGHT_HAND },
    [HAND_LEFT] = { LIMB_LEFT_UPPER_ARM, LIMB_LEFT_FOREARM, LIMB_LEFT_HAND },
};

static const f32 sRecoilShare[LIMB_COUNT][3] = {
    [LIMB_LEFT_UPPER_ARM] = { -0.20f, 0.55f, -0.25f }, [LIMB_LEFT_FOREARM] = { -0.10f, 0.85f, -0.45f },
    [LIMB_LEFT_HAND] = { 0.08f, 1.00f, -0.55f },       [LIMB_RIGHT_UPPER_ARM] = { 0.20f, 0.55f, -0.25f },
    [LIMB_RIGHT_FOREARM] = { 0.10f, 0.85f, -0.45f },   [LIMB_RIGHT_HAND] = { 0.06f, 0.70f, -0.35f },
};

static Anim *const sBodyMoves[] = {
    &gAnimCrouch,   &gAnimClimb,       &gAnimDive,     &gAnimSurface,  &gAnimSwim,
    &gAnimSwimKick, &gAnimKnockedDown, &gAnimDiveBare, &gAnimSwimBare, &gAnimSwimKickBare,
};

static Viewer sViewers[MAXPLAYERS];
static Aim sAims[MAXPLAYERS][WEAPON_COUNT];

/* set while pose_hold measures the body or locates the muzzle for a shot */
static const Aim *sPosing;
static Matrix4f sPosed[LIMB_COUNT];

static bool sDrawing;
static Placement sPlaced;
static s16 sChosen;
static bool sChosenPaired;

static Mtx sProjection[MAXPLAYERS];
static Mtx sViewing[MAXPLAYERS];
static Mtx sSeated[WEAPON_COUNT];

static bool inside_head(s16 player)
{
    const Player *who = &gPlayer[player];

    return !who->third_person && player_can_act(who) && player_has_actor(player);
}

static s16 clamped_weapon_of(s16 player)
{
    return MIN(player_weapon(player), WEAPON_COUNT - 1);
}

static ArmsHold hold_on(s16 player, s16 weapon)
{
    if (weapon_is_thrown(weapon))
        return ARMS_HOLD_THROWN;
    if ((configTwoHandedHold != TWO_HANDED_OFF) && weapon_is_long_when_single(player, weapon))
        return ARMS_HOLD_LONG;
    return (ArmsHold)weapon_hold(player, weapon);
}

static ArmsHold hold_of(s16 player)
{
    return hold_on(player, clamped_weapon_of(player));
}

static Anim *stand_in(ArmsHold hold)
{
    return anim_stand((hold == ARMS_HOLD_THROWN) ? HOLD_PAIR : (Hold)hold);
}

bool firstperson_shows_arms(s16 player)
{
    return configFirstPersonViewmodels && inside_head(player) && !player_is_scoped(&gPlayer[player]);
}

bool firstperson_holds_long(s16 player)
{
    if (!firstperson_shows_arms(player))
        return weapon_is_long(player, player_weapon(player));
    return hold_of(player) == ARMS_HOLD_LONG;
}

static f32 distance_paced(s16 player, Viewer *viewer)
{
    const Player *who = &gPlayer[player];
    f32 dx = (f32)(who->xpos - viewer->lastX);
    f32 dy = (f32)(who->ypos - viewer->lastY);

    viewer->lastX = who->xpos;
    viewer->lastY = who->ypos;
    return sqrtf(MIN(sqrtf((dx * dx) + (dy * dy)) / RUN_LENGTH_PER_TICK, 1.0f));
}

static bool arms_led(s16 player, s16 weapon)
{
    if ((gWeaponState[player][weapon][WEAPON_STATE_RELOAD_TICKS] != 0) && !weaponmodel_leads_reload(player, weapon))
        return false;
    return weapon_is_one_handed(weapon) && !use_is_reaching(player);
}

static void advance_phase(f32 *before, f32 *now, f32 step)
{
    *now += step;
    if (*now > TWO_PI)
    {
        *now -= TWO_PI;
        *before -= TWO_PI;
    }
}

static bool pair_up(s16 player, s16 weapon, bool paired)
{
    bool was = weapon_is_paired(player, weapon);

    weapon_set_paired(player, weapon, paired);
    return was;
}

static void swap(s16 player, Viewer *viewer, s16 chosen, bool paired, bool stowed)
{
    Sway *sway = &viewer->now;
    bool switching = (viewer->held != chosen) || (viewer->heldPaired != paired);
    bool up;

    if (switching && (sway->raised == 0.0f) && !stowed)
    {
        if (configWeaponDrawSounds && (viewer->held != WEAPON_FISTS) && !weapon_is_thrown(viewer->held) &&
            (sDrawSounds[chosen] != 0))
            playPlayerSfx(player, sDrawSounds[chosen]);
        viewer->held = chosen;
        viewer->heldPaired = paired;
        switching = false;
    }
    up = !stowed && !switching;
    sway->raised = ease_toward_unit(sway->raised, up, up ? RAISE_TICKS : LOWER_TICKS);
}

/* z is down, so the third axis of the view points below it */
static void view_axes(f32 heading, f32 pitch, f32 *right, f32 *below, f32 *ahead)
{
    ahead[0] = cosf(heading) * cosf(pitch);
    ahead[1] = sinf(heading) * cosf(pitch);
    ahead[2] = sinf(pitch);
    right[0] = -sinf(heading);
    right[1] = cosf(heading);
    right[2] = 0.0f;
    vec3_cross(ahead, right, below);
}

/* poseActorAttachments leaves the right hand in gRightHandMatrix and the muzzle in gMuzzleX, gMuzzleY and gMuzzleZ */
static void pose_hold(s16 sprite, const Aim *aim)
{
    Pose *pose = sprite_pose(sprite);
    Pose played = *pose;
    SpriteExt *lean = &gSpriteExt[sprite];
    SpriteExt leant = *lean;

    POSE_UPPER_ANIM(pose) = POSE_LOWER_ANIM(pose) = stand_in(aim->hold);
    POSE_UPPER_FRAME(pose) = POSE_LOWER_FRAME(pose) = 0;
    POSE_UPPER_FADING_FRAME(pose) = POSE_LOWER_FADING_FRAME(pose) = -1;
    SPRITE_EXT_PITCH(lean) = SPRITE_EXT_ROLL(lean) = 0;
    SPRITE_EXT_YAW(lean) += aim->turn;
    sPosing = aim;
    poseActorAttachments(sprite);
    sPosing = NULL;
    *lean = leant;
    *pose = played;
}

static void measure_barrel(s16 sprite, const Aim *aim, f32 grip[3], f32 *right, f32 *below)
{
    f32 heading = gpSprite[sprite].ang * (f32)RADIANS_PER_ANGLE;
    f32 across[3], down[3], ahead[3], from[3], seen[2][3];
    s32 end;

    pose_hold(sprite, aim);
    view_axes(heading, 0.0f, across, down, ahead);
    for (end = 0; end < 2; end++)
    {
        f32 x, y, z;

        grMtxXFMF(gRightHandMatrix, 0.0f, BARREL_RISE, sBarrelEnds[end], &x, &y, &z);
        from[0] = -x * XY_PER_UNIT;
        from[1] = -y * XY_PER_UNIT;
        from[2] = (-z * XY_PER_UNIT) + (STANDING_HEIGHT / HEIGHT_PER_LENGTH);
        seen[end][VIEW_ACROSS] = vec3_dot(from, across);
        seen[end][VIEW_BELOW] = vec3_dot(from, down);
        seen[end][VIEW_AHEAD] = vec3_dot(from, ahead);
    }
    memcpy(grip, seen[0], sizeof(seen[0]));
    *right = atan2f(seen[1][VIEW_ACROSS] - seen[0][VIEW_ACROSS], seen[1][VIEW_AHEAD] - seen[0][VIEW_AHEAD]) *
             DEGREES_PER_RADIAN;
    *below = atan2f(seen[1][VIEW_BELOW] - seen[0][VIEW_BELOW], seen[1][VIEW_AHEAD] - seen[0][VIEW_AHEAD]) *
             DEGREES_PER_RADIAN;
}

static bool seat_is_set(const f32 *seat)
{
    return (seat[VIEW_ACROSS] != 0.0f) || (seat[VIEW_BELOW] != 0.0f) || (seat[VIEW_AHEAD] != 0.0f);
}

static void seat_of(ArmsHold hold, s16 weapon, f32 seat[3])
{
    const f32 *own = sWeapons[weapon].seat;
    f32 eye[3];

    memcpy(seat, ((hold == ARMS_HOLD_LONG) && seat_is_set(own)) ? own : sHoldSeats[hold], sizeof(sHoldSeats[hold]));
    if (!weaponmodel_find_marker(weapon, MARKER_EYE, eye))
        return;
    seat[VIEW_ACROSS] = eye[0] * XY_PER_UNIT;
    seat[VIEW_BELOW] = (eye[2] - BARREL_RISE) * XY_PER_UNIT;
    seat[VIEW_AHEAD] = eye[1] * XY_PER_UNIT;
}

static void to_torso(const f32 *at, f32 *local)
{
    f32 origin[3], along[3], lengthSquared;
    s32 axis, i;

    grMtxXFMF(sPosed[LIMB_TORSO], 0.0f, 0.0f, 0.0f, &origin[0], &origin[1], &origin[2]);
    for (axis = 0; axis < 3; axis++)
    {
        grMtxXFMF(sPosed[LIMB_TORSO], axis == 0, axis == 1, axis == 2, &along[0], &along[1], &along[2]);
        local[axis] = lengthSquared = 0.0f;
        for (i = 0; i < 3; i++)
        {
            along[i] -= origin[i];
            local[axis] += (at[i] - origin[i]) * along[i];
            lengthSquared += along[i] * along[i];
        }
        local[axis] /= lengthSquared;
    }
    local[ARM_BACK] = -local[ARM_BACK];
}

static void reach_front_hand(Aim *aim)
{
    f32 marker[3], wanted[3], wrist[3], reached[3], resting[3];
    s32 axis;

    if (aim->hold != ARMS_HOLD_LONG)
        return;
    memcpy(aim->leftArm, sWeapons[aim->weapon].foregrip, sizeof(aim->leftArm));
    if (!weaponmodel_find_marker(aim->weapon, MARKER_FRONT_HAND, marker))
        return;

    grMtxXFMF(sPosed[LIMB_RIGHT_HAND], marker[0], marker[2], marker[1], &wanted[0], &wanted[1], &wanted[2]);
    grMtxXFMF(sPosed[LIMB_LEFT_HAND], 0.0f, 0.0f, 0.0f, &wrist[0], &wrist[1], &wrist[2]);
    to_torso(wanted, reached);
    to_torso(wrist, resting);
    for (axis = 0; axis < 3; axis++)
        aim->leftArm[axis] = reached[axis] - resting[axis];
}

/* tilts and turns the arms until the barrel points at a spot BARREL_CONVERGE_LENGTH ahead of the eye, then shifts
   them so the grip is on its seat */
static void solve_aim(s16 sprite, Aim *aim, const f32 *seat)
{
    f32 wantRight = atan2f(-seat[VIEW_ACROSS], BARREL_CONVERGE_LENGTH - seat[VIEW_AHEAD]) * DEGREES_PER_RADIAN;
    f32 wantBelow = atan2f(-seat[VIEW_BELOW], BARREL_CONVERGE_LENGTH - seat[VIEW_AHEAD]) * DEGREES_PER_RADIAN;
    bool turns = (aim->hold != ARMS_HOLD_PAIR);
    f32 grip[3], right, below;
    s32 pass;

    for (pass = 0; pass < BARREL_PASSES; pass++)
    {
        Aim nudged = *aim;
        f32 nudgedRight, nudgedBelow, perTilt, perTurn;

        measure_barrel(sprite, aim, grip, &right, &below);
        if ((fabsf(wantBelow - below) < BARREL_CLOSE_DEGREES) &&
            (!turns || (fabsf(wantRight - right) < BARREL_CLOSE_DEGREES)))
            break;

        nudged.tilt += BARREL_PROBE_DEGREES;
        measure_barrel(sprite, &nudged, grip, &nudgedRight, &nudgedBelow);
        perTilt = (nudgedBelow - below) / BARREL_PROBE_DEGREES;
        if (perTilt != 0.0f)
            aim->tilt = CLAMP(aim->tilt + ((wantBelow - below) / perTilt), TILT_MIN_DEGREES, TILT_MAX_DEGREES);
        if (!turns)
            continue;

        nudged = *aim;
        nudged.turn += (s16)(BARREL_PROBE_DEGREES * ANGLE_PER_DEGREE);
        measure_barrel(sprite, aim, grip, &right, &below);
        measure_barrel(sprite, &nudged, grip, &nudgedRight, &nudgedBelow);
        perTurn = (nudgedRight - right) / (f32)(nudged.turn - aim->turn);
        if (perTurn != 0.0f)
            aim->turn = (s16)CLAMP((f32)aim->turn + ((wantRight - right) / perTurn),
                                   -TURN_MAX_DEGREES * ANGLE_PER_DEGREE, TURN_MAX_DEGREES * ANGLE_PER_DEGREE);
    }

    measure_barrel(sprite, aim, grip, &right, &below);
    reach_front_hand(aim);
    aim->shift[ARM_ACROSS] = (seat[VIEW_ACROSS] - grip[VIEW_ACROSS]) / XY_PER_UNIT;
    aim->shift[ARM_BACK] = (grip[VIEW_AHEAD] - seat[VIEW_AHEAD]) / XY_PER_UNIT;
    aim->shift[ARM_UP] = (grip[VIEW_BELOW] - seat[VIEW_BELOW]) / XY_PER_UNIT;
}

static const Aim *aim_with(s16 player, s16 weapon, bool solving)
{
    Player *who = &gPlayer[player];
    s16 sprite = PLAYER_SPRITE(who);
    ArmsHold hold = hold_on(player, weapon);
    const Model *model = replacements_get_weapon(weapon, MODEL_VIEW_FIRST_PERSON);
    Aim *aim = &sAims[player][weapon];
    bool solved = (aim->hold == hold) && (aim->weapon == weapon) && (aim->picnum == gpSprite[sprite].picnum) &&
                  (aim->model == model);
    f32 seat[3];
    u8 underwater, onLadder;

    if (solved)
        return aim;
    if (!solving)
        return &sAtRest[hold];

    seat_of(hold, weapon, seat);
    if (!seat_is_set(seat))
        return &sAtRest[hold];
    *aim = sAtRest[hold];
    aim->weapon = weapon;
    aim->picnum = gpSprite[sprite].picnum;
    aim->model = model;

    /* Measure a standing pose. Swimming tilts the whole body and climbing cancels the tilt. */
    underwater = PLAYER_UNDERWATER(who);
    onLadder = PLAYER_ON_LADDER(who);
    PLAYER_UNDERWATER(who) = PLAYER_ON_LADDER(who) = 0;
    solve_aim(sprite, aim, seat);
    PLAYER_UNDERWATER(who) = underwater;
    PLAYER_ON_LADDER(who) = onLadder;
    return aim;
}

static const Aim *aim_of(s16 player)
{
    return aim_with(player, clamped_weapon_of(player), false);
}

void firstperson_load_map(void)
{
    memset(sViewers, 0, sizeof(sViewers));
}

void firstperson_tick(s16 player)
{
    Player *who = &gPlayer[player];
    Viewer *viewer = &sViewers[player];
    Sway *sway = &viewer->now;
    f32 moved = distance_paced(player, viewer);
    f32 full;
    s16 weapon, chosen;
    bool armed, paired, walking;
    const Anim *legs;
    s32 side, strideFrames;

    viewer->before = *sway;
    viewer->recoiled = false;
    for (side = 0; side < HAND_COUNT; side++)
    {
        sway->recoil[side] *= RECOIL_DECAY;
        if (sway->recoil[side] < RECOIL_REST)
            sway->recoil[side] = 0.0f;
    }

    if (!inside_head(player))
    {
        sway->run = 0.0f;
        sway->following = 0.0f;
        sway->raised = 0.0f;
        viewer->before = *sway;
        return;
    }

    weapon = clamped_weapon_of(player);
    full = sqrtf((f32)movement_speed(player, FULL_PACE) / FULL_PACE);
    player_hold_off_taunt(who);
    legs = POSE_LOWER_ANIM(player_pose(player));
    walking = !player_is_underwater(who) && ((gMoveDirection[player] & STRIDE_ANY) || movement_strides(legs));
    strideFrames = anim_frames((walking && (legs != NULL)) ? legs : &gAnimRunLong);
    sway->run += ((walking ? MIN(full, moved) : 0.0f) - sway->run) * RUN_EASE;
    advance_phase(&viewer->before.stride, &sway->stride, MIN(sway->run / full, 1.0f) * TWO_PI / strideFrames);
    advance_phase(&viewer->before.breath, &sway->breath, TWO_PI / BREATH_TICKS);
    sway->following = ease_toward_unit(sway->following, arms_led(player, weapon), FOLLOW_BLEND_TICKS);
    armed = !computer_is_open(player) && (countPlayerProjectiles(player, WEAPON_PIPEBOMB) > 0);
    sway->detonator = ease_toward_unit(sway->detonator, armed, armed ? DETONATOR_RAISE_TICKS : DETONATOR_LOWER_TICKS);
    chosen = use_empties_hands(player) ? WEAPON_FISTS : weapon;
    swap(player, viewer, chosen, weapon_is_paired(player, chosen),
         player_is_on_ladder(who) || throw_fetches_next(player) || computer_is_open(player) ||
             toilet_is_in_use(player));

    if (!configFirstPersonViewmodels)
        return;
    aim_with(player, weapon, true);
    paired = pair_up(player, viewer->held, viewer->heldPaired);
    aim_with(player, viewer->held, true);
    pair_up(player, viewer->held, paired);
}

void firstperson_recoil(s16 sprite)
{
    bool takesTurns;
    f32 recoil;
    s16 player, weapon;
    Viewer *viewer;
    s32 side;

    player = sprite_player(sprite);
    if ((player < 0) || (gActorSpriteMap[sprite] < 0) || kick_is_striking())
        return;

    viewer = &sViewers[player];
    weapon = clamped_weapon_of(player);
    if (viewer->recoiled || (sWeapons[weapon].recoil == 0.0f))
        return;

    recoil = sWeapons[weapon].recoil;
    if (weapon_is_single(player, weapon) && (sWeapons[weapon].recoilSingle != 0.0f))
        recoil = sWeapons[weapon].recoilSingle;
    takesTurns = weapon_is_one_handed(weapon) && weapon_is_paired(player, weapon);
    viewer->recoiled = true;
    for (side = 0; side < HAND_COUNT; side++)
    {
        viewer->fired[side] = !takesTurns || (side == weapon_firing_hand(player, weapon));
        if (viewer->fired[side])
            viewer->now.recoil[side] = MIN(viewer->now.recoil[side] + recoil, RECOIL_MAX);
    }
}

bool firstperson_hand_has_fired(s16 player, Hand hand)
{
    return sViewers[player].fired[hand];
}

void firstperson_get_eye(f32 eye[3])
{
    eye[0] = gMapXpos * VIEW_PER_LENGTH;
    eye[1] = gMapYpos * VIEW_PER_LENGTH;
    eye[2] = gMapZpos * VIEW_PER_LENGTH;
}

static void look_along(Matrix4f viewing, f32 x, f32 y, f32 z, f32 heading, f32 pitch, f32 roll)
{
    grLookAtF(viewing, x, y, z, x + (sinf(heading) * VIEW_REACH), y - (cosf(heading) * VIEW_REACH),
              z + (tanf(pitch) * VIEW_REACH), sinf(roll) * cosf(heading), sinf(roll) * sinf(heading), -cosf(roll));
}

static void look_from_eye(Matrix4f viewing)
{
    f32 eye[3];

    firstperson_get_eye(eye);
    look_along(viewing, eye[0], eye[1], eye[2], gGlobalAng, gGlobalViewHorizAng, gGlobalViewRoll);
}

static void invert_rigid(Matrix4f rigid, Matrix4f inverse)
{
    s32 row, column;

    memset(inverse, 0, sizeof(Matrix4f));
    inverse[3][3] = 1.0f;
    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++)
        {
            inverse[row][column] = rigid[column][row];
            inverse[3][row] -= rigid[3][column] * rigid[row][column];
        }
}

void firstperson_get_view(Matrix4f viewing, Matrix4f seen)
{
    Matrix4f looking;

    look_from_eye(looking);
    if (viewing != NULL)
        memcpy(viewing, looking, sizeof(Matrix4f));
    if (seen != NULL)
        invert_rigid(looking, seen);
}

/* Ejected casings can fall back into view from above. */
bool firstperson_sees(const f32 viewed[3], f32 margin)
{
    f32 reach = -viewed[2] * tanf((f32)((ARMS_VIEW_DEGREES * 0.5f) / DEGREES_PER_RADIAN));

    return (viewed[2] < 0.0f) && (fabsf(viewed[0]) <= (reach * ASPECT_RATIO) + margin) &&
           (viewed[1] >= -reach - margin);
}

static void place_arms(s16 player)
{
    const Sway *before = &sViewers[player].before;
    const Sway *now = &sViewers[player].now;
    f32 blend = pose_get_blend();
    f32 run = lerp(before->run, now->run, blend);
    f32 stride = lerp(before->stride, now->stride, blend);
    f32 breath = lerp(before->breath, now->breath, blend);
    f32 lowered = 1.0f - lerp(before->raised, now->raised, blend);
    f32 still = 1.0f - run;
    s16 weapon = clamped_weapon_of(player);
    f32 moved[3], pitched;
    const Aim *aim = aim_of(player);
    const Model *model = replacements_get_weapon(weapon, MODEL_VIEW_FIRST_PERSON);
    s32 axis, side;

    memset(&sPlaced, 0, sizeof(sPlaced));
    if (configViewmodelRecoil && (sWeapons[weapon].recoil != 0.0f))
        for (side = 0; side < HAND_COUNT; side++)
            sPlaced.recoil[side] = lerp(before->recoil[side], now->recoil[side], blend);
    for (axis = 0; axis < 3; axis++)
        sPlaced.leftArm[axis] = ((aim->weapon == weapon) || (aim->hold != ARMS_HOLD_LONG))
                                    ? aim->leftArm[axis]
                                    : sWeapons[weapon].foregrip[axis];
    if (model != NULL)
        sPlaced.coversLeftHand = model_has_marker(model, MARKER_COVERS_FRONT_HAND);
    else
        sPlaced.coversLeftHand = sWeapons[weapon].coversHand;
    sPlaced.arms[ARM_ACROSS] = BOB_SWAY * run * sinf(stride);
    sPlaced.arms[ARM_BACK] = REST_BACK;
    lowered *= lowered;
    sPlaced.arms[ARM_UP] = (BOB_DIP * run * 0.5f * (1.0f - cosf(2.0f * stride))) +
                           (BREATH_RISE * still * sinf(breath)) + (SWAP_DROP * lowered);
    sPlaced.tilt = aim->tilt + (BREATH_TILT_DEGREES * still * cosf(breath)) + (SWAP_TILT_DEGREES * lowered);
    sPlaced.turn = aim->turn / ANGLE_PER_DEGREE;
    for (axis = 0; axis < 3; axis++)
        sPlaced.arms[axis] += aim->shift[axis];
    if ((aim->hold == ARMS_HOLD_PAIR) || (aim->hold == ARMS_HOLD_THROWN))
        sPlaced.leftArm[ARM_ACROSS] -= 2.0f * aim->shift[ARM_ACROSS];
    if (sWeapons[weapon].leftHandDetonator)
    {
        f32 stowed = 1.0f - lerp(before->detonator, now->detonator, blend);

        sPlaced.leftArm[ARM_UP] += SWAP_DROP * stowed * stowed;
    }
    for (axis = 0; axis < 3; axis++)
    {
        f32 set = sShoulderSetBack[aim->hold][axis];

        sPlaced.setBack[HAND_RIGHT][axis] = set;
        sPlaced.setBack[HAND_LEFT][axis] = (axis == ARM_ACROSS) ? -set : set;
        sPlaced.setsBack = sPlaced.setsBack || (set != 0.0f);
    }
    if (weaponmodel_get_marker_motion(player, weapon, MARKER_ARMS, moved, &pitched))
    {
        for (axis = 0; axis < 3; axis++)
            sPlaced.arms[axis] += moved[axis];
        sPlaced.tilt += pitched;
    }
    if (weaponmodel_get_marker_motion(player, weapon, MARKER_FOREGRIP, moved, &pitched))
        for (axis = 0; axis < 3; axis++)
            sPlaced.leftArm[axis] += moved[axis];
}

static void aim_camera(s16 player)
{
    f32 zoom = PLAYER_ZOOM(&gPlayer[player]);
    Matrix4f viewing;
    u16 norm;

    grPerspective(&sProjection[player], &norm, ARMS_VIEW_DEGREES, ASPECT_RATIO, (zoom * NEAR_PLANE) / FULL_VIEW_ZOOM,
                  FAR_PLANE, FULL_VIEW_ZOOM / zoom);
    look_from_eye(viewing);
    grMtxF2L(viewing, &sViewing[player]);
    gSPMatrix(gpDisplayList++, &sProjection[player], G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gpDisplayList++, &sViewing[player], G_MTX_NOPUSH | G_MTX_MUL | G_MTX_PROJECTION);
    lights_enable_world();
}

/* the actor already carries the weapon the player chose, but the hands show the old one until it has been lowered,
   so the body is drawn carrying that one and end_drawing gives the chosen one back */
static void begin_drawing(void)
{
    Actor *actor = player_actor(gPlayerNum);

    sDrawing = true;
    sChosen = ACTOR_WEAPON(actor);
    ACTOR_WEAPON(actor) = sViewers[gPlayerNum].held;
    sChosenPaired = pair_up(gPlayerNum, ACTOR_WEAPON(actor), sViewers[gPlayerNum].heldPaired);
    place_arms(gPlayerNum);
    gfx_modes_set_near(true);
    aim_camera(gPlayerNum);
}

static void end_drawing(void)
{
    sDrawing = false;
    pair_up(gPlayerNum, sViewers[gPlayerNum].held, sChosenPaired);
    ACTOR_WEAPON(player_actor(gPlayerNum)) = sChosen;
    gfx_modes_set_near_behind(false);
    gfx_modes_set_near(false);
    gSPMatrix(gpDisplayList++, &gpDynamic->mtx1[gPlayerNum], G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gpDisplayList++, &gpDynamic->mtx2[gPlayerNum], G_MTX_NOPUSH | G_MTX_MUL | G_MTX_PROJECTION);
    lights_enable_world();
}

void firstperson_draw_arms(void)
{
    const Viewer *viewer = &sViewers[gPlayerNum];
    s16 body = PLAYER_SPRITE(&gPlayer[gPlayerNum]);

    if (!firstperson_shows_arms(gPlayerNum) || ((viewer->before.raised <= 0.0f) && (viewer->now.raised <= 0.0f)))
        return;

    setModelDrawMode();
    SPRITE_EXT_FADE(&gSpriteExt[body]) = 0;
    begin_drawing();
    /* The body's pitch carries the stick-turn lean. Keep it out of the first-person arms. */
    drawSpriteModel(body, 0.0f, SPRITE_EXT_ROLL(&gSpriteExt[body]) * DEGREES_PER_ANGLE,
                    SPRITE_EXT_YAW(&gSpriteExt[body]) * DEGREES_PER_ANGLE);
    casings_draw_flying(gPlayerNum);
    end_drawing();
}

bool firstperson_is_drawing(void)
{
    return sDrawing;
}

void firstperson_build_root_matrix(Mtx *root, f32 roll, f32 pitch, f32 turn, f32 scale)
{
    Matrix4f standing, ahead, viewing, seen, carried;

    grPositionF(standing, roll, pitch, turn + sPlaced.turn, scale, 0.0f, 0.0f, STANDING_HEIGHT / HEIGHT_PER_UNIT);
    look_along(ahead, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    look_from_eye(viewing);
    invert_rigid(viewing, seen);
    grMtxCatF(standing, ahead, carried);
    grMtxCatF(carried, seen, carried);
    grMtxF2L(carried, root);
}

static bool steps_in_place(const Anim *anim)
{
    Sidestep side;

    return anim_runs(anim) || anim_sidesteps(anim, &side);
}

static bool anim_carries_body(const Anim *anim)
{
    return anim_is_leap(anim) || (anim == &gAnimLand) || steps_in_place(anim) || movement_strides(anim);
}

static void show_anim(Anim **anim, s16 *frame, Anim *shown, s16 shownFrame)
{
    loadAnim(shown);
    *anim = shown;
    *frame = shownFrame % anim_frames(shown);
}

static bool show_fired_standing(Anim **anim, s16 *frame)
{
    Anim *standing = anim_fired_standing(*anim);

    if (standing == NULL)
        return false;
    show_anim(anim, frame, standing, MIN(*frame, anim_frames(standing) - 1));
    return true;
}

static void pick_inside(Anim **anim, s16 *frame, bool hips)
{
    Anim *stand, *kick;
    bool swapping;
    s16 shown;
    ArmsHold hold;

    shown = clamped_weapon_of(gPlayerNum);
    hold = hold_on(gPlayerNum, shown);
    stand = stand_in(hold);
    swapping = (sChosen != shown) || (sChosenPaired != weapon_is_paired(gPlayerNum, shown));
    kick = hips ? kick_from_inside(*anim, stand) : NULL;
    if (kick != NULL)
    {
        show_anim(anim, frame, kick, *frame);
        return;
    }
    if (hips || (swapping && !use_empties_hands(gPlayerNum)))
    {
        show_anim(anim, frame, stand, 0);
        return;
    }
    if (show_fired_standing(anim, frame))
        return;
    if ((hold == ARMS_HOLD_LONG) && (configTwoHandedHold == TWO_HANDED_OFF) && anim_carries_body(*anim))
        return;
    if ((hold == ARMS_HOLD_BARE) && steps_in_place(*anim))
        show_anim(anim, frame, &gAnimRunBare, *frame);
    else if (anim_among(*anim, sBodyMoves, ARRAY_COUNT(sBodyMoves)) || anim_carries_body(*anim) ||
             ((hold == ARMS_HOLD_THROWN) && (*anim == &gAnimStandBare)))
        show_anim(anim, frame, stand, 0);
}

static void pick_outside(s16 sprite, Anim **anim, s16 *frame, bool hips)
{
    s16 player = sprite_player(sprite);
    Anim *stepped;
    Hold hold;

    if ((player < 0) || !weapon_is_long(player, clamped_weapon_of(player)))
        return;
    if (hips)
    {
        stepped = walk_sidestep_anim_of(*anim);
        if (stepped != NULL)
            show_anim(anim, frame, stepped, (*frame * anim_frames(stepped)) / anim_frames(*anim));
        return;
    }
    if (show_fired_standing(anim, frame))
        return;
    if (anim_carries_body(*anim) || anim_aims(*anim) || anim_hold_of(*anim, &hold))
        show_anim(anim, frame, anim_stand(HOLD_LONG), 0);
}

void firstperson_pick_shown_anim(s16 sprite, Anim **anim, s16 *frame, bool hips)
{
    if (sDrawing)
        pick_inside(anim, frame, hips);
    else if (configTwoHandedHold == TWO_HANDED_ALWAYS)
        pick_outside(sprite, anim, frame, hips);
}

static void angles_of_turn(const f32 turn[3][3], f32 *pitch, f32 *roll, f32 *heading)
{
    *pitch = asinf(CLAMP(turn[1][2], -1.0f, 1.0f)) * (POSE_FULL_TURN / TWO_PI);
    *roll = atan2f(-turn[0][2], turn[2][2]) * (POSE_FULL_TURN / TWO_PI);
    *heading = atan2f(-turn[1][0], turn[1][1]) * (POSE_FULL_TURN / TWO_PI);
}

/* the frame an arm bone lies in: along the bone, across the plane the arm bends in, and the third square to both */
static bool bone_frame(const f32 *from, const f32 *to, const f32 *across, f32 frame[3][3])
{
    vec3_sub(to, from, frame[0]);
    memcpy(frame[1], across, sizeof(frame[1]));
    vec3_cross(frame[0], frame[1], frame[2]);
    return (vec3_normalise(frame[0]) > 0.0f) && (vec3_normalise(frame[2]) > 0.0f);
}

/* turns a bone as its frame turned, and leaves it as a turn from its parent */
static void turn_bone(Matrix4f rest, const f32 before[3][3], const f32 after[3][3], const f32 parent[3][3],
                      f32 whole[3][3], f32 turn[3][3])
{
    f32 carried[3][3];
    s32 row, column, k;

    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++)
            for (carried[row][column] = 0.0f, k = 0; k < 3; k++)
                carried[row][column] += vec3_dot(rest[row], before[k]) * after[k][column];
    memcpy(whole, carried, sizeof(carried));
    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++)
            turn[row][column] = (parent != NULL) ? vec3_dot(carried[row], parent[column]) : carried[row][column];
}

/* Two-bone inverse kinematics. Keep the elbow on the side the rig bends it. */
static bool bend_arm(Matrix4f rest[ARM_PARTS], Matrix4f wanted, f32 reached[ARM_PARTS][3][3])
{
    const f32 *shoulder = rest[ARM_UPPER][3];
    f32 upperLength, foreLength, far, along, out, sinAngle;
    f32 reach[3], wasReach[3], pole[3], hinge[3], side[3], elbow[3], wrist[3], bends[3], bent[3];
    f32 before[3][3], after[3][3], upper[3][3], fore[3][3];
    s32 row, column, i;

    vec3_sub(rest[ARM_FORE][3], shoulder, pole);
    vec3_sub(rest[ARM_WRIST][3], rest[ARM_FORE][3], bent);
    vec3_sub(rest[ARM_WRIST][3], shoulder, wasReach);
    vec3_sub(wanted[3], shoulder, reach);
    upperLength = vec3_length(pole);
    foreLength = vec3_length(bent);
    vec3_cross(pole, bent, bends);
    if (vec3_normalise(bends) < (ARM_BEND_LEAST * upperLength * foreLength))
        return false;
    vec3_normalise(wasReach);
    far = vec3_normalise(reach);
    far = CLAMP(far, fabsf(upperLength - foreLength) / ARM_REACH_SPARE, (upperLength + foreLength) * ARM_REACH_SPARE);

    vec3_add_scaled(pole, wasReach, -vec3_dot(pole, wasReach));
    vec3_normalise(pole);
    /* Rotate the elbow pole with the reach direction using Rodrigues' formula. */
    vec3_cross(wasReach, reach, hinge);
    sinAngle = vec3_normalise(hinge);
    if (sinAngle > 0.0f)
    {
        f32 cosAngle = vec3_dot(wasReach, reach);
        f32 about = vec3_dot(hinge, pole) * (1.0f - cosAngle);

        vec3_cross(hinge, pole, side);
        for (i = 0; i < 3; i++)
            pole[i] = (pole[i] * cosAngle) + (side[i] * sinAngle) + (hinge[i] * about);
    }
    along = ((upperLength * upperLength) - (foreLength * foreLength) + (far * far)) / (2.0f * far);
    out = sqrtf(MAX((upperLength * upperLength) - (along * along), 0.0f));
    for (i = 0; i < 3; i++)
    {
        elbow[i] = shoulder[i] + (reach[i] * along) + (pole[i] * out);
        wrist[i] = shoulder[i] + (reach[i] * far);
    }
    vec3_cross(pole, reach, bent);

    if (!bone_frame(shoulder, rest[ARM_FORE][3], bends, before) || !bone_frame(shoulder, elbow, bent, after))
        return false;
    turn_bone(rest[ARM_UPPER], before, after, NULL, upper, reached[ARM_UPPER]);
    if (!bone_frame(rest[ARM_FORE][3], rest[ARM_WRIST][3], bends, before) || !bone_frame(elbow, wrist, bent, after))
        return false;
    turn_bone(rest[ARM_FORE], before, after, upper, fore, reached[ARM_FORE]);
    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++)
            reached[ARM_WRIST][row][column] = vec3_dot(wanted[row], fore[column]);
    return true;
}

static void lay_arm(const Skeleton *skeleton, Hand side, f32 angles[ARM_PARTS][3], const f32 *shift,
                    Matrix4f laid[ARM_PARTS])
{
    s32 part, axis;

    for (part = 0; part < ARM_PARTS; part++)
    {
        pose_build_limb_matrix(skeleton, sArmLimbs[side][part], angles[part][0], angles[part][1], angles[part][2], NULL,
                               laid[part]);
        if (part == ARM_UPPER)
            for (axis = 0; (axis < 3) && (shift != NULL); axis++)
                laid[part][3][axis] += shift[axis];
        else
            grMtxCatF(laid[part], laid[part - 1], laid[part]);
    }
}

/* how much of the set-back an arm can take and still reach its hand, 0 to 1. An arm the game has stretched to a
   weapon's front grip has little to spare */
static f32 set_back_in_reach(Matrix4f played[ARM_PARTS], const f32 setBack[3])
{
    f32 upper[3], fore[3], reach[3], longest, along, setBackSquared, squaredReachSlack, radicand;

    vec3_sub(played[ARM_FORE][3], played[ARM_UPPER][3], upper);
    vec3_sub(played[ARM_WRIST][3], played[ARM_FORE][3], fore);
    vec3_sub(played[ARM_WRIST][3], played[ARM_UPPER][3], reach);
    longest = (vec3_length(upper) + vec3_length(fore)) * ARM_REACH_SPARE;

    along = vec3_dot(reach, setBack);
    setBackSquared = vec3_dot(setBack, setBack);
    squaredReachSlack = (longest * longest) - vec3_dot(reach, reach);
    if ((setBackSquared - (2.0f * along)) <= squaredReachSlack)
        return 1.0f;
    if (squaredReachSlack <= 0.0f)
        return 0.0f;

    /* The larger root is the last t in [0, 1] with |reach - t * setBack| <= longest. */
    radicand = (along * along) + (setBackSquared * squaredReachSlack);
    return (along + sqrtf(radicand)) / setBackSquared;
}

static bool reach_from_set_back(s16 player, Hand side, f32 tilt, f32 reached[ARM_PARTS][3][3])
{
    s16 sprite = PLAYER_SPRITE(&gPlayer[player]);
    const Skeleton *skeleton = getSkeleton(gpSprite[sprite].picnum);
    Matrix4f played[ARM_PARTS], moved[ARM_PARTS];
    f32 angles[ARM_PARTS][3];
    s32 part;

    if (skeleton == NULL)
        return false;
    for (part = 0; part < ARM_PARTS; part++)
    {
        s16 limb = sArmLimbs[side][part];

        pose_get_angles(sprite, limb, !crouch_swings_limb(sprite, limb), &angles[part][0], &angles[part][1],
                        &angles[part][2]);
    }
    angles[ARM_UPPER][0] += tilt;
    lay_arm(skeleton, side, angles, NULL, played);
    vec3_scale(sPlaced.setBack[side], set_back_in_reach(played, sPlaced.setBack[side]));
    lay_arm(skeleton, side, angles, sPlaced.setBack[side], moved);
    return bend_arm(moved, played[ARM_WRIST], reached);
}

void firstperson_pose_limb(s16 limb, f32 tilt, f32 *pitch, f32 *roll, f32 *heading)
{
    Hand side = limb_is_in_left_arm(limb) ? HAND_LEFT : HAND_RIGHT;
    s32 part;

    if (!sDrawing || (sPosing != NULL) || !sPlaced.setsBack ||
        (!limb_is_in_left_arm(limb) && !limb_is_in_right_arm(limb)))
        return;
    if (limb == sArmLimbs[side][ARM_UPPER])
        sPlaced.reaches[side] = reach_from_set_back(gPlayerNum, side, tilt, sPlaced.reached[side]);
    for (part = 0; (part < ARM_PARTS) && sPlaced.reaches[side]; part++)
        if (sArmLimbs[side][part] == limb)
            angles_of_turn(sPlaced.reached[side][part], pitch, roll, heading);
}

f32 firstperson_get_tilt(void)
{
    return sPlaced.tilt * ANGLE_PER_DEGREE;
}

f32 firstperson_get_arms_follow(void)
{
    const Viewer *viewer = &sViewers[gPlayerNum];

    return sDrawing ? lerp(viewer->before.following, viewer->now.following, pose_get_blend()) : 0.0f;
}

void firstperson_shift_limb(s16 limb, s16 parent, f32 *x, f32 *y, f32 *z)
{
    bool left = limb_is_in_left_arm(limb);
    bool right = limb_is_in_right_arm(limb);
    bool shoulder = (parent == LIMB_TORSO);
    f32 *moved[3] = { x, y, z };
    f32 recoil;
    s32 axis;

    if (!sDrawing)
        return;

    if (limb == LIMB_RIGHT_THIGH)
    {
        *x += KICK_ACROSS;
        *z += KICK_RISE;
    }
    if (!left && !right)
        return;

    recoil = sPlaced.recoil[left ? HAND_LEFT : HAND_RIGHT] * JOINT_SCALE;
    for (axis = 0; axis < 3; axis++)
    {
        *moved[axis] += recoil * (sRecoilShare[limb][axis] - (shoulder ? 0.0f : sRecoilShare[parent][axis]));
        if (shoulder)
            *moved[axis] += sPlaced.arms[axis] + (left ? sPlaced.leftArm[axis] : 0.0f);
        if (shoulder && sPlaced.setsBack && sPlaced.reaches[left ? HAND_LEFT : HAND_RIGHT])
            *moved[axis] += sPlaced.setBack[left ? HAND_LEFT : HAND_RIGHT][axis];
    }
}

void firstperson_store_limb_matrix(s16 limb, Matrix4f placed)
{
    if ((sPosing != NULL) && (limb < LIMB_COUNT))
        memcpy(sPosed[limb], placed, sizeof(Matrix4f));
}

static bool left_hand_free(s16 player)
{
    const Viewer *viewer = &sViewers[player];
    s16 weapon = clamped_weapon_of(player);
    ArmsHold hold = hold_on(player, weapon);

    if (hold == ARMS_HOLD_THROWN)
        return !sWeapons[weapon].leftHandDetonator ||
               (lerp(viewer->before.detonator, viewer->now.detonator, pose_get_blend()) == 0.0f);
    if (hold != ARMS_HOLD_ONE_HANDED)
        return false;
    return !sWeapons[weapon].reloadTakesLeftHand || (gWeaponState[player][weapon][WEAPON_STATE_RELOAD_TICKS] == 0);
}

bool firstperson_hides_limb(s16 limb)
{
    if (!sDrawing)
        return false;
    if (limb_is_in_right_leg(limb))
        return !kick_shows_leg(PLAYER_SPRITE(&gPlayer[gPlayerNum]));
    if (limb < LIMB_LEFT_UPPER_ARM)
        return true;
    return ((limb == LIMB_LEFT_UPPER_ARM) || (limb == LIMB_LEFT_FOREARM)) && left_hand_free(gPlayerNum);
}

bool firstperson_limb_is_behind(s16 limb)
{
    return limb_is_in_right_leg(limb) || (limb_is_in_left_arm(limb) && sPlaced.coversLeftHand);
}

f32 firstperson_get_ambient(void)
{
    return sDrawing ? ARMS_AMBIENT : WORLD_AMBIENT;
}

void firstperson_push_item(s16 weapon, s16 limb)
{
    const f32 *move;

    if (!sDrawing || !weapon_is_thrown(weapon))
        return;
    if (sWeapons[weapon].leftHandDetonator && (limb == LIMB_LEFT_HAND))
        weapon = WEAPON_PIPEBOMB_REMOTE;
    move = sWeapons[weapon].itemMove;
    grPosition(&sSeated[weapon], sWeapons[weapon].itemRoll, sWeapons[weapon].itemPitch, sWeapons[weapon].itemHeading,
               1.0f, move[0], move[1], move[2]);
    gSPMatrix(gpDisplayList++, &sSeated[weapon], G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
}

void firstperson_pop_item(s16 weapon)
{
    if (sDrawing && weapon_is_thrown(weapon))
        gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
}

bool firstperson_hides_flash(s16 limb)
{
    Hand hand = weapon_hand_of_limb(limb);

    return sDrawing && (hold_of(gPlayerNum) == ARMS_HOLD_PAIR) && !firstperson_hand_has_fired(gPlayerNum, hand);
}

bool firstperson_hides_shadow(s16 sprite)
{
    return (sprite == gPlayerShadowSprite[gPlayerNum]) && firstperson_shows_arms(gPlayerNum);
}

static void muzzle_from_eye(s16 sprite, f32 to[3])
{
    s16 player = SPRITE_OWNER(&gpSprite[sprite]);
    const Player *who = &gPlayer[player];
    const Aim *aim = aim_of(player);
    f32 heading = who->ang * (f32)RADIANS_PER_ANGLE;
    f32 lookDegrees = PLAYER_LOOK_PITCH(who) / ANGLE_PER_DEGREE;
    f32 wider = tanf((framing_view_degrees(player) * 0.5f) / DEGREES_PER_RADIAN) /
                tanf((f32)((ARMS_VIEW_DEGREES * 0.5f) / DEGREES_PER_RADIAN));
    f32 right[3], below[3], ahead[3], from[3], seen[3], shifted[3] = { 0.0f, 0.0f, 0.0f };
    s32 axis;

    pose_hold(sprite, aim);
    from[0] = gMuzzleX - gpSprite[sprite].x;
    from[1] = gMuzzleY - gpSprite[sprite].y;
    from[2] = (gMuzzleZ - (gpSprite[sprite].z - STANDING_HEIGHT)) / (f32)HEIGHT_PER_LENGTH;
    for (axis = 0; axis < 3; axis++)
        shifted[axis] = aim->shift[axis] * XY_PER_UNIT;
    view_axes(heading, 0.0f, right, below, ahead);
    seen[VIEW_ACROSS] = (vec3_dot(from, right) + shifted[ARM_ACROSS]) * wider;
    seen[VIEW_BELOW] = (vec3_dot(from, below) - shifted[ARM_UP]) * wider;
    seen[VIEW_AHEAD] = vec3_dot(from, ahead) - shifted[ARM_BACK];
    view_axes(heading, lookDegrees / DEGREES_PER_RADIAN, right, below, ahead);
    for (axis = 0; axis < 3; axis++)
        to[axis] =
            (right[axis] * seen[VIEW_ACROSS]) + (below[axis] * seen[VIEW_BELOW]) + (ahead[axis] * seen[VIEW_AHEAD]);
}

bool firstperson_get_muzzle_tilt(s16 player, f32 *pitch)
{
    /* The scope can drop later in this tick, so measure the barrel while scoped too. */
    if ((sPosing == NULL) && !firstperson_shows_arms(player))
        return false;

    *pitch = ((sPosing != NULL) ? sPosing : aim_of(player))->tilt * ANGLE_PER_DEGREE;
    return true;
}

bool firstperson_place_muzzle(s16 sprite)
{
    s16 player = SPRITE_OWNER(&gpSprite[sprite]);
    const Player *who = &gPlayer[player];
    f32 to[3];

    if (!firstperson_shows_arms(player))
        return false;

    muzzle_from_eye(sprite, to);
    gMuzzleX = who->xpos + (s32)to[0];
    gMuzzleY = who->ypos + (s32)to[1];
    gMuzzleZ = who->zpos + (s32)(to[2] * HEIGHT_PER_LENGTH);
    return true;
}

static void place_launch(s16 sprite, s32 *x, s32 *y, s32 *z, s16 *sector)
{
    s16 player = SPRITE_OWNER(&gpSprite[sprite]);
    const Player *who = &gPlayer[player];
    f32 to[3];

    if (kick_is_striking() || !firstperson_shows_arms(player) || !sWeapons[clamped_weapon_of(player)].launches)
        return;

    muzzle_from_eye(sprite, to);
    *x = who->xpos;
    *y = who->ypos;
    *z = who->zpos;
    *sector = gpSprite[sprite].sectnum;
    clipMove(x, y, z, sector, (s32)to[0] * (1 << CLIP_MOVE_SHIFT), (s32)to[1] * (1 << CLIP_MOVE_SHIFT),
             LAUNCH_CLIP_RADIUS, LAUNCH_CLIP_HEIGHT, LAUNCH_CLIP_HEIGHT, CLIPMASK_BLOCKING);
    *z += (s32)(to[2] * HEIGHT_PER_LENGTH);
}

void firstperson_aim_shot(s16 sprite, s16 player, s32 *x, s32 *y, s32 *z, s16 *sector, s16 *heading, f32 *pitch,
                          s32 *slope)
{
    f32 tangent;

    if (player < 0)
        return;

    place_launch(sprite, x, y, z, sector);
    if (framing_aim_at(player, *x, *y, *z, heading, pitch))
    {
        tangent = sinf(*pitch) / cosf(*pitch);
        *slope = tangent * SHOT_SLOPE_SCALE;
    }
}
