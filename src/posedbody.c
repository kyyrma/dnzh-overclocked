#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/41940.h"
#include "code0/FDE0.h"
#include "code0/graphics.h"
#include "code0/data/modelinfo.h"

#include "configfile.h"
#include "crouch.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "limbs.h"
#include "mathutil.h"
#include "player_state.h"
#include "port_random.h"
#include "pose.h"
#include "vec3.h"
#include "posedbody.h"

#define START_SCATTER_XY          24
#define FLY_OUTWARD_XY_MIN        24
#define START_Z_ABOVE_FLOOR_MIN   0x300
#define START_Z_BELOW_CEILING_MIN 0x200
#define SIGHT_Z_ABOVE_BODY        0x300

/* the game's aim-to-pose arithmetic: the arms take the aim up to 30 degrees up or 40 down, the torso the rest */
#define AIM_POSE_PER_PITCH      32
#define AIM_ARMS_UP_ANGLE_MAX   5461.0f
#define AIM_ARMS_DOWN_ANGLE_MAX 7281.0f

typedef struct {
    s32 x, y, z;
} MapPoint;

typedef struct {
    Matrix4f world[SKELETON_LIMBS_MAX];
    bool posed[SKELETON_LIMBS_MAX];
    s32 count;
} PosedSkeleton;

static void limb_matrix(const Skeleton *skeleton, s16 sprite, s32 limb, Matrix4f out)
{
    const Pose *pose = sprite_pose(sprite);
    bool human = (SKELETON_KIND(skeleton) == SKELETON_HUMAN);
    f32 pitch = 0.0f;
    f32 roll = 0.0f;
    f32 heading = 0.0f;
    f32 rootAt[3];
    const f32 *root = NULL;
    bool upper;

    if (POSE_LOWER_ANIM(pose) != NULL)
    {
        upper = (limb >= LIMB_TORSO) && human && !crouch_swings_limb(sprite, limb);
        pose_get_angles(sprite, limb, upper, &pitch, &roll, &heading);

        if (human && (gpSprite[sprite].statnum != STAT_PLAYER))
        {
            f32 aim = ACTOR_AIM_PITCH(sprite_actor(sprite)) * AIM_POSE_PER_PITCH;
            f32 arms = (aim >= 0.0f) ? CLAMP_MAX(aim, AIM_ARMS_UP_ANGLE_MAX) : CLAMP_MIN(aim, -AIM_ARMS_DOWN_ANGLE_MAX);
            f32 torso = (aim >= 0.0f) ? CLAMP_MIN(aim - AIM_ARMS_UP_ANGLE_MAX, 0.0f)
                                      : CLAMP_MAX(aim + AIM_ARMS_DOWN_ANGLE_MAX, 0.0f);

            if ((limb == LIMB_HEAD) || (limb == LIMB_LEFT_UPPER_ARM) || (limb == LIMB_RIGHT_UPPER_ARM))
                pitch += arms;
            if (limb == LIMB_TORSO)
                pitch += torso;
        }

        if (pose_is_root_limb(skeleton, limb))
        {
            pose_get_root(sprite, &rootAt[0], &rootAt[1], &rootAt[2]);
            root = rootAt;
        }
    }
    pose_build_limb_matrix(skeleton, limb, pitch, roll, heading, root, out);
}

static const Skeleton *skeleton_of(s16 sprite)
{
    const SpriteType *spr;

    if ((sprite < 0) || (sprite >= MAXSPRITES))
        return NULL;
    spr = &gpSprite[sprite];
    if (!(spr->cstat & CSTAT_MODEL) || (sprite_actor(sprite) == NULL) || (spr->sectnum < 0) || (spr->xrepeat == 0))
        return NULL;
    return getSkeleton(spr->picnum);
}

static void pose_skeleton(const Skeleton *skeleton, s16 sprite, PosedSkeleton *posed)
{
    const Joint *joints = SKELETON_JOINTS(skeleton);
    Matrix4f root, local;
    s32 limb, parent;
    bool progress = true;

    pose_get_sprite_matrix(sprite, sprite_scale(&gpSprite[sprite]), root);
    memset(posed->posed, 0, sizeof(posed->posed));
    posed->count = MIN(SKELETON_JOINT_COUNT(skeleton), SKELETON_LIMBS_MAX);
    while (progress)
    {
        progress = false;
        for (limb = 0; limb < posed->count; limb++)
        {
            parent = JOINT_PARENT(&joints[limb]);
            if (posed->posed[limb])
                continue;
            if ((parent != -1) && ((parent < 0) || (parent >= posed->count) || !posed->posed[parent]))
                continue;
            limb_matrix(skeleton, sprite, limb, local);
            grMtxCatF(local, (parent == -1) ? root : posed->world[parent], posed->world[limb]);
            posed->posed[limb] = true;
            progress = true;
        }
    }
}

static void to_map(Matrix4f world, f32 x, f32 y, f32 z, MapPoint *out)
{
    grMtxXFMF(world, x, y, z, &x, &y, &z);
    out->x = lroundf(x * XY_PER_UNIT);
    out->y = lroundf(y * XY_PER_UNIT);
    out->z = lroundf(z * HEIGHT_PER_UNIT);
}

static s32 limb_middles(const Skeleton *skeleton, PosedSkeleton *posed, MapPoint middles[SKELETON_LIMBS_MAX],
                        MapPoint *middle)
{
    s32 limb;
    s32 count = 0;
    s64 x = 0;
    s64 y = 0;
    s64 z = 0;

    for (limb = 0; limb < posed->count; limb++)
    {
        const ModelInfo *model = skeleton->model_list[limb];

        if ((model == NULL) || !posed->posed[limb])
            continue;
        to_map(posed->world[limb], (model->xmin + model->xmax) / 2.0f, (model->ymin + model->ymax) / 2.0f,
               (model->zmin + model->zmax) / 2.0f, &middles[count]);
        x += middles[count].x;
        y += middles[count].y;
        z += middles[count].z;
        count++;
    }
    if (count > 0)
    {
        middle->x = (s32)(x / count);
        middle->y = (s32)(y / count);
        middle->z = (s32)(z / count);
    }
    return count;
}

static bool start_at(s16 gib, s16 body, const MapPoint *point)
{
    SpriteType *spr = &gpSprite[gib];
    const SpriteType *from = &gpSprite[body];
    s16 sector = from->sectnum;
    s32 ceilz, florz, z;

    updateSector(point->x, point->y, &sector);
    if (sector < 0)
        return false;

    getzsOfSlope(sector, point->x, point->y, &ceilz, &florz);
    if ((florz - ceilz) < (START_Z_ABOVE_FLOOR_MIN + START_Z_BELOW_CEILING_MIN))
        return false;
    z = CLAMP(point->z, ceilz + START_Z_BELOW_CEILING_MIN, florz - START_Z_ABOVE_FLOOR_MIN);
    if (!canSee(from->x, from->y, from->z - SIGHT_Z_ABOVE_BODY, from->sectnum, point->x, point->y, z, sector))
        return false;

    spr->x = point->x;
    spr->y = point->y;
    spr->z = z;
    sprite_enter_sector(gib, sector);
    return true;
}

static void fly_from(s16 gib, const MapPoint *middle)
{
    SpriteType *spr = &gpSprite[gib];
    s32 x = spr->x - middle->x;
    s32 y = spr->y - middle->y;

    if ((klabs(x) + klabs(y)) >= FLY_OUTWARD_XY_MIN)
        spr->ang = getAngle(x, y) & ANGLE_MASK;
}

void posedbody_place_gib(s16 gib, s16 body)
{
    const Skeleton *skeleton = skeleton_of(body);
    PosedSkeleton posed;
    MapPoint middles[SKELETON_LIMBS_MAX], middle, point;
    s32 count;

    if ((skeleton == NULL) || !configGibbing)
        return;
    pose_skeleton(skeleton, body, &posed);
    count = limb_middles(skeleton, &posed, middles, &middle);
    if (count == 0)
        return;

    point = middles[port_random_below(count)];
    point.x += port_random_between(-START_SCATTER_XY, START_SCATTER_XY);
    point.y += port_random_between(-START_SCATTER_XY, START_SCATTER_XY);
    if (start_at(gib, body, &point))
        fly_from(gib, &middle);
}

void posedbody_place_limb(s16 gib, s16 body, s32 limb)
{
    const Skeleton *skeleton = skeleton_of(body);
    PosedSkeleton posed;
    MapPoint middles[SKELETON_LIMBS_MAX], middle, point;

    if ((skeleton == NULL) || !configGibbing || (limb < 0))
        return;
    pose_skeleton(skeleton, body, &posed);
    if ((limb >= posed.count) || !posed.posed[limb])
        return;

    to_map(posed.world[limb], 0.0f, 0.0f, 0.0f, &point);
    if (!start_at(gib, body, &point))
        return;
    if (limb_middles(skeleton, &posed, middles, &middle) > 0)
        fly_from(gib, &middle);
    pose_set_sprite_rotation(gib, posed.world[limb][0], posed.world[limb][1], posed.world[limb][2]);
}

bool posedbody_get_limb_points(s16 body, const LimbPoint *points, s32 count, s32 (*out)[3])
{
    const Skeleton *skeleton = skeleton_of(body);
    PosedSkeleton posed;
    MapPoint point;
    s32 i, limb;

    if (skeleton == NULL)
        return false;
    pose_skeleton(skeleton, body, &posed);
    for (i = 0; i < count; i++)
    {
        limb = points[i].limb;
        if ((limb < 0) || (limb >= posed.count) || !posed.posed[limb])
            return false;
        to_map(posed.world[limb], points[i].at[0], points[i].at[1], points[i].at[2], &point);
        out[i][0] = point.x;
        out[i][1] = point.y;
        out[i][2] = point.z;
    }
    return true;
}

/* in the form the game's hit test takes a model's box: model units along the sprite's heading, z up from its origin */
bool posedbody_get_box(s16 body, ModelInfo *box)
{
    const Skeleton *skeleton = skeleton_of(body);
    const SpriteType *spr = &gpSprite[body];
    PosedSkeleton posed;
    MapPoint corner;
    f32 mapPerModelUnit, low[3], high[3], at[3], modelLow[3], modelHigh[3];
    s32 limb, i, x, y;
    bool any = false;

    if ((skeleton == NULL) || (spr->yrepeat == 0))
        return false;

    pose_skeleton(skeleton, body, &posed);
    mapPerModelUnit = sprite_scale(spr) * XY_PER_UNIT;
    for (limb = 0; limb < posed.count; limb++)
    {
        const ModelInfo *model = skeleton->model_list[limb];

        if ((model == NULL) || !posed.posed[limb])
            continue;
        modelLow[0] = model->xmin;
        modelLow[1] = model->ymin;
        modelLow[2] = model->zmin;
        modelHigh[0] = model->xmax;
        modelHigh[1] = model->ymax;
        modelHigh[2] = model->zmax;
        for (i = 0; i < BOX_CORNERS; i++)
        {
            f32 point[3];

            vec3_box_corner(modelLow, modelHigh, i, point);
            to_map(posed.world[limb], point[0], point[1], point[2], &corner);
            rotatePoint(spr->x, spr->y, corner.x, corner.y, (ANGLE_QUARTER_TURN - spr->ang) & ANGLE_MASK, &x, &y);
            at[0] = (x - spr->x) / mapPerModelUnit;
            at[1] = -(y - spr->y) / mapPerModelUnit;
            at[2] = (f32)(spr->z - corner.z) / spr->yrepeat;
            vec3_grow_bounds(low, high, at, !any);
            any = true;
        }
    }
    if (!any)
        return false;

    box->xmin = (s16)floorf(low[0]);
    box->xmax = (s16)ceilf(high[0]);
    box->ymin = (s16)floorf(low[1]);
    box->ymax = (s16)ceilf(high[1]);
    box->zmin = (s16)floorf(low[2]);
    box->zmax = (s16)ceilf(high[2]);
    return true;
}
