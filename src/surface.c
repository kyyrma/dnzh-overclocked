#include <math.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"

#include "gamedefs.h"
#include "vec3.h"
#include "surface.h"

#define SLOPE_SAMPLE_XY  64
#define SURFACE_EPSILON  0.0001f
#define TRIANGLE_CORNERS 3

/* the surface as it is drawn: the height and normal of the sector's triangle over or under the point */
static bool drawn_plane(s16 sector, s32 x, s32 y, bool ceiling, s32 *z, f32 up[3])
{
    static const f32 perDrawn[3] = { XY_PER_UNIT, XY_PER_UNIT, HEIGHT_PER_UNIT };
    const SectorType *sp = &gpSector[sector];
    const Vertex *vertex = &gpSectorVertex[ceiling ? sp->ceilingvtxptr : sp->floorvtxptr];
    s32 triangles = ceiling ? sp->ceilingvtxnum : sp->floorvtxnum;
    s32 triangle, i;

    for (triangle = 0; triangle < triangles; triangle++, vertex += TRIANGLE_CORNERS)
    {
        f32 a[3], along[3], across[3], to[2], area, w1, w2;

        for (i = 0; i < 3; i++)
        {
            f32 perVertex = (i < 2) ? WORLD_PER_MAP_XY : WORLD_PER_MAP_Z;

            a[i] = vertex[0].v.ob[i] * perVertex;
            along[i] = (vertex[1].v.ob[i] * perVertex) - a[i];
            across[i] = (vertex[2].v.ob[i] * perVertex) - a[i];
        }
        to[0] = x - a[0];
        to[1] = y - a[1];
        area = (along[0] * across[1]) - (across[0] * along[1]);
        if (fabsf(area) < SURFACE_EPSILON)
            continue;
        w1 = ((to[0] * across[1]) - (across[0] * to[1])) / area;
        w2 = ((along[0] * to[1]) - (to[0] * along[1])) / area;
        if ((w1 < -SURFACE_EPSILON) || (w2 < -SURFACE_EPSILON) || ((w1 + w2) > (1.0f + SURFACE_EPSILON)))
            continue;

        *z = lroundf(a[2] + (w1 * along[2]) + (w2 * across[2]));
        for (i = 0; i < 3; i++)
        {
            along[i] /= perDrawn[i];
            across[i] /= perDrawn[i];
        }
        vec3_cross(along, across, up);
        vec3_normalise(up);
        if (up[2] > 0.0f)
            vec3_scale(up, -1.0f);
        return true;
    }
    return false;
}

static s32 sector_z(s16 sector, s32 x, s32 y, bool ceiling)
{
    return ceiling ? getCeilzOfSlope(sector, x, y) : getFlorzOfSlope(sector, x, y);
}

static void sector_plane(s16 sector, s32 x, s32 y, bool ceiling, s32 *z, f32 up[3])
{
    f32 perDrawnXy = HEIGHT_PER_UNIT * (SLOPE_SAMPLE_XY / XY_PER_UNIT);

    *z = sector_z(sector, x, y, ceiling);
    up[0] = (sector_z(sector, x + SLOPE_SAMPLE_XY, y, ceiling) - *z) / perDrawnXy;
    up[1] = (sector_z(sector, x, y + SLOPE_SAMPLE_XY, ceiling) - *z) / perDrawnXy;
    up[2] = -1.0f;
    vec3_normalise(up);
}

void surface_get_plane(s16 sector, s32 x, s32 y, bool ceiling, s32 *z, f32 up[3])
{
    if (!drawn_plane(sector, x, y, ceiling, z, up))
        sector_plane(sector, x, y, ceiling, z, up);
}

void surface_tilt(f32 v[3], const f32 up[3])
{
    f32 axis[3] = { up[1], -up[0], 0.0f };
    f32 c = -up[2];
    f32 s = vec3_normalise(axis);
    f32 across[3], along;

    /* Rodrigues rotation from vertical (-Z) to the surface normal. */
    if (s < SURFACE_EPSILON)
        return;
    vec3_cross(axis, v, across);
    along = vec3_dot(axis, v);
    vec3_scale(v, c);
    vec3_add_scaled(v, across, s);
    vec3_add_scaled(v, axis, along * (1.0f - c));
}
