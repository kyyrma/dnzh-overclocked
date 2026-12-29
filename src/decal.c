#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/graphics.h"
#include "code0/pragmas.h"

#include "gamedefs.h"
#include "gfx_ext.h"
#include "surface.h"
#include "decal.h"

#define SEAT_REACH       32.0f
#define SEAT_PARALLEL    0.05f /* maximum absolute dot product of unit wall direction and decal normal */
#define FLAT_SPRITE_GRID 2
#define SURFACE_REACH    256

static bool solid_at(const WallType *wall, const SpriteType *spr)
{
    s32 ceilz, florz;

    if (wall->nextsector < 0)
        return true;

    getzsOfSlope(wall->nextsector, spr->x, spr->y, &ceilz, &florz);
    return (spr->z <= ceilz) || (spr->z >= florz);
}

void decal_set_mode(bool on)
{
    gSPExtraGeometryMode(gpDisplayList++, G_DECAL_EXT, on ? G_DECAL_EXT : 0);
}

s32 decal_get_wall_depth(s16 sprite, s32 fallback)
{
    const SpriteType *spr = &gpSprite[sprite];
    f32 angle = spr->ang * RADIANS_PER_ANGLE;
    f32 nx = cosf(angle);
    f32 ny = sinf(angle);
    f32 nearest = 0.0f;
    bool seated = false;
    s32 i;

    if (spr->sectnum < 0)
        return fallback;

    for (i = 0; i < gpSector[spr->sectnum].wallnum; i++)
    {
        const WallType *from = &gpWall[gpSector[spr->sectnum].wallptr + i];
        const WallType *to = &gpWall[from->point2];
        f32 dx = to->x - from->x;
        f32 dy = to->y - from->y;
        f32 length = sqrtf((dx * dx) + (dy * dy));
        f32 along, depth;

        if ((length == 0.0f) || (fabsf((dx * nx) + (dy * ny)) > (length * SEAT_PARALLEL)))
            continue;

        along = (((spr->x - from->x) * dx) + ((spr->y - from->y) * dy)) / (length * length);
        depth = ((from->x - spr->x) * nx) + ((from->y - spr->y) * ny);
        if ((along >= 0.0f) && (along <= 1.0f) && (fabsf(depth) <= SEAT_REACH) &&
            (!seated || (fabsf(depth) < fabsf(nearest))) && solid_at(from, spr))
        {
            nearest = depth;
            seated = true;
        }
    }
    return seated ? (FLAT_SPRITE_GRID * (s32)ceilf(nearest / FLAT_SPRITE_GRID)) : fallback;
}

/* Offset the decal from the nearer plane in the units of the vertices or matrix. */
static bool lies_on(s16 sprite, f32 worldZPerDrawUnit, f32 *z, f32 up[3])
{
    const SpriteType *spr = &gpSprite[sprite];
    s32 floorZ, ceilZ;
    f32 ceilUp[3];

    if (((spr->cstat & (CSTAT_WALL_DECAL | CSTAT_TURNED | CSTAT_FACING_MASK)) != (CSTAT_WALL_DECAL | CSTAT_FACING_FLAT)) ||
        (spr->sectnum < 0))
        return false;

    surface_get_plane(spr->sectnum, spr->x, spr->y, false, &floorZ, up);
    surface_get_plane(spr->sectnum, spr->x, spr->y, true, &ceilZ, ceilUp);
    if (klabs(spr->z - ceilZ) < klabs(spr->z - floorZ))
    {
        if (klabs(spr->z - ceilZ) > SURFACE_REACH)
            return false;
        memcpy(up, ceilUp, sizeof(ceilUp));
        *z = (ceilZ / worldZPerDrawUnit) + FLOOR_DECAL_OFFSET;
        return true;
    }
    if (klabs(spr->z - floorZ) > SURFACE_REACH)
        return false;
    *z = (floorZ / worldZPerDrawUnit) - FLOOR_DECAL_OFFSET;
    return true;
}

void decal_lay_flat(s16 sprite, Vtx *corners)
{
    const SpriteType *spr = &gpSprite[sprite];
    f32 middle[2] = { spr->x / (f32)WORLD_PER_MAP_XY, spr->y / (f32)WORLD_PER_MAP_XY };
    f32 z, up[3];
    s32 i;

    if (!lies_on(sprite, WORLD_PER_MAP_Z, &z, up))
        return;
    for (i = 0; i < 4; i++)
    {
        f32 v[3] = { corners[i].v.ob[0] - middle[0], corners[i].v.ob[1] - middle[1], 0.0f };

        surface_tilt(v, up);
        corners[i].v.ob[0] = lroundf(middle[0] + v[0]);
        corners[i].v.ob[1] = lroundf(middle[1] + v[1]);
        corners[i].v.ob[2] = lroundf(z + v[2]);
    }
}

void decal_position_flat(s16 sprite, Mtx *m, f32 r, f32 p, f32 h, f32 s, f32 x, f32 y, f32 z)
{
    f32 mf[4][4], up[3];
    s32 i;

    grPositionF(mf, r, p, h, s, x, y, z);
    if (lies_on(sprite, HEIGHT_PER_UNIT, &mf[3][2], up))
        for (i = 0; i < 3; i++)
            surface_tilt(mf[i], up);
    grMtxF2L(mf, m);
}
