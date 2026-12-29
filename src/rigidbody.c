#include "snapshot_sections.h"

#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/16FF0.h"
#include "code0/41940.h"
#include "code0/audio.h"
#include "code0/8EFE0.h"
#include "code0/data/modelinfo.h"

#include "bloodstains.h"
#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gibs.h"
#include "limbs.h"
#include "mathutil.h"
#include "player_state.h"
#include "port_random.h"
#include "pose.h"
#include "severedlimb.h"
#include "vec3.h"
#include "weapon.h"
#include "rigidbody.h"

/* Lengths use drawing units (map x/4, y/4, z/64, z down), angles in radians, times in ticks. */
#define SUBSTEPS               3
#define ANG_DRAG_PER_TICK      0.006f
#define RESTITUTION_SPEED_MIN  2.5f
#define FRICTION               0.55f
#define PENETRATION_CORRECTION 0.8f
#define CONTACT_SLOP           0.05f
#define SOLVER_ITERATIONS      8
#define ANG_SPEED_MAX          1.2f
#define REST_SPEED             0.45f
#define REST_ANG_SPEED         0.05f
#define REST_TICKS             10
#define FLIGHT_TICKS_MAX       900
#define TRAIL_HEIGHT_MIN       6.0f
#define SLIP_SPEED_MIN         0.0001f

#define CHIP_ANG_SPEED_MIN   0.08f
#define CHIP_ANG_SPEED_SPAN  0.22f
#define SHEET_THICKNESS_MAX  1.0f
#define SHEET_HALF_THICKNESS 0.6f

#define THROWN_SUBSTEPS                  8
#define THROWN_GRAVITY                   (100.0f / HEIGHT_PER_UNIT)
#define THROWN_DRAG_PER_TICK             0.015f
#define THROWN_START_SCALE               0.15f
#define THROWN_SCALE_PER_TICK            0.1f
#define THROWN_DRIFT_TICKS               4
#define THROWN_FIRST_BOUNCE_KEPT_MAX     0.5f
#define THROWN_CHARACTER_BOUNCE_KEPT_MAX 0.07f
#define THROWN_ANG_SPEED                 0.3f
#define THROWN_SPIN_AXIS_JITTER          (1.0f / 512.0f)
#define THROWN_BOUNCE_SPIN_KEPT          0.5f
#define THROWN_BOUNCE_SPEED_MIN          6.0f
#define THROWN_SOUND_COOLDOWN_TICKS      4
#define THROWN_WALL_SKID                 0.1f
#define THROWN_FLOOR_SKID                0.35f
#define THROWN_ROLL_PER_SPEED            0.01f
#define THROWN_ROLL_ANG_SPEED_MAX        0.5f
#define THROWN_ROLL_TICKS_MAX            120
#define THROWN_WAKE_DISTANCE             1.5f
#define THROWN_UPRIGHT_COS               0.6f
#define THROWN_TOPPLE_ANG_ACCEL          0.04f
#define THROWN_TOPPLE_LEAN_MIN           0.001f
#define THROWN_CRUSH_HEIGHT              256 /* map Z units */
#define PIPEBOMB_PICKUP_DELAY_TICKS      15
#define WATER_KEPT_PER_TICK              0.667f /* a swimmer's sinking speed kept a tick, from the game's 37090.c */
#define WATER_THROW_KEPT_PER_TICK        0.9f   /* a throw under water carries about a third as far as on land */

/* Slope sample spacing and clip radii are in map XY units. */
#define SLOPE_SAMPLE_XY 64
#define HEADING_SCALE   256.0f /* getAngle takes integers, so a velocity is scaled up to keep its direction */
#define CLIP_RADIUS_MIN 24
#define CLIP_RADIUS_MAX 96

#define HULL_POINTS   14
#define HULLS         96
#define HULL_HALF_MIN 0.5f
#define BOX_SLACK     3

typedef struct {
    s32 key;
    s32 count;
    f32 points[HULL_POINTS][3];
    f32 middle[3];
    f32 half[3];
} Hull;

enum { KIND_GIB, KIND_CHIP, KIND_WRECKAGE, KIND_PIPEBOMB, KIND_DYNAMITE, KIND_BOMB };

typedef struct {
    f32 gravity, airDrag;
    f32 floorRestitution, wallRestitution;
    f32 contactAngDrag;
    f32 rollingDrag; /* share of a thrown weapon's speed lost a tick on the ground */
    f32 maxSpeed;
    f32 speedPerXy; /* the sprite's xvel for a map unit a tick */
    s32 clipMask;
    bool thrown; /* a weapon out of a hand. A hard hit bounces it as a whole, where a gib is stopped point by point */
    bool breaksWalls, topples;
    s16 bounceSound;
} Material;

typedef struct {
    f32 pos[3];
    f32 vel[3];
    f32 rot[4]; /* quaternion: w, x, y, z */
    f32 prevPos[3];
    f32 prevRot[4];
    f32 angVel[3];
    f32 impactSpeed;
    s32 key;
    s16 hull;
    s16 restTicks;
    s16 age;
    bool touching;
    bool started;
    u8 kind;
    s16 weapon;
    s16 ticksSinceLanding;
    bool bounced;
    f32 hullScale;
    s16 driftTicks;
    f32 drift[3];
    s16 soundCooldown;
} Body;

typedef struct {
    f32 low[3], high[3];
    f32 support[HULL_POINTS][3];
    f32 extent[HULL_POINTS];
    bool any;
} Bounds;

typedef struct {
    s32 arm;
    f32 angular[3], friction[3];
    f32 invMass, reboundSpeed, impulse;
} Contact;

#define DEBRIS                                                                                                         \
    {                                                                                                                  \
        .gravity = 200.0f / HEIGHT_PER_UNIT, .airDrag = 0.004f, .floorRestitution = 0.42f, .wallRestitution = 0.35f,   \
        .contactAngDrag = 0.02f, .maxSpeed = 50.0f, .speedPerXy = 1.0f, .clipMask = CLIP_WALLS,                        \
    }

static const Material sMaterials[] = {
    [KIND_GIB] = { .gravity = RIGIDBODY_GIB_GRAVITY,
                   .airDrag = 0.004f,
                   .floorRestitution = 0.42f,
                   .wallRestitution = 0.50f,
                   .contactAngDrag = 0.02f,
                   .maxSpeed = 50.0f,
                   .speedPerXy = 1.0f,
                   .clipMask = CLIP_WALLS },
    [KIND_CHIP] = DEBRIS,
    [KIND_WRECKAGE] = DEBRIS,
    [KIND_PIPEBOMB] = { .gravity = THROWN_GRAVITY,
                        .airDrag = THROWN_DRAG_PER_TICK,
                        .floorRestitution = 0.45f,
                        .wallRestitution = 0.65f,
                        .contactAngDrag = 0.12f,
                        .rollingDrag = 0.12f,
                        .maxSpeed = 160.0f,
                        .speedPerXy = 8.0f,
                        .clipMask = CLIPMASK_HITSCAN,
                        .thrown = true,
                        .breaksWalls = true,
                        .topples = true,
                        .bounceSound = SOUND_METAL_HIT },
    [KIND_DYNAMITE] = { .gravity = THROWN_GRAVITY,
                        .airDrag = THROWN_DRAG_PER_TICK,
                        .floorRestitution = 0.40f,
                        .wallRestitution = 0.60f,
                        .contactAngDrag = 0.12f,
                        .rollingDrag = 0.12f,
                        .maxSpeed = 160.0f,
                        .speedPerXy = 8.0f,
                        .clipMask = CLIPMASK_HITSCAN,
                        .thrown = true,
                        .topples = true,
                        .bounceSound = SOUND_STICK_HIT },
    [KIND_BOMB] = { .gravity = THROWN_GRAVITY,
                    .airDrag = THROWN_DRAG_PER_TICK,
                    .floorRestitution = 0.50f,
                    .wallRestitution = 0.70f,
                    .contactAngDrag = 0.06f,
                    .rollingDrag = 0.06f,
                    .maxSpeed = 160.0f,
                    .speedPerXy = 8.0f,
                    .clipMask = CLIPMASK_HITSCAN,
                    .thrown = true,
                    .breaksWalls = true,
                    .bounceSound = SOUND_METAL_HIT },
};

static const f32 sSupportDirs[HULL_POINTS][3] = {
    { 1, 0, 0 },  { -1, 0, 0 }, { 0, 1, 0 },   { 0, -1, 0 }, { 0, 0, 1 },   { 0, 0, -1 },  { 1, 1, 1 },
    { 1, 1, -1 }, { 1, -1, 1 }, { 1, -1, -1 }, { -1, 1, 1 }, { -1, 1, -1 }, { -1, -1, 1 }, { -1, -1, -1 },
};

static Hull sHulls[HULLS];
static s32 sHullCount, sHullNext;
static Body sBodies[MAXSPRITES];

static bool is_weapon(const Body *body)
{
    return sMaterials[body->kind].thrown;
}

static void keep_previous(Body *body)
{
    memcpy(body->prevPos, body->pos, sizeof(body->pos));
    memcpy(body->prevRot, body->rot, sizeof(body->rot));
}

static void clamp_length(f32 v[3], f32 max)
{
    f32 length = vec3_length(v);

    if (length > max)
        vec3_scale(v, max / length);
}

static f32 quat_dot(const f32 a[4], const f32 b[4])
{
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]) + (a[3] * b[3]);
}

static bool quat_normalise(f32 q[4])
{
    f32 length = sqrtf(quat_dot(q, q));
    s32 i;

    if (length <= 0.0f)
        return false;
    for (i = 0; i < 4; i++)
        q[i] /= length;
    return true;
}

/* the columns are the model's axes in the world */
static void quat_to_mat3(const f32 q[4], f32 m[3][3])
{
    f32 w = q[0];
    f32 x = q[1];
    f32 y = q[2];
    f32 z = q[3];

    m[0][0] = 1.0f - (2.0f * ((y * y) + (z * z)));
    m[0][1] = 2.0f * ((x * y) - (w * z));
    m[0][2] = 2.0f * ((x * z) + (w * y));
    m[1][0] = 2.0f * ((x * y) + (w * z));
    m[1][1] = 1.0f - (2.0f * ((x * x) + (z * z)));
    m[1][2] = 2.0f * ((y * z) - (w * x));
    m[2][0] = 2.0f * ((x * z) - (w * y));
    m[2][1] = 2.0f * ((y * z) + (w * x));
    m[2][2] = 1.0f - (2.0f * ((x * x) + (y * y)));
}

static void mat3_to_quat(f32 m[3][3], f32 q[4])
{
    f32 trace = m[0][0] + m[1][1] + m[2][2];
    f32 s;

    if (trace > 0.0f)
    {
        s = sqrtf(trace + 1.0f) * 2.0f;
        q[0] = 0.25f * s;
        q[1] = (m[2][1] - m[1][2]) / s;
        q[2] = (m[0][2] - m[2][0]) / s;
        q[3] = (m[1][0] - m[0][1]) / s;
    }
    else if ((m[0][0] > m[1][1]) && (m[0][0] > m[2][2]))
    {
        s = sqrtf(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2.0f;
        q[0] = (m[2][1] - m[1][2]) / s;
        q[1] = 0.25f * s;
        q[2] = (m[0][1] + m[1][0]) / s;
        q[3] = (m[0][2] + m[2][0]) / s;
    }
    else if (m[1][1] > m[2][2])
    {
        s = sqrtf(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2.0f;
        q[0] = (m[0][2] - m[2][0]) / s;
        q[1] = (m[0][1] + m[1][0]) / s;
        q[2] = 0.25f * s;
        q[3] = (m[1][2] + m[2][1]) / s;
    }
    else
    {
        s = sqrtf(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2.0f;
        q[0] = (m[1][0] - m[0][1]) / s;
        q[1] = (m[0][2] + m[2][0]) / s;
        q[2] = (m[1][2] + m[2][1]) / s;
        q[3] = 0.25f * s;
    }
}

static void mat3_mul_vec(f32 m[3][3], const f32 v[3], f32 out[3])
{
    f32 x = (m[0][0] * v[0]) + (m[0][1] * v[1]) + (m[0][2] * v[2]);
    f32 y = (m[1][0] * v[0]) + (m[1][1] * v[1]) + (m[1][2] * v[2]);
    f32 z = (m[2][0] * v[0]) + (m[2][1] * v[1]) + (m[2][2] * v[2]);

    out[0] = x;
    out[1] = y;
    out[2] = z;
}

static void mat3_tmul_vec(f32 m[3][3], const f32 v[3], f32 out[3])
{
    f32 x = (m[0][0] * v[0]) + (m[1][0] * v[1]) + (m[2][0] * v[2]);
    f32 y = (m[0][1] * v[0]) + (m[1][1] * v[1]) + (m[2][1] * v[2]);
    f32 z = (m[0][2] * v[0]) + (m[1][2] * v[1]) + (m[2][2] * v[2]);

    out[0] = x;
    out[1] = y;
    out[2] = z;
}

static void bounds_add(Bounds *bounds, const f32 point[3])
{
    s32 dir;

    vec3_grow_bounds(bounds->low, bounds->high, point, !bounds->any);
    for (dir = 0; dir < HULL_POINTS; dir++)
    {
        f32 extent = vec3_dot(point, sSupportDirs[dir]);

        if (!bounds->any || (extent > bounds->extent[dir]))
        {
            bounds->extent[dir] = extent;
            memcpy(bounds->support[dir], point, sizeof(bounds->support[dir]));
        }
    }
    bounds->any = true;
}

static void bounds_add_model(Bounds *bounds, ModelInfo *model, const f32 offset[3])
{
    const ModelVertex *vertices;
    s32 count, i;
    f32 low[3] = { model->xmin + offset[0], model->ymin + offset[1], model->zmin + offset[2] };
    f32 high[3] = { model->xmax + offset[0], model->ymax + offset[1], model->zmax + offset[2] };
    f32 point[3];

    loadModel(model);
    vertices = (model->vertex_info != NULL) ? (const ModelVertex *)model->vertex_info->ramaddr : NULL;
    count = (vertices != NULL) ? (model->vertex_size / (s32)sizeof(ModelVertex)) : 0;
    for (i = 0; i < count; i++)
        if ((vertices[i].x < model->xmin - BOX_SLACK) || (vertices[i].x > model->xmax + BOX_SLACK) ||
            (vertices[i].y < model->ymin - BOX_SLACK) || (vertices[i].y > model->ymax + BOX_SLACK) ||
            (vertices[i].z < model->zmin - BOX_SLACK) || (vertices[i].z > model->zmax + BOX_SLACK))
            break;

    /* some models carry vertices outside their box, and for those the box makes the better hull */
    if ((count >= 4) && (i == count))
    {
        for (i = 0; i < count; i++)
        {
            point[0] = vertices[i].x + offset[0];
            point[1] = vertices[i].y + offset[1];
            point[2] = vertices[i].z + offset[2];
            bounds_add(bounds, point);
        }
        return;
    }
    for (i = 0; i < BOX_CORNERS; i++)
    {
        vec3_box_corner(low, high, i, point);
        bounds_add(bounds, point);
    }
}

static s32 sprite_models(s16 sprite, ModelInfo *models[LIMB_COUNT], f32 offsets[LIMB_COUNT][3], s32 *key)
{
    s32 count = severedlimb_get_models(sprite, models, offsets, key);

    if (count > 0)
        return count;
    models[0] = prop_model(gpSprite[sprite].picnum);
    if (models[0] == NULL)
        return 0;

    offsets[0][0] = offsets[0][1] = offsets[0][2] = 0.0f;
    *key = gpSprite[sprite].picnum;
    return 1;
}

static void build_hull(Hull *hull, s32 key, ModelInfo *models[], f32 offsets[][3], s32 count)
{
    Bounds bounds;
    s32 j, k, axis;

    memset(&bounds, 0, sizeof(bounds));
    for (j = 0; j < count; j++)
        bounds_add_model(&bounds, models[j], offsets[j]);

    hull->key = key;
    hull->count = 0;
    for (axis = 0; axis < 3; axis++)
    {
        hull->half[axis] = MAX((bounds.high[axis] - bounds.low[axis]) / 2.0f, HULL_HALF_MIN);
        hull->middle[axis] = (bounds.high[axis] + bounds.low[axis]) / 2.0f;
    }
    for (j = 0; j < HULL_POINTS; j++)
    {
        f32 point[3];

        vec3_sub(bounds.support[j], hull->middle, point);
        for (k = 0; k < hull->count; k++)
            if ((hull->points[k][0] == point[0]) && (hull->points[k][1] == point[1]) &&
                (hull->points[k][2] == point[2]))
                break;
        if (k == hull->count)
            memcpy(hull->points[hull->count++], point, sizeof(point));
    }

    for (axis = 0; axis < 3; axis++)
        if (((bounds.high[axis] - bounds.low[axis]) < SHEET_THICKNESS_MAX) && ((hull->count * 2) <= HULL_POINTS))
        {
            for (j = 0; j < hull->count; j++)
            {
                memcpy(hull->points[hull->count + j], hull->points[j], sizeof(hull->points[j]));
                hull->points[j][axis] -= SHEET_HALF_THICKNESS;
                hull->points[hull->count + j][axis] += SHEET_HALF_THICKNESS;
            }
            hull->count *= 2;
            hull->half[axis] = SHEET_HALF_THICKNESS;
        }
}

static s32 find_hull(s16 sprite)
{
    ModelInfo *models[LIMB_COUNT];
    f32 offsets[LIMB_COUNT][3];
    s32 key, count, i;

    count = sprite_models(sprite, models, offsets, &key);
    if (count == 0)
        return -1;

    for (i = 0; i < sHullCount; i++)
        if (sHulls[i].key == key)
            return i;

    i = (sHullCount < HULLS) ? sHullCount++ : (sHullNext++ % HULLS);
    build_hull(&sHulls[i], key, models, offsets, count);
    return i;
}

static bool hull_valid(const Body *body)
{
    return (body->hull >= 0) && (body->hull < sHullCount) && (sHulls[body->hull].key == body->key);
}

static const Hull *body_hull(s16 sprite, Body *body)
{
    if (!hull_valid(body))
    {
        s32 hull = find_hull(sprite);

        if (hull < 0)
            return NULL;
        body->hull = (s16)hull;
        body->key = sHulls[hull].key;
    }
    return &sHulls[body->hull];
}

static void hull_arms(const Hull *hull, f32 scale, f32 m[3][3], f32 arms[HULL_POINTS][3])
{
    s32 i;

    for (i = 0; i < hull->count; i++)
    {
        f32 local[3] = { hull->points[i][0] * scale, hull->points[i][1] * scale, hull->points[i][2] * scale };

        mat3_mul_vec(m, local, arms[i]);
    }
}

/* the inertia is that of the hull's box */
static void inv_inertia_mul(const Hull *hull, f32 scale, f32 m[3][3], const f32 v[3], f32 out[3])
{
    f32 a = hull->half[0] * scale;
    f32 b = hull->half[1] * scale;
    f32 c = hull->half[2] * scale;
    f32 local[3];

    mat3_tmul_vec(m, v, local);
    local[0] *= 3.0f / ((b * b) + (c * c));
    local[1] *= 3.0f / ((a * a) + (c * c));
    local[2] *= 3.0f / ((a * a) + (b * b));
    mat3_mul_vec(m, local, out);
}

static void point_velocity(const Body *body, const f32 arm[3], f32 out[3])
{
    vec3_cross(body->angVel, arm, out);
    vec3_add_scaled(out, body->vel, 1.0f);
}

static f32 inv_effective_mass(const Hull *hull, f32 scale, f32 m[3][3], const f32 arm[3], const f32 dir[3],
                              f32 angular[3])
{
    f32 torque[3], along[3];

    vec3_cross(arm, dir, torque);
    inv_inertia_mul(hull, scale, m, torque, angular);
    vec3_cross(angular, arm, along);
    return 1.0f + vec3_dot(dir, along);
}

/* returns how fast a point of the body slides along a surface, and sets dir to the way friction pushes it */
static f32 slip_direction(const Body *body, const f32 arm[3], const f32 normal[3], f32 dir[3])
{
    f32 slide;

    point_velocity(body, arm, dir);
    vec3_add_scaled(dir, normal, -vec3_dot(dir, normal));
    slide = vec3_normalise(dir);
    vec3_scale(dir, -1.0f);
    return (slide < SLIP_SPEED_MIN) ? 0.0f : slide;
}

static void collide_point(Body *body, const Hull *hull, f32 scale, f32 m[3][3], const f32 arm[3], const f32 normal[3],
                          f32 restitution)
{
    f32 vel[3], angular[3];
    f32 normalVelocity, impulse, slide, friction;

    point_velocity(body, arm, vel);
    normalVelocity = vec3_dot(vel, normal);
    if (normalVelocity >= 0.0f)
        return;

    body->impactSpeed = MAX(body->impactSpeed, -normalVelocity);
    impulse = (-normalVelocity * (1.0f + ((-normalVelocity > RESTITUTION_SPEED_MIN) ? restitution : 0.0f))) /
              inv_effective_mass(hull, scale, m, arm, normal, angular);
    vec3_add_scaled(body->vel, normal, impulse);
    vec3_add_scaled(body->angVel, angular, impulse);

    slide = slip_direction(body, arm, normal, vel);
    if (slide == 0.0f)
        return;
    friction = slide / inv_effective_mass(hull, scale, m, arm, vel, angular);
    friction = MIN(friction, FRICTION * impulse);
    vec3_add_scaled(body->vel, vel, friction);
    vec3_add_scaled(body->angVel, angular, friction);
}

static void bounce_thrown(Body *body, const f32 normal[3], f32 restitution, f32 skid, bool offCharacter)
{
    f32 approachSpeed = -vec3_dot(body->vel, normal);
    f32 speedBefore = vec3_length(body->vel);
    f32 along[3], roll[3];

    if (approachSpeed <= 0.0f)
        return;

    body->impactSpeed = MAX(body->impactSpeed, approachSpeed);
    memcpy(along, body->vel, sizeof(along));
    vec3_add_scaled(along, normal, approachSpeed);
    vec3_add_scaled(body->vel, normal, approachSpeed * (1.0f + restitution));
    vec3_add_scaled(body->vel, along, -skid);
    if (offCharacter)
        clamp_length(body->vel, speedBefore * THROWN_CHARACTER_BOUNCE_KEPT_MAX);
    else if (!body->bounced)
        clamp_length(body->vel, speedBefore * THROWN_FIRST_BOUNCE_KEPT_MAX);
    body->bounced = true;

    vec3_cross(normal, along, roll);
    vec3_scale(body->angVel, THROWN_BOUNCE_SPIN_KEPT);
    vec3_add_scaled(body->angVel, roll, THROWN_ROLL_PER_SPEED);
    clamp_length(body->angVel, THROWN_ROLL_ANG_SPEED_MAX);
}

static s32 plane_z(s16 sector, bool ceiling, s32 x, s32 y)
{
    return ceiling ? getCeilzOfSlope(sector, x, y) : getFlorzOfSlope(sector, x, y);
}

static void sector_plane(s16 sector, bool ceiling, f32 x, f32 y, f32 *height, f32 *slopeX, f32 *slopeY)
{
    s32 mapX = lroundf(x * XY_PER_UNIT);
    s32 mapY = lroundf(y * XY_PER_UNIT);
    s32 here = plane_z(sector, ceiling, mapX, mapY);
    s32 alongX, alongY;

    *height = here / HEIGHT_PER_UNIT;
    *slopeX = *slopeY = 0.0f;
    if (!(ceiling ? (gpSector[sector].ceilingstat & CEILINGSTAT_SLOPED)
                  : (gpSector[sector].floorstat & FLOORSTAT_SLOPED)))
        return;

    alongX = plane_z(sector, ceiling, mapX + SLOPE_SAMPLE_XY, mapY);
    alongY = plane_z(sector, ceiling, mapX, mapY + SLOPE_SAMPLE_XY);
    *slopeX = ((alongX - here) / HEIGHT_PER_UNIT) / (SLOPE_SAMPLE_XY / XY_PER_UNIT);
    *slopeY = ((alongY - here) / HEIGHT_PER_UNIT) / (SLOPE_SAMPLE_XY / XY_PER_UNIT);
}

static bool hit_character(s32 hit)
{
    s16 stat;

    if ((hit & CLIP_HIT_KIND) != CLIP_HIT_SPRITE)
        return false;
    stat = gpSprite[hit & CLIP_HIT_INDEX].statnum;
    return (stat == STAT_ENEMY) || (stat == STAT_ASLEEP) || (stat == STAT_PLAYER);
}

/* the floor under a body, which for a thrown weapon is whatever it comes down on. A character's top is made to slope
   away from its middle, so a bomb slides off and does not rest on a head. Returns true on a character */
static bool ground_plane(s16 sprite, const Body *body, f32 *height, f32 *slopeX, f32 *slopeY)
{
    s32 ceilz, ceilhit, florz, florhit;
    f32 distance;
    bool onCharacter;

    sector_plane(gpSprite[sprite].sectnum, false, body->pos[0], body->pos[1], height, slopeX, slopeY);
    if (!is_weapon(body))
        return false;

    getzRange(lroundf(body->pos[0] * XY_PER_UNIT), lroundf(body->pos[1] * XY_PER_UNIT),
              lroundf(body->pos[2] * HEIGHT_PER_UNIT) - GIBS_CLIP_Z_ABOVE_ORIGIN, gpSprite[sprite].sectnum, &ceilz,
              &ceilhit, &florz, &florhit, 1, CLIPMASK_BLOCKING);
    onCharacter = hit_character(florhit);
    if (((florhit & CLIP_HIT_KIND) != CLIP_HIT_SPRITE) || (onCharacter && ((body->pos[2] * HEIGHT_PER_UNIT) > florz)))
        return false;

    *height = florz / HEIGHT_PER_UNIT;
    *slopeX = *slopeY = 0.0f;
    if (!onCharacter)
        return false;

    *slopeX = body->pos[0] - (gpSprite[florhit & CLIP_HIT_INDEX].x / XY_PER_UNIT);
    *slopeY = body->pos[1] - (gpSprite[florhit & CLIP_HIT_INDEX].y / XY_PER_UNIT);
    distance = CLAMP_MIN(sqrtf((*slopeX * *slopeX) + (*slopeY * *slopeY)), 1.0f);
    *slopeX /= distance;
    *slopeY /= distance;
    return true;
}

static bool is_bleeding(s16 picnum)
{
    const GibType *type = gibs_find_type(picnum);

    return (type != NULL) && (type->flags & GIBS_FLESH);
}

/* stops every hull point that touches the floor or ceiling. The points are solved together over several passes,
   because a push at one changes the speed at the others */
static bool collide_plane(s16 sprite, Body *body, const Hull *hull, f32 scale, f32 m[3][3], f32 arms[HULL_POINTS][3],
                          bool ceiling)
{
    f32 height, slopeX, slopeY, length, normalVelocity, speed2;
    f32 deepest = 0.0f;
    f32 side = ceiling ? -1.0f : 1.0f;
    f32 normal[3], vel[3];
    Contact contacts[HULL_POINTS];
    s32 count = 0;
    s32 i, c, iteration, axis;
    bool offCharacter = false;
    bool hitsHard, offHead, leaving;

    if (ceiling)
        sector_plane(gpSprite[sprite].sectnum, true, body->pos[0], body->pos[1], &height, &slopeX, &slopeY);
    else
        offCharacter = ground_plane(sprite, body, &height, &slopeX, &slopeY);
    length = sqrtf((slopeX * slopeX) + (slopeY * slopeY) + 1.0f);
    normal[0] = side * slopeX / length;
    normal[1] = side * slopeY / length;
    normal[2] = -side / length;

    for (i = 0; i < hull->count; i++)
    {
        Contact *contact;
        f32 approachSpeed;
        f32 depth =
            side * ((body->pos[2] + arms[i][2]) - (height + (slopeX * arms[i][0]) + (slopeY * arms[i][1]))) / length;

        if (depth < -CONTACT_SLOP)
            continue;

        contact = &contacts[count++];
        contact->arm = i;
        point_velocity(body, arms[i], vel);
        approachSpeed = -vec3_dot(vel, normal);
        contact->reboundSpeed =
            (approachSpeed > RESTITUTION_SPEED_MIN) ? (approachSpeed * sMaterials[body->kind].floorRestitution) : 0.0f;
        body->impactSpeed = MAX(body->impactSpeed, approachSpeed);
        contact->invMass = inv_effective_mass(hull, scale, m, arms[i], normal, contact->angular);
        contact->impulse = 0.0f;
        contact->friction[0] = contact->friction[1] = contact->friction[2] = 0.0f;
        deepest = MAX(deepest, depth);
    }
    if (count == 0)
        return false;

    normalVelocity = vec3_dot(body->vel, normal);
    speed2 = vec3_dot(body->vel, body->vel);
    hitsHard = normalVelocity < -THROWN_BOUNCE_SPEED_MIN;
    offHead = offCharacter && (normalVelocity < 0.0f) && (speed2 > (THROWN_BOUNCE_SPEED_MIN * THROWN_BOUNCE_SPEED_MIN));
    leaving = (normalVelocity > 0.0f) && ((body->hullScale < 1.0f) || (body->impactSpeed > THROWN_BOUNCE_SPEED_MIN));
    if (is_weapon(body) && (hitsHard || offHead || leaving))
    {
        bounce_thrown(body, normal, sMaterials[body->kind].floorRestitution, THROWN_FLOOR_SKID, offCharacter);
        vec3_add_scaled(body->pos, normal, MAX(deepest - CONTACT_SLOP, 0.0f) * PENETRATION_CORRECTION);
        return normalVelocity < 0.0f;
    }

    for (iteration = 0; iteration < SOLVER_ITERATIONS; iteration++)
        for (c = 0; c < count; c++)
        {
            Contact *contact = &contacts[c];
            const f32 *arm = arms[contact->arm];
            f32 angular[3], friction[3];
            f32 impulse, total, slide, max;

            point_velocity(body, arm, vel);
            impulse = (contact->reboundSpeed - vec3_dot(vel, normal)) / contact->invMass;
            total = MAX(contact->impulse + impulse, 0.0f);
            impulse = total - contact->impulse;
            contact->impulse = total;
            vec3_add_scaled(body->vel, normal, impulse);
            vec3_add_scaled(body->angVel, contact->angular, impulse);

            slide = slip_direction(body, arm, normal, vel);
            if (slide == 0.0f)
                continue;
            impulse = slide / inv_effective_mass(hull, scale, m, arm, vel, angular);

            for (axis = 0; axis < 3; axis++)
                friction[axis] = contact->friction[axis] + (vel[axis] * impulse);
            max = FRICTION * contact->impulse;
            total = vec3_length(friction);
            if (total > max)
                vec3_scale(friction, max / total);
            vec3_sub(friction, contact->friction, vel);
            memcpy(contact->friction, friction, sizeof(friction));

            vec3_add_scaled(body->vel, vel, 1.0f);
            vec3_cross(arm, vel, friction);
            inv_inertia_mul(hull, scale, m, friction, angular);
            vec3_add_scaled(body->angVel, angular, 1.0f);
        }

    vec3_add_scaled(body->pos, normal, MAX(deepest - CONTACT_SLOP, 0.0f) * PENETRATION_CORRECTION);
    return true;
}

static void move_xy(s16 sprite, Body *body, const Hull *hull, f32 scale, f32 m[3][3], f32 arms[HULL_POINTS][3], f32 dt)
{
    SpriteType *spr = &gpSprite[sprite];
    f32 to[2] = { body->pos[0] + (body->vel[0] * dt), body->pos[1] + (body->vel[1] * dt) };
    s32 x = lroundf(body->pos[0] * XY_PER_UNIT);
    s32 y = lroundf(body->pos[1] * XY_PER_UNIT);
    s32 moveX = lroundf(to[0] * XY_PER_UNIT) - x;
    s32 moveY = lroundf(to[1] * XY_PER_UNIT) - y;
    s32 lowest = 0;
    s32 deepest = 0;
    s32 i, hit, z, radius;
    s16 sector = spr->sectnum;
    f32 normal[3];
    f32 length;

    if ((moveX == 0) && (moveY == 0))
    {
        body->pos[0] = to[0];
        body->pos[1] = to[1];
        return;
    }

    for (i = 0; i < hull->count; i++)
        lowest = MAX(lowest, lroundf(arms[i][2] * HEIGHT_PER_UNIT));
    radius = lroundf(((hull->half[0] + hull->half[1] + hull->half[2]) / 3.0f) * scale * XY_PER_UNIT);
    radius = CLAMP(radius, CLIP_RADIUS_MIN, CLIP_RADIUS_MAX);
    z = lroundf(body->pos[2] * HEIGHT_PER_UNIT) +
        ((is_weapon(body) && !body->bounced) ? 0 : (lowest - GIBS_CLIP_Z_ABOVE_ORIGIN));

    hit = clipMove(&x, &y, &z, &sector, moveX * (1 << CLIP_MOVE_SHIFT), moveY * (1 << CLIP_MOVE_SHIFT), radius,
                   GIBS_CLIP_HEADROOM, GIBS_CLIP_HEADROOM, sMaterials[body->kind].clipMask);
    sprite_enter_sector(sprite, sector);
    if (hit == 0)
    {
        body->pos[0] = to[0];
        body->pos[1] = to[1];
        return;
    }

    body->pos[0] = x / XY_PER_UNIT;
    body->pos[1] = y / XY_PER_UNIT;
    if ((hit & CLIP_HIT_KIND) == CLIP_HIT_WALL)
    {
        const WallType *wall = &gpWall[hit & CLIP_HIT_INDEX];
        f32 alongX = gpWall[wall->point2].x - wall->x;
        f32 alongY = gpWall[wall->point2].y - wall->y;

        length = sqrtf((alongX * alongX) + (alongY * alongY));
        if (length <= 0.0f)
            return;
        normal[0] = alongY / length;
        normal[1] = -alongX / length;
        normal[2] = 0.0f;
        if ((((x - wall->x) * normal[0]) + ((y - wall->y) * normal[1])) < 0.0f)
        {
            normal[0] = -normal[0];
            normal[1] = -normal[1];
        }

        if (is_weapon(body))
            bounce_thrown(body, normal, sMaterials[body->kind].wallRestitution, THROWN_WALL_SKID, false);
        else
        {
            for (i = 1; i < hull->count; i++)
                if (-vec3_dot(arms[i], normal) > -vec3_dot(arms[deepest], normal))
                    deepest = i;
            collide_point(body, hull, scale, m, arms[deepest], normal, sMaterials[body->kind].wallRestitution);
        }
        if (sMaterials[body->kind].breaksWalls)
            breakWall(hit & CLIP_HIT_INDEX);
        if (is_bleeding(spr->picnum))
            bloodstains_splat_wall(sprite, (s16)(hit & CLIP_HIT_INDEX));
        if (vec3_dot(body->vel, normal) < 0.0f)
            vec3_add_scaled(body->vel, normal, -vec3_dot(body->vel, normal));
    }
    else if (is_weapon(body))
    {
        normal[0] = body->pos[0] - to[0];
        normal[1] = body->pos[1] - to[1];
        normal[2] = 0.0f;
        length = vec3_length(normal);
        if (length <= 0.0f)
            return;
        normal[0] /= length;
        normal[1] /= length;
        bounce_thrown(body, normal, sMaterials[body->kind].wallRestitution, THROWN_WALL_SKID, hit_character(hit));
    }
    else
        body->vel[0] = body->vel[1] = 0.0f;
}

static void step_body(s16 sprite, Body *body, const Hull *hull, f32 scale, f32 dt)
{
    SpriteType *spr = &gpSprite[sprite];
    const Material *material = &sMaterials[body->kind];
    f32 m[3][3], q[4];
    f32 kept = 1.0f - (material->airDrag * dt);
    f32 angKept = 1.0f - (ANG_DRAG_PER_TICK * dt);
    f32 sinkKept;
    f32 arms[HULL_POINTS][3];
    bool touched;

    /* Enemy throws ignore air drag until the first bounce. */
    if (is_weapon(body) && !body->bounced && (gpSprite[spr->hitag].statnum != STAT_PLAYER))
        kept = 1.0f;
    sinkKept = kept;
    if (is_weapon(body) && spriteIsInWater(sprite))
    {
        kept = powf(WATER_THROW_KEPT_PER_TICK, dt);
        angKept = sinkKept = powf(WATER_KEPT_PER_TICK, dt);
    }

    body->vel[2] += material->gravity * dt;
    body->vel[0] *= kept;
    body->vel[1] *= kept;
    body->vel[2] *= sinkKept;
    vec3_scale(body->angVel, angKept);
    clamp_length(body->vel, material->maxSpeed);
    clamp_length(body->angVel, ANG_SPEED_MAX);

    if (is_weapon(body))
        scale *= body->hullScale;
    quat_to_mat3(body->rot, m);
    hull_arms(hull, scale, m, arms);
    move_xy(sprite, body, hull, scale, m, arms, dt);
    body->pos[2] += body->vel[2] * dt;
    if (spr->sectnum < 0)
        return;

    touched = collide_plane(sprite, body, hull, scale, m, arms, false);
    if (!(gpSector[spr->sectnum].ceilingstat & CEILINGSTAT_SKY) &&
        collide_plane(sprite, body, hull, scale, m, arms, true) && is_bleeding(spr->picnum))
        bloodstains_splat_ceiling(sprite);
    if (touched)
    {
        body->touching = body->bounced = true;
        vec3_scale(body->angVel, 1.0f - (material->contactAngDrag * dt));
    }

    memcpy(q, body->rot, sizeof(q));
    body->rot[0] += 0.5f * dt * (-(body->angVel[0] * q[1]) - (body->angVel[1] * q[2]) - (body->angVel[2] * q[3]));
    body->rot[1] += 0.5f * dt * ((body->angVel[0] * q[0]) + (body->angVel[1] * q[3]) - (body->angVel[2] * q[2]));
    body->rot[2] += 0.5f * dt * ((body->angVel[1] * q[0]) + (body->angVel[2] * q[1]) - (body->angVel[0] * q[3]));
    body->rot[3] += 0.5f * dt * ((body->angVel[2] * q[0]) + (body->angVel[0] * q[2]) - (body->angVel[1] * q[1]));
    quat_normalise(body->rot);
}

static void pose_sprite(s16 sprite, const f32 pos[3], const f32 rot[4], const Hull *hull, f32 scale)
{
    SpriteType *spr = &gpSprite[sprite];
    f32 m[3][3];
    f32 middle[3] = { hull->middle[0] * scale, hull->middle[1] * scale, hull->middle[2] * scale };
    f32 offset[3];

    quat_to_mat3(rot, m);
    mat3_mul_vec(m, middle, offset);

    spr->x = lroundf((pos[0] - offset[0]) * XY_PER_UNIT);
    spr->y = lroundf((pos[1] - offset[1]) * XY_PER_UNIT);
    spr->z = lroundf((pos[2] - offset[2]) * HEIGHT_PER_UNIT);
    pose_set_sprite_rotation(sprite, (f32[3]){ m[0][0], m[1][0], m[2][0] }, (f32[3]){ m[0][1], m[1][1], m[2][1] },
                             (f32[3]){ m[0][2], m[1][2], m[2][2] });
}

static bool classify(s16 sprite, s32 *kind)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Actor *actor = sprite_actor(sprite);

    if (!configGibbing || !configPersistentGibs || !(spr->cstat & CSTAT_MODEL) || (spr->cstat & CSTAT_INVISIBLE) ||
        (spr->xrepeat == 0) || (spr->sectnum < 0) || (SECTOR_LOTAG(&gpSector[spr->sectnum]) == SECTOR_WATER))
        return false;

    if (spr->statnum == STAT_GIBS)
    {
        *kind = KIND_GIB;
        return (spr->picnum != GIB_SPECIAL) && (spr->picnum != GIB_FIRE) && (actor != NULL) &&
               (ACTOR_SCRIPT_VAR4(actor) == 0);
    }
    if (spr->statnum == STAT_EFFECT)
    {
        *kind = (SPRITE_OWNER(spr) == EFFECT_CHIP) ? KIND_CHIP : KIND_WRECKAGE;
        return (SPRITE_OWNER(spr) == EFFECT_CHIP) || (SPRITE_OWNER(spr) == EFFECT_WRECKAGE);
    }
    return false;
}

static bool start_body(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];
    Body *body = &sBodies[sprite];
    const Actor *actor = sprite_actor(sprite);
    f32 rows[4][4], m[3][3], angSpeed, spin2;
    f32 scale = sprite_scale(spr);
    f32 speedXY = SPRITE_XVEL(spr) / sMaterials[body->kind].speedPerXy;
    f32 middle[3], offset[3], axis[3];
    s32 hull, i, j;

    hull = find_hull(sprite);
    if (hull < 0)
        return false;

    body->started = true;
    body->hull = (s16)hull;
    body->key = sHulls[hull].key;

    pose_get_sprite_matrix(sprite, 1.0f, rows);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            m[i][j] = rows[j][i];
    mat3_to_quat(m, body->rot);
    for (i = 0; i < 3; i++)
        middle[i] = sHulls[hull].middle[i] * scale;
    mat3_mul_vec(m, middle, offset);
    body->pos[0] = (spr->x / XY_PER_UNIT) + offset[0];
    body->pos[1] = (spr->y / XY_PER_UNIT) + offset[1];
    body->pos[2] = (spr->z / HEIGHT_PER_UNIT) + offset[2];

    body->vel[0] = ((speedXY * table_cos(spr->ang)) / SINE_ONE) / XY_PER_UNIT;
    body->vel[1] = ((speedXY * table_sin(spr->ang)) / SINE_ONE) / XY_PER_UNIT;
    body->vel[2] = SPRITE_ZVEL(spr) / HEIGHT_PER_UNIT;

    if ((body->kind == KIND_GIB) && (actor != NULL))
    {
        spin2 = (f32)((GIB_PITCH_SPIN(actor) * GIB_PITCH_SPIN(actor)) + (GIB_ROLL_SPIN(actor) * GIB_ROLL_SPIN(actor)));
        angSpeed = sqrtf(spin2 / 2.0f) * RADIANS_PER_ANGLE;
    }
    else if (is_weapon(body))
        angSpeed = THROWN_ANG_SPEED;
    else if (body->kind == KIND_WRECKAGE)
        angSpeed = klabs((s8)WRECKAGE_SPIN(spr)) * RADIANS_PER_ANGLE;
    else
        angSpeed = CHIP_ANG_SPEED_MIN + (port_random_byte() * (CHIP_ANG_SPEED_SPAN / PORT_RANDOM_BYTE_MAX));
    for (i = 0; i < 3; i++)
        axis[i] = port_random_byte() - (PORT_RANDOM_BYTE_MAX / 2.0f);
    if (is_weapon(body))
    {
        axis[0] = (axis[0] * THROWN_SPIN_AXIS_JITTER) + (table_sin(spr->ang) / (f32)SINE_ONE);
        axis[1] = (axis[1] * THROWN_SPIN_AXIS_JITTER) - (table_cos(spr->ang) / (f32)SINE_ONE);
        axis[2] *= THROWN_SPIN_AXIS_JITTER;
    }
    vec3_add_scaled(body->angVel, axis, angSpeed / vec3_length(axis));

    keep_previous(body);
    SPRITE_XVEL(spr) = 0;
    SPRITE_ZVEL(spr) = 0;
    return true;
}

static void return_velocity(s16 sprite, const Body *body)
{
    SpriteType *spr = &gpSprite[sprite];
    s16 heading = (s16)(spr->ang + SPRITE_EXT_YAW(&gSpriteExt[sprite]));
    f32 speedXY = sqrtf((body->vel[0] * body->vel[0]) + (body->vel[1] * body->vel[1])) * XY_PER_UNIT *
                  sMaterials[body->kind].speedPerXy;

    SPRITE_XVEL(spr) = clamp_s16(lroundf(speedXY));
    SPRITE_ZVEL(spr) = clamp_s16(lroundf(body->vel[2] * HEIGHT_PER_UNIT));
    if (SPRITE_XVEL(spr) > 0)
    {
        spr->ang = getAngle(lroundf(body->vel[0] * HEADING_SCALE), lroundf(body->vel[1] * HEADING_SCALE)) & ANGLE_MASK;
        SPRITE_EXT_YAW(&gSpriteExt[sprite]) = (s16)(heading - spr->ang);
    }
}

static void advance(s16 sprite, Body *body, const Hull *hull, s32 substeps)
{
    f32 scale = sprite_scale(&gpSprite[sprite]);
    s32 i;

    keep_previous(body);
    body->touching = false;
    body->impactSpeed = 0.0f;
    for (i = 0; (i < substeps) && (gpSprite[sprite].sectnum >= 0); i++)
        step_body(sprite, body, hull, scale, 1.0f / substeps);
    pose_sprite(sprite, body->pos, body->rot, hull, scale);

    if (body->touching && (vec3_dot(body->vel, body->vel) < (REST_SPEED * REST_SPEED)) &&
        (vec3_dot(body->angVel, body->angVel) < (REST_ANG_SPEED * REST_ANG_SPEED)))
        body->restTicks++;
    else
        body->restTicks = 0;
}

static void simulate(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];
    Body *body = &sBodies[sprite];
    const Actor *actor;
    const Hull *hull;
    f32 floor, slopeX, slopeY;

    if ((spr->sectnum < 0) || (spr->xrepeat == 0) || (!body->started && !start_body(sprite)) ||
        ((hull = body_hull(sprite, body)) == NULL))
    {
        gibs_land_body(sprite);
        return;
    }
    advance(sprite, body, hull, SUBSTEPS);

    if (spr->sectnum < 0)
    {
        gibs_land_body(sprite);
        return;
    }
    if (SECTOR_LOTAG(&gpSector[spr->sectnum]) == SECTOR_WATER)
    {
        if (body->kind == KIND_GIB)
        {
            return_velocity(sprite, body);
            changeSpriteStat(sprite, STAT_GIBS);
        }
        else
            gibs_land_body(sprite);
        return;
    }

    actor = sprite_actor(sprite);
    if ((spr->picnum >= ENFORCER_PARTS_FIRST) && (spr->picnum <= BODY_PARTS_LAST) && (actor != NULL) &&
        !(actor->flag & ACTOR_NO_TRAIL))
    {
        sector_plane(spr->sectnum, false, body->pos[0], body->pos[1], &floor, &slopeX, &slopeY);
        if ((floor - body->pos[2]) > TRAIL_HEIGHT_MIN)
            spawnEffect(spr->x, spr->y, spr->z, spr->sectnum, EFFECT_TRAIL, bloodstains_get_gib_colour(spr->picnum));
    }

    if ((body->restTicks >= REST_TICKS) || (++body->age > FLIGHT_TICKS_MAX))
        gibs_land_body(sprite);
}

static bool is_thrown(s16 sprite)
{
    return (gpSprite[sprite].statnum == STAT_THROWN) && (sBodies[sprite].weapon != 0) &&
           (gpSprite[sprite].lotag == sBodies[sprite].weapon);
}

static f32 ground_penetration(s16 sprite, const Body *body, const Hull *hull)
{
    f32 m[3][3], height, slopeX, slopeY;
    f32 deepest = 0.0f;
    f32 arms[HULL_POINTS][3];
    s32 i;

    quat_to_mat3(body->rot, m);
    hull_arms(hull, sprite_scale(&gpSprite[sprite]), m, arms);
    ground_plane(sprite, body, &height, &slopeX, &slopeY);
    for (i = 0; i < hull->count; i++)
    {
        f32 depth = (body->pos[2] + arms[i][2]) - (height + (slopeX * arms[i][0]) + (slopeY * arms[i][1]));

        deepest = (i == 0) ? depth : MAX(deepest, depth);
    }
    return deepest;
}

static void topple(Body *body, const Hull *hull)
{
    f32 m[3][3], length;
    s32 longest = (hull->half[1] > hull->half[0]) ? 1 : 0;
    f32 lean[3] = { 0.0f, 0.0f, 0.0f };

    if (hull->half[2] > hull->half[longest])
        longest = 2;
    quat_to_mat3(body->rot, m);
    if (!sMaterials[body->kind].topples || (fabsf(m[2][longest]) < THROWN_UPRIGHT_COS))
        return;

    lean[0] = -m[1][longest];
    lean[1] = m[0][longest];
    length = vec3_length(lean);
    if (length < THROWN_TOPPLE_LEAN_MIN)
        lean[0] = length = 1.0f;
    vec3_add_scaled(body->angVel, lean,
                    ((m[2][longest] < 0.0f) ? -THROWN_TOPPLE_ANG_ACCEL : THROWN_TOPPLE_ANG_ACCEL) / length);
}

static void advance_thrown(s16 sprite, Body *body, const Hull *hull)
{
    SpriteType *spr = &gpSprite[sprite];
    SpriteType *thrower = &gpSprite[spr->hitag];
    u16 cstat = spr->cstat;
    u16 throwerCstat = thrower->cstat;

    spr->cstat &= ~CSTAT_SOLID;
    thrower->cstat &= ~CSTAT_SOLID;
    advance(sprite, body, hull, THROWN_SUBSTEPS);
    thrower->cstat = throwerCstat;
    spr->cstat = cstat;
}

static bool lands_on_water(s16 sprite, const Body *body)
{
    f32 floor, slopeX, slopeY;

    if (SECTOR_LOTAG(&gpSector[gpSprite[sprite].sectnum]) != SECTOR_WATER_SURFACE)
        return false;
    ground_plane(sprite, body, &floor, &slopeX, &slopeY);
    return (body->pos[2] + body->vel[2]) >= floor;
}

static void pose_bodies(s16 stat, f32 t)
{
    s16 sprite;

    for (sprite = gHeadSpriteStat[stat]; sprite >= 0; sprite = gNextSpriteStat[sprite])
    {
        const Body *body = &sBodies[sprite];
        const Hull *hull;
        f32 rot[4], sign;
        f32 pos[3];
        s32 i;

        if (!body->started || ((stat == STAT_THROWN) && !is_thrown(sprite)) || !hull_valid(body))
            continue;
        hull = &sHulls[body->hull];
        if (t >= 1.0f)
        {
            pose_sprite(sprite, body->pos, body->rot, hull, sprite_scale(&gpSprite[sprite]));
            continue;
        }

        sign = (quat_dot(body->prevRot, body->rot) < 0.0f) ? -1.0f : 1.0f;
        for (i = 0; i < 4; i++)
            rot[i] = lerp(body->prevRot[i], sign * body->rot[i], t);
        if (!quat_normalise(rot))
            continue;
        for (i = 0; i < 3; i++)
            pos[i] = lerp(body->prevPos[i], body->pos[i], t);
        pose_sprite(sprite, pos, rot, hull, sprite_scale(&gpSprite[sprite]));
    }
}

void rigidbody_tick(void)
{
    s16 sprite, next;

    for (sprite = gHeadSpriteStat[STAT_FLYING_GIB]; sprite >= 0; sprite = next)
    {
        next = gNextSpriteStat[sprite];
        simulate(sprite);
    }
}

/* the game calls this while it is still setting the sprite up, so its speed and spin are read on its first tick */
void rigidbody_take(s16 sprite)
{
    Body *body = &sBodies[sprite];
    s32 kind;

    if (!classify(sprite, &kind))
        return;

    memset(body, 0, sizeof(*body));
    body->kind = (u8)kind;
    gibs_uncount_effect(sprite);
    changeSpriteStat(sprite, STAT_FLYING_GIB);
}

void rigidbody_throw(s16 sprite, f32 asideX, f32 asideY)
{
    Body *body = &sBodies[sprite];
    s16 weapon = gpSprite[sprite].lotag;

    memset(body, 0, sizeof(*body));
    body->weapon = weapon;
    body->kind = (weapon == WEAPON_PIPEBOMB) ? KIND_PIPEBOMB : (weapon == WEAPON_DYNAMITE) ? KIND_DYNAMITE : KIND_BOMB;
    body->hullScale = THROWN_START_SCALE;
    body->driftTicks = THROWN_DRIFT_TICKS;
    body->drift[0] = asideX / (XY_PER_UNIT * THROWN_DRIFT_TICKS);
    body->drift[1] = asideY / (XY_PER_UNIT * THROWN_DRIFT_TICKS);
}

void rigidbody_drop_thrown(s16 sprite)
{
    sBodies[sprite].weapon = 0;
}

/* The landing delay and a closing ceiling still matter while the body sleeps. */
static void check_landing(SpriteType *spr, Body *body)
{
    s32 ceilz, florz;

    if ((body->touching || (body->ticksSinceLanding > 0)) && (body->ticksSinceLanding <= THROWN_ROLL_TICKS_MAX))
        body->ticksSinceLanding++;
    if ((body->ticksSinceLanding > THROWN_ROLL_TICKS_MAX) && body->touching)
        body->restTicks = REST_TICKS;
    if ((body->kind == KIND_PIPEBOMB) && (body->ticksSinceLanding > PIPEBOMB_PICKUP_DELAY_TICKS) &&
        (SPRITE_EXTRA(spr) == 0))
        SPRITE_EXTRA(spr) = PIPEBOMB_LANDED;
    getzsOfSlope(spr->sectnum, spr->x, spr->y, &ceilz, &florz);
    if ((florz - ceilz) < THROWN_CRUSH_HEIGHT)
        SPRITE_EXTRA(spr) = (body->kind == KIND_PIPEBOMB) ? PIPEBOMB_BLOWS : 0;
}

bool rigidbody_move_thrown(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];
    Body *body = &sBodies[sprite];
    const Hull *hull;
    f32 kept;

    if (!is_thrown(sprite))
        return false;
    if (!body->started)
    {
        if ((spr->sectnum < 0) || !start_body(sprite))
        {
            body->weapon = 0;
            return false;
        }
        /* the game moves a thrown sprite before it adds gravity, and the substeps add gravity first. That would put the
           body lower by this much every tick of its flight, so it is taken off the starting speed */
        body->vel[2] -= THROWN_GRAVITY * (THROWN_SUBSTEPS + 1) / (2.0f * THROWN_SUBSTEPS);
    }
    hull = body_hull(sprite, body);
    if ((hull == NULL) || lands_on_water(sprite, body))
    {
        return_velocity(sprite, body);
        body->weapon = 0;
        return false;
    }

    if (body->restTicks >= REST_TICKS)
    {
        if (fabsf(ground_penetration(sprite, body, hull)) < THROWN_WAKE_DISTANCE)
        {
            keep_previous(body);
            check_landing(spr, body);
            return true;
        }
        body->restTicks = body->ticksSinceLanding = 0;
    }
    if (body->driftTicks > 0)
        vec3_add_scaled(body->vel, body->drift, 1.0f);
    advance_thrown(sprite, body, hull);
    if ((body->driftTicks > 0) && !body->bounced)
        vec3_add_scaled(body->vel, body->drift, THROWN_DRAG_PER_TICK - 1.0f);
    body->driftTicks = body->bounced ? 0 : CLAMP_MIN(body->driftTicks - 1, 0);
    if (body->bounced)
        body->hullScale = MIN(body->hullScale + THROWN_SCALE_PER_TICK, 1.0f);

    if (body->touching)
    {
        topple(body, hull);
        kept = 1.0f - sMaterials[body->kind].rollingDrag;
        body->vel[0] *= kept;
        body->vel[1] *= kept;
    }

    body->soundCooldown = CLAMP_MIN(body->soundCooldown - 1, 0);
    if ((body->impactSpeed > THROWN_BOUNCE_SPEED_MIN) && (body->soundCooldown == 0))
    {
        playSfxAtSprite(sMaterials[body->kind].bounceSound, sprite);
        body->soundCooldown = THROWN_SOUND_COOLDOWN_TICKS;
    }
    check_landing(spr, body);
    return true;
}

bool rigidbody_is_in_flight(s16 sprite)
{
    return (gpSprite[sprite].statnum == STAT_FLYING_GIB) && (!sBodies[sprite].started || !sBodies[sprite].touching);
}

s32 rigidbody_get_width(s16 sprite)
{
    s32 hull = find_hull(sprite);
    const f32 *half;

    if (hull < 0)
        return 0;
    half = sHulls[hull].half;
    return lroundf(2.0f * MAX(half[0], MAX(half[1], half[2])) * sprite_scale(&gpSprite[sprite]) * XY_PER_UNIT);
}

void rigidbody_blend(f32 blend)
{
    pose_bodies(STAT_FLYING_GIB, blend);
    pose_bodies(STAT_THROWN, blend);
}
