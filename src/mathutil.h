#ifndef MATHUTIL_H
#define MATHUTIL_H

#include <math.h>
#include <stdint.h>

#include "common.h"
#include "code0/code0.h"

#include "gamedefs.h"

#define CLAMP(x, low, high) (((x) < (low)) ? (low) : (((x) > (high)) ? (high) : (x)))
#define BIT_BYTES(n)        (((n) + 7) / 8)

static inline s16 clamp_s16(s32 v)
{
    return (s16)CLAMP(v, INT16_MIN, INT16_MAX);
}

static inline f32 lerp(f32 a, f32 b, f32 t)
{
    return a + ((b - a) * t);
}

static inline s32 lerp_s32(s32 a, s32 b, f32 t)
{
    return a + (s32)((b - a) * t);
}

static inline f32 ease_toward_unit(f32 value, bool on, f32 ticks)
{
    return CLAMP(value + ((on ? 1.0f : -1.0f) / ticks), 0.0f, 1.0f);
}

static inline s32 angle_delta(s32 from, s32 to)
{
    return ((to - from + ANGLE_HALF_TURN) & ANGLE_MASK) - ANGLE_HALF_TURN;
}

static inline f32 angle_delta_f(f32 from, f32 to)
{
    f32 d = fmodf(to - from + ANGLE_HALF_TURN, ANGLE_FULL_TURN);

    return ((d < 0) ? d + ANGLE_FULL_TURN : d) - ANGLE_HALF_TURN;
}

static inline s32 table_sin(s32 angle)
{
    return gpSinTable[angle & ANGLE_MASK];
}

static inline s32 table_cos(s32 angle)
{
    return gpSinTable[(angle + ANGLE_QUARTER_TURN) & ANGLE_MASK];
}

static inline s32 distance_3d(s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1)
{
    f32 x = x1 - x0;
    f32 y = y1 - y0;
    f32 z = (z1 - z0) / HEIGHT_PER_LENGTH;

    return (s32)sqrtf((x * x) + (y * y) + (z * z));
}

static inline bool bit_is_set(const u8 *bits, s32 n)
{
    return (bits[n / 8] & (1 << (n % 8))) != 0;
}

static inline void bit_set(u8 *bits, s32 n)
{
    bits[n / 8] |= 1 << (n % 8);
}

#endif
