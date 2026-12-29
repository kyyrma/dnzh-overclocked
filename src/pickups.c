#include <limits.h>
#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/graphics.h"
#include "code0/pragmas.h"
#include "code0/37090.h"
#include "code0/code0.h"
#include "code0/16FF0.h"
#include "code0/data/modelinfo.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "model_cmd.h"
#include "player_state.h"
#include "pose.h"
#include "propmodel.h"
#include "surface.h"
#include "vec3.h"
#include "weapon.h"
#include "pickups.h"

#define HEADINGS         16
#define HEADING_STEP     (ANGLE_FULL_TURN / HEADINGS)
#define PROP_SINK_Z      256 /* how far a pickup can be sunk into the prop it stands on */
#define RAY_HEIGHT_SHARE 0.3f
#define RAY_HEIGHT_MIN   2.0f
#define NEIGHBOUR_XY     1024
#define OVERLAP_WEIGHT   4
#define REST_EPSILON     0.0001f
#define REST_SAMPLES     5

typedef struct {
    s32 x, y, z;
    s16 picnum;
    u8 xrepeat;
    bool valid;
    f32 axes[3][3];
    f32 offset[3];
    f32 middle[2];
    f32 halfEdge[3][2]; /* vectors from box centre to face centres, projected onto map XY */
} Rest;

static Rest sRests[MAXSPRITES];
static const s16 sStats[] = { STAT_PICKUP, STAT_KEY };

/* Besides weapons, tip over upright ammo, armor tiles, keys and key cards. */
static const s16 sOnItsSide[] = {
    1822, 1823, 1832, 1836, 1844, 1898, 1900, 1902, 1908, 1957, 1958, 1959, 2189, 2464, 2465, 2466,
};

static bool is_pickup(const SpriteType *spr)
{
    return (spr->statnum == STAT_PICKUP) || (spr->statnum == STAT_KEY);
}

static bool is_settled(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Rest *rest = &sRests[sprite];

    return (rest->picnum == spr->picnum) && (rest->xrepeat == spr->xrepeat) && (rest->x == spr->x) &&
           (rest->y == spr->y) && (rest->z == spr->z);
}

static bool lies_on_its_side(s16 picnum)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sOnItsSide); i++)
        if (sOnItsSide[i] == picnum)
            return true;
    return weapon_from_pickup(picnum) >= 0;
}

static bool is_falling(const SpriteType *spr)
{
    return (spr->statnum == STAT_PICKUP) && (SPRITE_XVEL(spr) != PICKUP_LANDED);
}

static u32 place_hash(s16 sprite)
{
    u32 hash = ((u32)sprite * 73856093u) ^ ((u32)gpSprite[sprite].picnum * 19349663u);

    hash ^= hash >> 16;
    hash *= 0x7FEB352Du;
    hash ^= hash >> 15;
    hash *= 0x846CA68Bu;
    return hash ^ (hash >> 16);
}

/* where a vertical line through x, y crosses the triangle, in world units with z down */
static bool crosses_triangle(const f32 corners[3][3], f32 x, f32 y, f32 *z)
{
    f32 along[2] = { corners[1][0] - corners[0][0], corners[1][1] - corners[0][1] };
    f32 across[2] = { corners[2][0] - corners[0][0], corners[2][1] - corners[0][1] };
    f32 to[2] = { x - corners[0][0], y - corners[0][1] };
    f32 area = (along[0] * across[1]) - (across[0] * along[1]);
    f32 w1, w2;

    if (fabsf(area) < REST_EPSILON)
        return false;
    w1 = ((to[0] * across[1]) - (across[0] * to[1])) / area;
    w2 = ((along[0] * to[1]) - (to[0] * along[1])) / area;
    if ((w1 < 0.0f) || (w2 < 0.0f) || ((w1 + w2) > 1.0f))
        return false;
    *z = corners[0][2] + (w1 * (corners[1][2] - corners[0][2])) + (w2 * (corners[2][2] - corners[0][2]));
    return true;
}

/* Use the original model for support even when a replacement is drawn. */
static void model_under(s16 prop, const f32 samples[REST_SAMPLES][2], f32 base, f32 allowance, s32 floorZ, f32 *best)
{
    ModelInfo *model = prop_model(gpSprite[prop].picnum);
    const ModelVertex *points;
    const u8 *cmd;
    f32 matrix[4][4];
    s32 slots[MODEL_SLOTS] = { 0 };
    s32 pointCount, length, i, j;

    if ((model == NULL) || (model->vertex_info == NULL))
        return;
    loadModel(model);
    points = (const ModelVertex *)model->vertex_info->ramaddr;
    pointCount = model->vertex_size / (s32)sizeof(ModelVertex);
    pose_get_sprite_matrix(prop, sprite_scale(&gpSprite[prop]), matrix);

    for (cmd = model->ramaddr + model->cmd_off; *cmd != CMD_END; cmd += length)
    {
        s32 indices[3];
        f32 corners[3][3], z;

        length = model_cmd_length(cmd);
        if (length == 0)
            return;
        if ((cmd[0] == CMD_VERTICES_8) || (cmd[0] == CMD_VERTICES_16))
            model_cmd_load_points(cmd, slots);
        if ((cmd[0] != CMD_TRIANGLE) || !model_cmd_triangle(cmd, slots, pointCount, indices))
            continue;
        for (i = 0; i < 3; i++)
        {
            const ModelVertex *point = &points[indices[i]];
            f32 drawn[3];

            grMtxXFMF(matrix, point->x, point->y, point->z, &drawn[0], &drawn[1], &drawn[2]);
            corners[i][0] = drawn[0] * XY_PER_UNIT;
            corners[i][1] = drawn[1] * XY_PER_UNIT;
            corners[i][2] = drawn[2] * HEIGHT_PER_UNIT;
        }
        for (j = 0; j < REST_SAMPLES; j++)
            if (crosses_triangle(corners, samples[j][0], samples[j][1], &z) && (z >= (base - allowance)) &&
                (z < floorZ) && (fabsf(z - base) < fabsf(*best - base)))
                *best = z;
    }
}

/* Hitscan can pass through shelves and tables. Test the model triangles under the pickup. */
static bool on_a_model(s16 sprite, const f32 low[3], const f32 high[3], f32 base, s32 floorZ, s32 *z)
{
    const SpriteType *spr = &gpSprite[sprite];
    f32 scale = sprite_scale(spr);
    f32 reach = MAX(MAX(fabsf(low[0]), fabsf(high[0])), MAX(fabsf(low[1]), fabsf(high[1]))) * scale * XY_PER_UNIT / 2.0f;
    f32 samples[REST_SAMPLES][2] = {
        { spr->x, spr->y },         { spr->x - reach, spr->y }, { spr->x + reach, spr->y },
        { spr->x, spr->y - reach }, { spr->x, spr->y + reach },
    };
    f32 allowance = (high[2] - low[2]) * scale * HEIGHT_PER_UNIT / 2.0f;
    f32 best = (f32)INT_MAX;
    s16 other;

    for (other = 0; other < MAXSPRITES; other++)
    {
        const SpriteType *prop = &gpSprite[other];
        f32 propLow[3], propHigh[3], propScale, reachX, reachY, dx, dy;

        if ((other == sprite) || sprite_is_free(prop) || !(prop->cstat & CSTAT_MODEL) ||
            (prop->cstat & CSTAT_INVISIBLE) || is_pickup(prop) || !propmodel_get_bounds(prop->picnum, propLow, propHigh))
            continue;
        propScale = sprite_scale(prop);
        reachX = (MAX(fabsf(propLow[0]), fabsf(propHigh[0])) * propScale * XY_PER_UNIT) + reach;
        reachY = (MAX(fabsf(propLow[1]), fabsf(propHigh[1])) * propScale * XY_PER_UNIT) + reach;
        dx = (f32)(prop->x - spr->x);
        dy = (f32)(prop->y - spr->y);
        if (((dx * dx) + (dy * dy)) <= ((reachX * reachX) + (reachY * reachY)))
            model_under(other, samples, base, allowance, floorZ, &best);
    }
    if (best >= (f32)floorZ)
        return false;
    *z = lroundf(best);
    return true;
}

static bool on_a_prop(const SpriteType *spr)
{
    s32 hitX, hitY, hitZ;
    s16 hitSector, hitWall, hitSprite;

    hitScan(spr->x, spr->y, spr->z - PROP_SINK_Z, spr->sectnum, 0, 0, SINE_ONE, &hitSector, &hitWall, &hitSprite,
            &hitX, &hitY, &hitZ, CLIPMASK_HITSCAN);
    return hitSprite >= 0;
}

/* Return the resting height in world units and the normal in drawn coordinates, with Z down.
   For a pickup placed in the air, measure its base standing upright. Rest it on a model under that base.
   Otherwise keep its height if a hitscan finds a prop or the pickup is high above the floor. */
static s32 rest_surface(s16 sprite, const f32 low[3], const f32 high[3], f32 up[3])
{
    const SpriteType *spr = &gpSprite[sprite];
    s32 base = spr->z - lroundf(low[2] * sprite_scale(spr) * HEIGHT_PER_UNIT);
    s32 floorZ, z;

    if (!is_falling(spr))
    {
        surface_get_plane(spr->sectnum, spr->x, spr->y, false, &floorZ, up);
        if (spr->z >= floorZ)
            return floorZ;
        if (on_a_model(sprite, low, high, base, floorZ, &z))
            base = z;
        else if (((floorZ - spr->z) <= PLAYER_FLOOR_GAP) && !on_a_prop(spr))
            return floorZ;
    }
    up[0] = up[1] = 0.0f;
    up[2] = -1.0f;
    return is_falling(spr) ? spr->z : base;
}

/* Rest on the broadest side. Only weapons can land face down. */
static void lay_down(f32 axes[3][3], const f32 low[3], const f32 high[3], bool faceUp, u32 hash)
{
    s32 thinAxis = ((high[1] - low[1]) < (high[0] - low[0])) ? 1 : 0;
    f32 sign = (!faceUp && (hash & 0x10000)) ? 1.0f : -1.0f;
    f32 upright[3];
    s32 i;

    if (MIN(high[0] - low[0], high[1] - low[1]) >= (high[2] - low[2]))
        return;
    for (i = 0; i < 3; i++)
    {
        upright[i] = axes[2][i];
        axes[2][i] = -sign * axes[thinAxis][i];
        axes[thinAxis][i] = sign * upright[i];
    }
}

static void corner_offset(const Rest *rest, const f32 corner[3], f32 out[3])
{
    s32 i;

    for (i = 0; i < 3; i++)
        out[i] = (corner[0] * rest->axes[0][i]) + (corner[1] * rest->axes[1][i]) + (corner[2] * rest->axes[2][i]);
}

static f32 place(s16 sprite, s16 heading, bool onItsSide, const f32 low[3], const f32 high[3], const f32 up[3],
                 s32 surface, Rest *rest)
{
    const SpriteType *spr = &gpSprite[sprite];
    f32 upright[4][4], corner[3], offset[3], middle[3];
    f32 lowest = 0.0f, highest = 0.0f, height;
    s32 i, j;

    pose_get_upright_matrix(sprite, heading, sprite_scale(spr), upright);
    for (i = 0; i < 3; i++)
        memcpy(rest->axes[i], upright[i], sizeof(rest->axes[i]));
    if (onItsSide)
        lay_down(rest->axes, low, high, weapon_from_pickup(spr->picnum) < 0, place_hash(sprite));
    for (i = 0; i < 3; i++)
        surface_tilt(rest->axes[i], up);

    for (i = 0; i < BOX_CORNERS; i++)
    {
        vec3_box_corner(low, high, i, corner);
        corner_offset(rest, corner, offset);
        height = vec3_dot(offset, up);
        lowest = ((i == 0) || (height < lowest)) ? height : lowest;
        highest = ((i == 0) || (height > highest)) ? height : highest;
    }
    for (i = 0; i < 3; i++)
        rest->offset[i] = -up[i] * lowest;
    rest->offset[2] += (f32)(surface - spr->z) / HEIGHT_PER_UNIT;

    for (i = 0; i < 3; i++)
        middle[i] = (low[i] + high[i]) / 2.0f;
    corner_offset(rest, middle, offset);
    rest->middle[0] = spr->x + ((offset[0] + rest->offset[0]) * XY_PER_UNIT);
    rest->middle[1] = spr->y + ((offset[1] + rest->offset[1]) * XY_PER_UNIT);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 2; j++)
            rest->halfEdge[i][j] = rest->axes[i][j] * ((high[i] - low[i]) / 2.0f) * XY_PER_UNIT;
    return highest - lowest;
}

static bool separated(const Rest *a, const Rest *b, const f32 edge[2])
{
    f32 axis[2] = { -edge[1], edge[0] };
    f32 reach = 0.0f;
    s32 i;

    if ((fabsf(axis[0]) + fabsf(axis[1])) < REST_EPSILON)
        return false;
    for (i = 0; i < 3; i++)
        reach += fabsf((a->halfEdge[i][0] * axis[0]) + (a->halfEdge[i][1] * axis[1])) +
                 fabsf((b->halfEdge[i][0] * axis[0]) + (b->halfEdge[i][1] * axis[1]));
    return fabsf(((b->middle[0] - a->middle[0]) * axis[0]) + ((b->middle[1] - a->middle[1]) * axis[1])) >= reach;
}

static bool overlaps(const Rest *a, const Rest *b)
{
    s32 i;

    for (i = 0; i < 3; i++)
        if (separated(a, b, a->halfEdge[i]) || separated(a, b, b->halfEdge[i]))
            return false;
    return true;
}

static s32 crowding(s16 sprite, const Rest *rest)
{
    s32 count = 0;
    s32 stat;
    s16 other;

    for (stat = 0; stat < ARRAY_COUNT(sStats); stat++)
        for (other = gHeadSpriteStat[sStats[stat]]; other >= 0; other = gNextSpriteStat[other])
            if ((other != sprite) && sRests[other].valid &&
                (klabs(gpSprite[other].x - gpSprite[sprite].x) < NEIGHBOUR_XY) &&
                (klabs(gpSprite[other].y - gpSprite[sprite].y) < NEIGHBOUR_XY) && overlaps(rest, &sRests[other]))
                count += OVERLAP_WEIGHT;
    return count;
}

static s32 clipped_corners(s16 sprite, const Rest *rest, s32 surface, f32 height)
{
    const SpriteType *spr = &gpSprite[sprite];
    s32 z = surface - lroundf(MAX(height * RAY_HEIGHT_SHARE, RAY_HEIGHT_MIN) * HEIGHT_PER_UNIT);
    s32 x = lroundf(rest->middle[0]);
    s32 y = lroundf(rest->middle[1]);
    s32 blocked = 0;
    s32 corner, i, hitX, hitY, hitZ;
    s16 sector = spr->sectnum;
    s16 hitSector, hitWall, hitSprite;

    updateSector(x, y, &sector);
    if (sector < 0)
        return BOX_CORNERS;

    for (corner = 0; corner < BOX_CORNERS; corner++)
    {
        f32 to[2] = { 0.0f, 0.0f };
        f32 length;

        for (i = 0; i < 3; i++)
        {
            f32 side = (corner & (1 << i)) ? 1.0f : -1.0f;

            to[0] += side * rest->halfEdge[i][0];
            to[1] += side * rest->halfEdge[i][1];
        }
        length = sqrtf((to[0] * to[0]) + (to[1] * to[1]));
        if (length < 1.0f)
            continue;
        hitScan(x, y, z, sector, lroundf((to[0] / length) * SINE_ONE), lroundf((to[1] / length) * SINE_ONE), 0,
                &hitSector, &hitWall, &hitSprite, &hitX, &hitY, &hitZ, CLIPMASK_HITSCAN);
        if ((((f32)(hitX - x) * (hitX - x)) + ((f32)(hitY - y) * (hitY - y))) < (length * length))
            blocked++;
    }
    return blocked;
}

static void settle(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    Rest *rest = &sRests[sprite];
    s16 base = place_hash(sprite) & ANGLE_MASK;
    bool onItsSide = lies_on_its_side(spr->picnum);
    f32 low[3], high[3], up[3], height;
    s32 surface, headings = is_falling(spr) ? 1 : HEADINGS;
    s32 turn, cost;
    s32 best = 0;
    s32 bestCost = INT_MAX;

    rest->valid = false;
    rest->x = spr->x;
    rest->y = spr->y;
    rest->z = spr->z;
    rest->picnum = spr->picnum;
    rest->xrepeat = spr->xrepeat;
    if ((spr->sectnum < 0) || !(spr->cstat & CSTAT_MODEL) || !propmodel_get_bounds(spr->picnum, low, high))
        return;

    surface = rest_surface(sprite, low, high, up);
    for (turn = 0; (turn < headings) && (bestCost > 0); turn++)
    {
        s16 heading = base + (((turn + 1) / 2) * ((turn & 1) ? HEADING_STEP : -HEADING_STEP));

        height = place(sprite, heading, onItsSide, low, high, up, surface, rest);
        cost = (headings == 1) ? 0 : clipped_corners(sprite, rest, surface, height) + crowding(sprite, rest);
        if (cost < bestCost)
        {
            bestCost = cost;
            best = heading;
        }
    }
    if (bestCost > 0)
        place(sprite, best, onItsSide, low, high, up, surface, rest);
    rest->valid = true;
}

void pickups_reset(void)
{
    memset(sRests, 0, sizeof(sRests));
}

void pickups_tick(void)
{
    s32 stat;
    s16 sprite;

    if (!configRealisticPickups)
        return;

    for (stat = 0; stat < ARRAY_COUNT(sStats); stat++)
        for (sprite = gHeadSpriteStat[sStats[stat]]; sprite >= 0; sprite = gNextSpriteStat[sprite])
            if (!is_settled(sprite))
                settle(sprite);
}

bool pickups_is_laid(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Rest *rest = &sRests[sprite];

    return configRealisticPickups && is_pickup(spr) && rest->valid && (rest->picnum == spr->picnum) &&
           (rest->xrepeat == spr->xrepeat);
}

void pickups_build_matrix(s16 sprite, Mtx *out)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Rest *rest = &sRests[sprite];
    f32 matrix[4][4];
    s32 i;

    for (i = 0; i < 3; i++)
    {
        memcpy(matrix[i], rest->axes[i], sizeof(rest->axes[i]));
        matrix[i][3] = 0.0f;
    }
    matrix[3][0] = (spr->x / XY_PER_UNIT) + rest->offset[0];
    matrix[3][1] = (spr->y / XY_PER_UNIT) + rest->offset[1];
    matrix[3][2] = (spr->z / HEIGHT_PER_UNIT) + rest->offset[2];
    matrix[3][3] = 1.0f;
    grMtxF2L(matrix, out);
}
