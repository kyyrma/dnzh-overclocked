#ifndef VEC3_H
#define VEC3_H

#include <math.h>
#include "common.h"

#define BOX_CORNERS 8

static inline f32 vec3_dot(const f32 a[3], const f32 b[3])
{
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

static inline f32 vec3_length(const f32 v[3])
{
    return sqrtf(vec3_dot(v, v));
}

/* out may be a or b */
static inline void vec3_cross(const f32 a[3], const f32 b[3], f32 out[3])
{
    f32 x = (a[1] * b[2]) - (a[2] * b[1]);
    f32 y = (a[2] * b[0]) - (a[0] * b[2]);
    f32 z = (a[0] * b[1]) - (a[1] * b[0]);

    out[0] = x;
    out[1] = y;
    out[2] = z;
}

static inline void vec3_add_scaled(f32 to[3], const f32 by[3], f32 times)
{
    s32 axis;

    for (axis = 0; axis < 3; axis++)
        to[axis] += by[axis] * times;
}

static inline void vec3_scale(f32 v[3], f32 by)
{
    s32 axis;

    for (axis = 0; axis < 3; axis++)
        v[axis] *= by;
}

/* returns the length it had */
static inline f32 vec3_normalise(f32 v[3])
{
    f32 length = vec3_length(v);
    s32 axis;

    if (length > 0.0f)
        for (axis = 0; axis < 3; axis++)
            v[axis] /= length;
    return length;
}

static inline void vec3_sub(const f32 a[3], const f32 b[3], f32 out[3])
{
    s32 axis;

    for (axis = 0; axis < 3; axis++)
        out[axis] = a[axis] - b[axis];
}

static inline void vec3_box_corner(const f32 low[3], const f32 high[3], s32 corner, f32 out[3])
{
    out[0] = (corner & 1) ? high[0] : low[0];
    out[1] = (corner & 2) ? high[1] : low[1];
    out[2] = (corner & 4) ? high[2] : low[2];
}

static inline void vec3_grow_bounds(f32 low[3], f32 high[3], const f32 point[3], bool first)
{
    s32 axis;

    for (axis = 0; axis < 3; axis++)
    {
        low[axis] = first ? point[axis] : MIN(low[axis], point[axis]);
        high[axis] = first ? point[axis] : MAX(high[axis], point[axis]);
    }
}

#endif
