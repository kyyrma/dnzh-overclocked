#include "snapshot_sections.h"

#include <float.h>
#include <math.h>
#include <string.h>

#include "common.h"
#include "names.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/41940.h"
#include "code0/8EFE0.h"
#include "code0/FDE0.h"
#include "code0/data/modelinfo.h"

#include "configfile.h"
#include "corpse.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gibcap.h"
#include "gibs.h"
#include "limbs.h"
#include "mathutil.h"
#include "mist.h"
#include "player_state.h"
#include "port_random.h"
#include "posedbody.h"
#include "severedlimb.h"
#include "soldier.h"
#include "vec3.h"
#include "weapon.h"
#include "wounds.h"

#define LIMB_TOUGHNESS  6
#define TORSO_TOUGHNESS 16
#define WOUNDS_MAX      255

#define LIMBS_PER_ARM_OR_LEG 3
#define BONES_MAX            SKELETON_LIMBS_MAX

#define BODY_HIT_HEIGHT_LEAST 19

#define ESTIMATED_EYE_HEIGHT 0x2000 /* Only players have a stored eye height. */
#define HIT_TEST_EPSILON     0.0001f
#define NO_HIT               FLT_MAX

#define BURST_PIECE_ENDS_ONE_IN 2
#define STUMP_MIST_WIDTH        512

/* a limb as a cylinder, for finding which limb a bullet hit */
typedef struct {
    f32 from[3], to[3];
    f32 radius;
    s32 limb;
} Bone;

const WoundedCharacter gWoundedCharacters[WOUNDED_CHARACTERS] = {
    { ENFORCER, { ENFORCER1, ENFORCER2, ENFORCER3, ENFORCER4 } },
    { ENFORCERCAPTAIN, { ENFORCERCAPTAIN1, ENFORCERCAPTAIN2, ENFORCERCAPTAIN3, ENFORCERCAPTAIN4 } },
    { BATTLEENFORCER, { BATTLEENFORCER1, BATTLEENFORCER2, BATTLEENFORCER3, BATTLEENFORCER4 } },
    { PIGCOP, { PIGCOP1, PIGCOP2, PIGCOP3, PIGCOP4 } },
    { RIOTPIG, { RIOTPIG1, RIOTPIG2, RIOTPIG3, RIOTPIG4 } },
    { CAPITALISTPIG, { CAPITALISTPIG1, CAPITALISTPIG2, CAPITALISTPIG3, CAPITALISTPIG4 } },
    { COWBOYGRUNT, { COWBOYGRUNT1, COWBOYGRUNT2, COWBOYGRUNT3, COWBOYGRUNT4 } },
    { SAVAGEGRUNT, { SAVAGEGRUNT1, SAVAGEGRUNT2, SAVAGEGRUNT3, SAVAGEGRUNT4 } },
    { SOLDIERGRUNT, { SOLDIERGRUNT1, SOLDIERGRUNT2, SOLDIERGRUNT3, SOLDIERGRUNT4 } },
    { WARPIG, { WARPIG1, WARPIG2, WARPIG3, WARPIG4 } },
    { ROADHOG, { ROADHOG1, ROADHOG2, ROADHOG3, ROADHOG4 } },
};

/* Each shotgun pellet counts as one hit. */
static const u8 sWoundsPerHit[WEAPON_COUNT] = {
    [WEAPON_MP_10] = 2,
    [WEAPON_BLASTER] = 2,
    [WEAPON_PEACEKEEPER] = 2,
    [WEAPON_CLAW_12] = 3,
    [WEAPON_SAWED_OFF] = 4,
    [WEAPON_GATLING_GUN] = 6,
    [WEAPON_RIFLE] = 6,
    [WEAPON_PEACEKEEPER_MAGNUM] = 6,
    [WEAPON_SNIPER_RIFLE] = 6,
    [WEAPON_VOLT_CANNON] = 4,
    [WEAPON_GAMMA_CANNON] = 6,
};

static const s16 sHumanoidTypes[] = {
    BODY_ENFORCER,     BODY_ENFORCER_CAPTAIN, BODY_BATTLE_ENFORCER, BODY_CYBORG_ENFORCER,
    BODY_PIG_COP,      BODY_RIOT_PIG,         BODY_CAPITALIST_PIG,  BODY_COWBOY_GRUNT,
    BODY_SAVAGE_GRUNT, BODY_SOLDIER_GRUNT,    BODY_WAR_PIG,         BODY_ROAD_HOG,
};
static const s8 sTopLimbs[] = { LIMB_LEFT_THIGH, LIMB_RIGHT_THIGH, LIMB_LEFT_UPPER_ARM, LIMB_RIGHT_UPPER_ARM };

static u8 sWounds[MAXSPRITES][LIMB_COUNT];
static s16 sLivingPicnum[MAXSPRITES]; /* the game changes a body's picnum on some deaths */
static u32 sLastHitTick[MAXSPRITES];
static u32 sDamageMask[MAXSPRITES]; /* one bit per joint, including on detached pieces */

static bool is_humanoid(s16 body)
{
    const Actor *actor = sprite_actor(body);
    const Skeleton *skeleton;
    s32 i;

    if (actor == NULL)
        return false;
    skeleton = getSkeleton(gpSprite[body].picnum);
    if ((skeleton == NULL) || (SKELETON_KIND(skeleton) != SKELETON_HUMAN) ||
        (SKELETON_JOINT_COUNT(skeleton) < LIMB_COUNT))
        return false;
    for (i = 0; i < ARRAY_COUNT(sHumanoidTypes); i++)
        if (ACTOR_TYPE(actor) == sHumanoidTypes[i])
            return true;
    return false;
}

static bool is_cyborg(s16 body)
{
    const Actor *actor = sprite_actor(body);
    const Skeleton *skeleton;

    if ((actor == NULL) || (ACTOR_TYPE(actor) != BODY_CYBORG_ENFORCER))
        return false;
    skeleton = getSkeleton(gpSprite[body].picnum);
    return (skeleton != NULL) && (SKELETON_KIND(skeleton) == SKELETON_CYBORG_ENFORCER);
}

static bool is_dead(s16 body)
{
    return (gpSprite[body].statnum == STAT_CORPSE) || soldier_is_dying(body);
}

static bool is_hidden(const Actor *actor, s32 limb)
{
    return (ACTOR_HIDDEN_LIMBS(actor) & (1u << limb)) != 0;
}

/* some headless characters have a neck wound for a head limb */
static bool is_headless_character(s16 body)
{
    return gpSprite[body].picnum == gpHeadshotCharacters[ACTOR_TYPE(sprite_actor(body))];
}

static bool is_gone(s16 body, s32 limb)
{
    return is_hidden(sprite_actor(body), limb) || ((limb == LIMB_HEAD) && is_headless_character(body));
}

static LimbPoint joint_of(s32 limb)
{
    return (LimbPoint){ limb, { 0.0f, 0.0f, 0.0f } };
}

/* Estimate the far end by reflecting the joint through the centre of the model's bounding box. */
static LimbPoint estimated_end(s32 limb, const ModelInfo *model)
{
    return (LimbPoint){ limb, { model->xmin + model->xmax, model->ymin + model->ymax, model->zmin + model->zmax } };
}

/* map z uses smaller units than x and y */
static void to_even_scale(const s32 point[3], f32 out[3])
{
    out[0] = (f32)point[0];
    out[1] = (f32)point[1];
    out[2] = (f32)point[2] / HEIGHT_PER_LENGTH;
}

static void add_bone(Bone *bones, LimbPoint *ends, s32 *count, s32 limb, const ModelInfo *model, LimbPoint from,
                     LimbPoint to)
{
    ends[*count * 2] = from;
    ends[(*count * 2) + 1] = to;
    /* the thinner side, so a snout or shoulder pad does not widen the whole limb */
    bones[*count].radius = MIN(model->xmax - model->xmin, model->ymax - model->ymin) / 2.0f;
    bones[*count].limb = limb;
    (*count)++;
}

static s32 hand_or_foot_below(s32 limb)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sTopLimbs); i++)
        if ((limb >= sTopLimbs[i]) && (limb < sTopLimbs[i] + LIMBS_PER_ARM_OR_LEG))
            return sTopLimbs[i] + LIMBS_PER_ARM_OR_LEG - 1;
    return limb;
}

static s32 human_bones(s16 body, Bone *bones, LimbPoint *ends)
{
    const Skeleton *skeleton = getSkeleton(gpSprite[body].picnum);
    const Actor *actor = sprite_actor(body);
    s32 limb, i, count = 0;
    const ModelInfo *model;
    bool last;

    model = limb_model(skeleton, LIMB_TORSO);
    if (model != NULL)
        add_bone(bones, ends, &count, LIMB_TORSO, model, joint_of(LIMB_TORSO), joint_of(LIMB_HEAD));
    model = limb_model(skeleton, LIMB_HEAD);
    if ((model != NULL) && !is_gone(body, LIMB_HEAD))
        add_bone(bones, ends, &count, LIMB_HEAD, model, (LimbPoint){ LIMB_HEAD, { 0.0f, 0.0f, model->zmin } },
                 (LimbPoint){ LIMB_HEAD, { 0.0f, 0.0f, model->zmax } });
    for (i = 0; i < ARRAY_COUNT(sTopLimbs); i++)
    {
        s32 end = hand_or_foot_below(sTopLimbs[i]);

        /* the stump of a cut arm or leg counts as torso */
        if (is_hidden(actor, end))
            continue;
        for (limb = sTopLimbs[i]; limb <= end; limb++)
        {
            model = limb_model(skeleton, limb);
            if (model == NULL)
                break;
            last = (limb == end) || (limb_model(skeleton, limb + 1) == NULL);
            add_bone(bones, ends, &count, limb, model, joint_of(limb),
                     last ? estimated_end(limb, model) : joint_of(limb + 1));
        }
    }
    model = limb_model(skeleton, LIMB_PELVIS);
    if ((model != NULL) && !is_hidden(actor, LIMB_PELVIS))
        add_bone(bones, ends, &count, LIMB_PELVIS, model, (LimbPoint){ LIMB_PELVIS, { 0.0f, 0.0f, model->zmin } },
                 (LimbPoint){ LIMB_PELVIS, { 0.0f, 0.0f, model->zmax } });
    return count;
}

static s32 body_bones(s16 body, Bone *bones, bool cyborg)
{
    f32 perUnit = sprite_scale(&gpSprite[body]) * XY_PER_UNIT;
    LimbPoint ends[BONES_MAX * 2];
    s32 at[BONES_MAX * 2][3];
    s32 i, count = 0;

    if (cyborg)
    {
        const Skeleton *skeleton = getSkeleton(gpSprite[body].picnum);
        const Actor *actor = sprite_actor(body);

        for (i = 0; i < MIN(SKELETON_JOINT_COUNT(skeleton), BONES_MAX); i++)
        {
            const ModelInfo *model = limb_model(skeleton, i);

            if ((model != NULL) && !is_hidden(actor, i))
                add_bone(bones, ends, &count, i, model, joint_of(i), estimated_end(i, model));
        }
    }
    else
        count = human_bones(body, bones, ends);
    if (!posedbody_get_limb_points(body, ends, count * 2, at))
        return 0;

    for (i = 0; i < count; i++)
    {
        to_even_scale(at[i * 2], bones[i].from);
        to_even_scale(at[(i * 2) + 1], bones[i].to);
        bones[i].radius *= perUnit;
    }
    return count;
}

static void shooter_eye(const SpriteType *hit, f32 eye[3])
{
    s32 player = SPRITE_FIRING_PLAYER(hit);
    s32 at[3];

    if ((player >= 0) && (player < gPlayerCount) && (PLAYER_SPRITE(&gPlayer[player]) == hit->hitag))
    {
        at[0] = gPlayer[player].xpos;
        at[1] = gPlayer[player].ypos;
        at[2] = gPlayer[player].zpos;
    }
    else
    {
        at[0] = gpSprite[hit->hitag].x;
        at[1] = gpSprite[hit->hitag].y;
        at[2] = gpSprite[hit->hitag].z - ESTIMATED_EYE_HEIGHT;
    }
    to_even_scale(at, eye);
}

/* Follow the shot from the body's hit point. Clip the ray to the two end planes
   and the cylinder wall. The first distance common to both intervals is the hit. */
static f32 distance_to_bone(const f32 start[3], const f32 line[3], const Bone *bone)
{
    f32 axis[3], to[3], offset[3], across[3];
    f32 length, along, slope, a, b, c, root;
    f32 first = 0.0f;
    f32 last = FLT_MAX;
    s32 i;

    vec3_sub(bone->to, bone->from, axis);
    vec3_sub(start, bone->from, to);
    length = vec3_normalise(axis);
    along = vec3_dot(to, axis);
    slope = vec3_dot(line, axis);
    for (i = 0; i < 3; i++)
    {
        offset[i] = to[i] - (axis[i] * along);
        across[i] = line[i] - (axis[i] * slope);
    }

    if (fabsf(slope) > HIT_TEST_EPSILON)
    {
        first = MAX(first, MIN(-along / slope, (length - along) / slope));
        last = MIN(last, MAX(-along / slope, (length - along) / slope));
    }
    else if ((along < 0.0f) || (along > length))
        return NO_HIT;

    a = vec3_dot(across, across);
    b = vec3_dot(offset, across);
    c = vec3_dot(offset, offset) - (bone->radius * bone->radius);
    if (a > HIT_TEST_EPSILON)
    {
        root = (b * b) - (a * c);
        if (root < 0.0f)
            return NO_HIT;
        root = sqrtf(root);
        first = MAX(first, (-b - root) / a);
        last = MIN(last, (-b + root) / a);
    }
    else if (c > 0.0f)
        return NO_HIT;

    return (first <= last) ? first : NO_HIT;
}

/* the game only reports where the bullet met the body's box, not which limb */
static s32 bone_struck(s16 body, s16 hit, bool cyborg, s32 *wound)
{
    const SpriteType *at = &gpSprite[hit];
    Bone bones[BONES_MAX];
    s32 struck[3] = { at->x, at->y, at->z };
    f32 eye[3], point[3], line[3], distance;
    f32 nearest = NO_HIT;
    f32 pelvis = NO_HIT;
    s32 count, i;
    s32 limb = cyborg ? CYBORG_ENFORCER_TORSO : LIMB_TORSO;

    if (!cyborg)
        *wound = LIMB_TORSO;
    if ((at->hitag < 0) || (at->hitag >= MAXSPRITES))
        return limb;
    shooter_eye(at, eye);
    to_even_scale(struck, point);
    vec3_sub(point, eye, line);
    if (vec3_normalise(line) < HIT_TEST_EPSILON)
        return limb;

    count = body_bones(body, bones, cyborg);
    for (i = 0; i < count; i++)
    {
        distance = distance_to_bone(point, line, &bones[i]);
        /* The pelvis and the Cyborg's separate rig are for appearance only. */
        if (!cyborg && (bones[i].limb == LIMB_PELVIS))
            pelvis = distance;
        else if (distance < nearest)
        {
            nearest = distance;
            limb = bones[i].limb;
        }
    }
    if (!cyborg)
        *wound = limb;
    return (pelvis < nearest) ? LIMB_PELVIS : limb;
}

static void behead(s16 body)
{
    SpriteType *spr = &gpSprite[body];
    Actor *actor = sprite_actor(body);
    s16 headless = gpHeadshotCharacters[ACTOR_TYPE(actor)];

    /* the game may already have swapped in a wounded character */
    if ((spr->picnum == sLivingPicnum[body]) && (headless >= 0) && (getSkeleton(headless) != NULL))
        spr->picnum = headless;
    if (!is_headless_character(body))
        ACTOR_HIDDEN_LIMBS(actor) |= 1 << LIMB_HEAD;
}

static void cut_off(s16 body, s32 cut)
{
    u32 limbs = 0;
    s32 end = hand_or_foot_below(cut);
    s32 limb;

    for (limb = cut; limb <= end; limb++)
        limbs |= 1 << limb;
    severedlimb_throw(body, limbs);
    ACTOR_HIDDEN_LIMBS(sprite_actor(body)) |= limbs;
    if (limb_is_in_leg(cut))
        corpse_fall_without_leg(body);
}

static void sever(s16 body, s32 cut)
{
    const SpriteType *spr = &gpSprite[body];
    LimbPoint stump = joint_of(cut);
    s32 at[1][3];

    if (cut == LIMB_HEAD)
        behead(body);
    else
        cut_off(body, cut);

    if (posedbody_get_limb_points(body, &stump, 1, at))
    {
        spawnEffect(at[0][0], at[0][1], at[0][2], spr->sectnum, EFFECT_BLOOD_PUFF, BLOOD_COLOUR_RED);
        if (is_dead(body))
            mist_spawn(MIST_BURSTING, MIST_MAROON, at[0][0], at[0][1], at[0][2], spr->sectnum, STUMP_MIST_WIDTH,
                       MIST_BLOOD_TICKS);
    }
}

static void reset_counts(s16 body)
{
    memset(sWounds[body], 0, sizeof(sWounds[body]));
    sLivingPicnum[body] = gpSprite[body].picnum;
}

void wounds_load_map(void)
{
    memset(sDamageMask, 0, sizeof(sDamageMask));
}

void wounds_forget_sprite(s16 sprite)
{
    sDamageMask[sprite] = 0;
}

void wounds_reset(s16 body)
{
    reset_counts(body);
    sDamageMask[body] = 0;
}

s16 wounds_living_picnum(s16 body)
{
    return sLivingPicnum[body];
}

u32 wounds_damage_mask(s16 sprite)
{
    return sDamageMask[sprite];
}

void wounds_copy_limb(s16 body, s16 piece, u32 limbs)
{
    sDamageMask[piece] = sDamageMask[body] & limbs;
}

/* Resolve the joint once. Only the damage routine knows whether the hit costs health. */
u32 wounds_hit(s16 body, s16 hit, bool bullet)
{
    const Actor *actor = sprite_actor(body);
    s32 weapon = gpSprite[hit].lotag;
    bool energy = (weapon == WEAPON_VOLT_CANNON) || (weapon == WEAPON_GAMMA_CANNON);
    bool count = configPersistentCorpses || corpse_will_return(body);
    bool human;
    u32 mask = 0;
    s32 part;

    if (actor == NULL)
        return 0;
    /* Until death, count only this tick's hits toward dismemberment. Visible damage persists across ticks. */
    if (count && !is_dead(body) && (sLastHitTick[body] != (u32)gGameTicks))
    {
        sLastHitTick[body] = (u32)gGameTicks;
        reset_counts(body);
    }
    if (!bullet && !(is_dead(body) && energy))
        return 0;

    human = is_humanoid(body);
    part = (ACTOR_HIT_HEIGHT(actor) < BODY_HIT_HEIGHT_LEAST) ? LIMB_HEAD : LIMB_TORSO;
    if (human || is_cyborg(body))
        mask = 1u << bone_struck(body, hit, !human, &part);
    if (!count || (weapon < 0) || (weapon >= WEAPON_COUNT))
        return mask;
    sWounds[body][part] = (u8)MIN(sWounds[body][part] + sWoundsPerHit[weapon], WOUNDS_MAX);
    return mask;
}

void wounds_mark_damage(s16 body, u32 hitMask, s32 attack)
{
    s16 stat = gpSprite[body].statnum;

    if (!CAMPAIGN || ((stat != STAT_ENEMY) && (stat != STAT_CORPSE)))
        return;
    if ((attack == ATTACK_FREEZE) || (attack == ATTACK_GAS))
        return;
    /* Direct damage skips wounds_hit. Only this tick's hits count toward a live enemy's death. */
    if ((stat == STAT_ENEMY) && (sLastHitTick[body] != (u32)gGameTicks))
        memset(sWounds[body], 0, sizeof(sWounds[body]));
    if (hitMask == 0)
    {
        /* Blasts and direct damage have no shot line. */
        if (is_humanoid(body))
            hitMask = 1u << LIMB_TORSO;
        else if (is_cyborg(body))
            hitMask = 1u << CYBORG_ENFORCER_TORSO;
    }
    sDamageMask[body] |= hitMask;
}

bool wounds_is_torso_broken(s16 body)
{
    return sWounds[body][LIMB_TORSO] >= TORSO_TOUGHNESS;
}

bool wounds_has_lost_leg(s16 body)
{
    const Actor *actor = sprite_actor(body);

    return (actor != NULL) && (is_hidden(actor, LIMB_LEFT_FOOT) || is_hidden(actor, LIMB_RIGHT_FOOT)) &&
           is_humanoid(body);
}

void wounds_sever(s16 body)
{
    bool corpse = (gpSprite[body].statnum == STAT_CORPSE);
    bool severed = false;
    s32 limb;

    if (!is_humanoid(body))
        return;
    for (limb = 0; limb < LIMB_COUNT; limb++)
    {
        if ((sWounds[body][limb] < LIMB_TOUGHNESS) || (limb == LIMB_TORSO) || is_gone(body, limb))
            continue;
        /* the game has its own death for a headshot that kills */
        if ((limb == LIMB_HEAD) && !corpse)
            continue;
        sever(body, limb);
        severed = true;
    }
    if (severed)
        gibs_squish(body);
}

bool wounds_try_throw_burst_parts(s16 body, bool head)
{
    const Actor *actor = sprite_actor(body);
    s32 i, limb;
    u32 piece;

    if (!configGibbing || !is_humanoid(body))
        return false;
    for (i = 0; i < ARRAY_COUNT(sTopLimbs); i++)
    {
        s32 end = hand_or_foot_below(sTopLimbs[i]);

        piece = 0;
        for (limb = sTopLimbs[i]; limb <= end; limb++)
        {
            if (is_hidden(actor, limb))
                continue;
            piece |= 1 << limb;
            if (port_random_below(BURST_PIECE_ENDS_ONE_IN) == 0)
            {
                severedlimb_throw(body, piece);
                piece = 0;
            }
        }
        severedlimb_throw(body, piece);
    }
    if (head && !is_gone(body, LIMB_HEAD))
        severedlimb_throw(body, 1 << LIMB_HEAD);
    return true;
}

/* Limb models are open at the joint, which shows when the next limb is gone. Torsos are closed at the
   neck and shoulders, and a cap would only cover an open chest. */
void wounds_draw_stump(s16 body, s32 limb)
{
    const Actor *actor = sprite_actor(body);
    const Skeleton *skeleton;
    s32 next;

    if ((limb == LIMB_TORSO) || (actor == NULL) || (ACTOR_HIDDEN_LIMBS(actor) == 0) || !is_humanoid(body))
        return;
    skeleton = getSkeleton(gpSprite[body].picnum);
    for (next = 0; next < LIMB_COUNT; next++)
    {
        if (is_hidden(actor, next) && (JOINT_PARENT(&SKELETON_JOINTS(skeleton)[next]) == limb))
        {
            gibcap_draw_model(limb_model(skeleton, limb));
            return;
        }
    }
}
