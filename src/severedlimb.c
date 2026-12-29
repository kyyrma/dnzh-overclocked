#include "snapshot_sections.h"

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/41940.h"
#include "code0/FDE0.h"
#include "code0/data/modelinfo.h"
#include "code0/graphics.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "gibcap.h"
#include "gibs.h"
#include "limbs.h"
#include "mathutil.h"
#include "player_state.h"
#include "posedbody.h"
#include "replacements.h"
#include "wounds.h"
#include "severedlimb.h"

#define LIMB_GIB_KEY  (1 << 30) /* above every picnum, which keys a prop's hull */
#define KEY_LIMB_BITS 16

#define HEAD_LIFT_PERCENT  130
#define ARM_LIFT_PERCENT   115
#define LEG_LIFT_PERCENT   65
#define OTHER_LIFT_PERCENT 100

static s16 sCharacterPicnum[MAXSPRITES];
static u16 sLimbMask[MAXSPRITES];

static s32 first_limb(u32 limbs)
{
    s32 limb;

    for (limb = 0; limb < LIMB_COUNT; limb++)
        if (limbs & (1 << limb))
            return limb;
    return -1;
}

static s32 lift_percent(s32 limb)
{
    if (limb == LIMB_HEAD)
        return HEAD_LIFT_PERCENT;
    if (limb_is_in_left_arm(limb) || limb_is_in_right_arm(limb))
        return ARM_LIFT_PERCENT;
    if (limb_is_in_leg(limb))
        return LEG_LIFT_PERCENT;
    return OTHER_LIFT_PERCENT;
}

/* the limbs fly off as one piece, hung from the first of them */
s16 severedlimb_throw(s16 sprite, u32 limbs)
{
    SpriteType *body = &gpSprite[sprite];
    const Skeleton *skeleton = getSkeleton(body->picnum);
    s32 limb, first;
    s16 newest;

    if ((limbs == 0) || (skeleton == NULL))
        return -1;
    for (limb = 0; limb < LIMB_COUNT; limb++)
        if (limb_model(skeleton, limb) == NULL)
            limbs &= ~(1 << limb);
    first = first_limb(limbs);
    if (first < 0)
        return -1;

    /* the game only draws a model sprite whose picnum has a model */
    if (prop_model(GIB_LIMB) == NULL)
        gModelList[GIB_LIMB - MODELLIST] = skeleton->model_list[first];
    newest = gibs_throw_one(body, GIB_LIMB);
    if ((newest < 0) || (gpSprite[newest].picnum != GIB_LIMB))
        return -1;
    sCharacterPicnum[newest] = body->picnum;
    sLimbMask[newest] = (u16)limbs;
    wounds_copy_limb(sprite, newest, limbs);
    gpSprite[newest].xrepeat = body->xrepeat;
    gpSprite[newest].yrepeat = body->yrepeat;
    posedbody_place_limb(newest, sprite, first);
    SPRITE_ZVEL(&gpSprite[newest]) = clamp_s16((SPRITE_ZVEL(&gpSprite[newest]) * lift_percent(first)) / 100);
    return newest;
}

bool severedlimb_draw(s16 sprite)
{
    ModelInfo *models[LIMB_COUNT];
    f32 offsets[LIMB_COUNT][3];
    s32 key, i, count;
    u16 limbs;

    count = severedlimb_get_models(sprite, models, offsets, &key);
    if (count == 0)
        return false;

    /* severedlimb_get_models keeps joint order. Physics still uses the original hull. */
    limbs = sLimbMask[sprite];
    gibcap_draw_model(models[0]);
    replacements_draw_limb(sCharacterPicnum[sprite], first_limb(limbs), models[0], -1, wounds_damage_mask(sprite));
    for (i = 1; i < count; i++)
    {
        if (gModelMatrixCount >= MODEL_MTX_MAX)
            break;

        grTranslate(&gpDynamic->mtx3[gModelMatrixCount], offsets[i][0], offsets[i][1], offsets[i][2]);
        gSPMatrix(gpDisplayList++, &gpDynamic->mtx3[gModelMatrixCount], G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
        gModelMatrixCount++;
        gibcap_draw_model(models[i]);
        limbs &= limbs - 1;
        replacements_draw_limb(sCharacterPicnum[sprite], first_limb(limbs), models[i], -1, wounds_damage_mask(sprite));
        gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
    }
    return true;
}

s32 severedlimb_get_models(s16 sprite, ModelInfo *models[], f32 offsets[][3], s32 *key)
{
    const Skeleton *skeleton;
    const Joint *joints;
    ModelInfo *model;
    s32 first, limb;
    s32 count = 0;

    if ((sprite < 0) || (sprite >= MAXSPRITES) || (gpSprite[sprite].picnum != GIB_LIMB) ||
        (sCharacterPicnum[sprite] <= 0))
        return 0;
    skeleton = getSkeleton(sCharacterPicnum[sprite]);
    first = first_limb(sLimbMask[sprite]);
    if ((skeleton == NULL) || (first < 0))
        return 0;

    joints = SKELETON_JOINTS(skeleton);
    for (limb = first; limb < LIMB_COUNT; limb++)
    {
        model = limb_model(skeleton, limb);
        if (!(sLimbMask[sprite] & (1 << limb)) || (model == NULL))
            continue;

        models[count] = model;
        offsets[count][0] = (JOINT_X(&joints[limb]) - JOINT_X(&joints[first])) * JOINT_SCALE;
        offsets[count][1] = (JOINT_Y(&joints[limb]) - JOINT_Y(&joints[first])) * JOINT_SCALE;
        offsets[count][2] = (JOINT_Z(&joints[limb]) - JOINT_Z(&joints[first])) * JOINT_SCALE;
        count++;
    }
    *key = LIMB_GIB_KEY | (sCharacterPicnum[sprite] << KEY_LIMB_BITS) | sLimbMask[sprite];
    return count;
}
