#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"

#include "mathutil.h"
#include "seams.h"

/* One vertex unit spans 2 world units in X and Y, or 32 in Z. */
#define TOLERANCE       2 /* slopes and diagonal walls round a corner this far off the edge it belongs on */
#define CELL_SHIFT      7
#define CELL_SIZE       (1 << CELL_SHIFT)
#define BUCKET_COUNT    16384 /* a power of two, as a cell's hash is masked to it */
#define POINTS_MAX      65536
#define CACHED_VERTICES 4096
#define CACHED_TRIS     2048
#define SPLIT_DEPTH_MAX 24
#define SPLIT_OUT_MAX   64
#define HASH_X          73856093u
#define HASH_Y          19349663u

typedef struct {
    s16 pos[3];
    s16 weldZ;
    s32 next;
} Point;

static Point sPoints[POINTS_MAX];
static s32 sBuckets[BUCKET_COUNT];
static s32 sPointCount;

/* Keep at most one view. A moving sector or a change in draw order
   invalidates both the welded heights and all triangle results. */
static struct {
    s16 pos[3], weldZ;
} sLastVertices[CACHED_VERTICES];
static struct {
    s16 pos[3][3];
    u8 edge; /* 3 for an unsplit triangle */
    u16 point;
    f32 along;
} sSplits[CACHED_TRIS];
static s32 sLastCount = -1, sTriangleIndex, sCachedCount;

static s32 bucket_of_cell(s32 cx, s32 cy)
{
    return (((u32)cx * HASH_X) ^ ((u32)cy * HASH_Y)) & (BUCKET_COUNT - 1);
}

static s32 bucket_of(const s16 pos[3])
{
    return bucket_of_cell(pos[0] >> CELL_SHIFT, pos[1] >> CELL_SHIFT);
}

static Point *find_point(const s16 pos[3])
{
    s32 i;

    for (i = sBuckets[bucket_of(pos)]; i >= 0; i = sPoints[i].next)
    {
        if ((sPoints[i].pos[0] == pos[0]) && (sPoints[i].pos[1] == pos[1]) && (sPoints[i].pos[2] == pos[2]))
            return &sPoints[i];
    }
    return NULL;
}

static void add_point(const s16 pos[3])
{
    Point *point;
    s32 bucket;

    if ((sPointCount == POINTS_MAX) || (find_point(pos) != NULL))
        return;

    bucket = bucket_of(pos);
    point = &sPoints[sPointCount];
    point->pos[0] = pos[0];
    point->pos[1] = pos[1];
    point->pos[2] = pos[2];
    point->weldZ = pos[2];
    point->next = sBuckets[bucket];
    sBuckets[bucket] = sPointCount++;
}

/* Reduce Z by at most TOLERANCE. Use the original heights so a weld cannot spread through a chain of points. */
static void weld_points(void)
{
    Point *point, *other;
    s32 i, j;

    for (i = 0; i < sPointCount; i++)
    {
        point = &sPoints[i];
        for (j = sBuckets[bucket_of(point->pos)]; j >= 0; j = sPoints[j].next)
        {
            other = &sPoints[j];
            if ((other->pos[0] == point->pos[0]) && (other->pos[1] == point->pos[1]) &&
                (other->pos[2] < point->weldZ) && ((point->pos[2] - other->pos[2]) <= TOLERANCE))
                point->weldZ = other->pos[2];
        }
    }
}

static void cross(const f64 a[3], const f64 b[3], f64 out[3])
{
    out[0] = (a[1] * b[2]) - (a[2] * b[1]);
    out[1] = (a[2] * b[0]) - (a[0] * b[2]);
    out[2] = (a[0] * b[1]) - (a[1] * b[0]);
}

static f64 dot(const f64 a[3], const f64 b[3])
{
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

/* Whether the point splits edge p to q of a triangle whose third corner is r: it lies along the edge, away from
   both ends, and both halves keep facing the way the triangle did. Gives how far along the edge it is. */
static bool point_splits(const Point *point, const s16 p[3], const s16 q[3], const s16 r[3], f32 *along)
{
    f64 edge[3], toPoint[3], toThird[3], fromPoint[3], thirdFromPoint[3], off[3], normal[3], half[3];
    f64 t, length2, limit2 = TOLERANCE * TOLERANCE;
    s32 i;

    if (point->weldZ != point->pos[2])
        return false;
    if ((point->pos[0] == r[0]) && (point->pos[1] == r[1]) && (point->pos[2] == r[2]))
        return false;

    for (i = 0; i < 3; i++)
    {
        edge[i] = q[i] - p[i];
        toPoint[i] = point->pos[i] - p[i];
        fromPoint[i] = q[i] - point->pos[i];
    }
    t = dot(toPoint, edge);
    length2 = dot(edge, edge);
    if ((t <= 0.0) || (t >= length2))
        return false;
    if ((dot(toPoint, toPoint) <= limit2) || (dot(fromPoint, fromPoint) <= limit2))
        return false;

    cross(toPoint, edge, off);
    if (dot(off, off) > (limit2 * length2))
        return false;

    for (i = 0; i < 3; i++)
    {
        toThird[i] = r[i] - p[i];
        thirdFromPoint[i] = r[i] - point->pos[i];
    }
    cross(edge, toThird, normal);
    cross(toPoint, toThird, half);
    if (dot(normal, half) <= 0.0)
        return false;
    cross(fromPoint, thirdFromPoint, half);
    if (dot(normal, half) <= 0.0)
        return false;

    *along = (f32)(t / length2);
    return true;
}

static const Point *find_split(const s16 p[3], const s16 q[3], const s16 r[3], f32 *along)
{
    s32 major = (abs(q[0] - p[0]) >= abs(q[1] - p[1])) ? 0 : 1;
    s32 minor = 1 - major;
    s32 from = MIN(p[major], q[major]), to = MAX(p[major], q[major]);
    s32 length = q[major] - p[major];
    s64 rise = q[minor] - p[minor]; /* two signed vertex differences can multiply past INT32_MAX */
    s32 majorCell, minorCell, lastMajor, lastMinor, a, b, minorA, minorB, i;
    s32 margin = (2 * TOLERANCE) + 1;
    s32 lowZ = MIN(p[2], q[2]) - TOLERANCE;
    s32 highZ = MAX(p[2], q[2]) + TOLERANCE;

    lastMajor = (to + TOLERANCE) >> CELL_SHIFT;
    for (majorCell = (from - TOLERANCE) >> CELL_SHIFT; majorCell <= lastMajor; majorCell++)
    {
        minorA = p[minor];
        minorB = p[minor];
        /* Axis-aligned walls stay in the same minor cells. For any nonzero
           rise the major length is at least as large in magnitude. */
        if (rise != 0)
        {
            a = CLAMP(majorCell * CELL_SIZE, from, to);
            b = CLAMP(((majorCell + 1) * CELL_SIZE) - 1, from, to);
            minorA += (s32)(((a - p[major]) * rise) / length);
            minorB += (s32)(((b - p[major]) * rise) / length);
        }
        lastMinor = (MAX(minorA, minorB) + margin) >> CELL_SHIFT;
        for (minorCell = (MIN(minorA, minorB) - margin) >> CELL_SHIFT; minorCell <= lastMinor; minorCell++)
        {
            s32 bucket = major ? bucket_of_cell(minorCell, majorCell) : bucket_of_cell(majorCell, minorCell);

            for (i = sBuckets[bucket]; i >= 0; i = sPoints[i].next)
            {
                s32 z = sPoints[i].pos[2];

                if ((z < lowZ) || (z > highZ))
                    continue;
                if (((z == p[2]) && (sPoints[i].pos[0] == p[0]) && (sPoints[i].pos[1] == p[1])) ||
                    ((z == q[2]) && (sPoints[i].pos[0] == q[0]) && (sPoints[i].pos[1] == q[1])))
                    continue;
                if (point_splits(&sPoints[i], p, q, r, along))
                    return &sPoints[i];
            }
        }
    }
    return NULL;
}

/* Keep the edge decision for each triangle tested, including children. The
   point array survives only while the whole ordered view matches. Even then,
   a different grouping or output budget can change which triangle comes next. */
static const Point *triangle_split(const Vtx *triangle, s32 *edge, f32 *along)
{
    s32 slot = sTriangleIndex++, i, corner;
    const Point *point = NULL;

    if (slot < sCachedCount)
    {
        for (i = 0; i < 3; i++)
            if (memcmp(sSplits[slot].pos[i], triangle[i].v.ob, sizeof(sSplits[slot].pos[i])) != 0)
                break;
        if (i == 3)
        {
            if (sSplits[slot].edge == 3)
                return NULL;
            *edge = sSplits[slot].edge;
            *along = sSplits[slot].along;
            return &sPoints[sSplits[slot].point];
        }
    }

    for (i = 0; i < 3; i++)
    {
        point = find_split(triangle[i].v.ob, triangle[(i + 1) % 3].v.ob, triangle[(i + 2) % 3].v.ob, along);
        if (point != NULL)
            break;
    }
    if (slot < CACHED_TRIS)
    {
        sSplits[slot].edge = i;
        if (point != NULL)
        {
            sSplits[slot].point = (u16)(point - sPoints);
            sSplits[slot].along = *along;
        }
        for (corner = 0; corner < 3; corner++)
            memcpy(sSplits[slot].pos[corner], triangle[corner].v.ob, sizeof(sSplits[slot].pos[corner]));
        if (slot >= sCachedCount)
            sCachedCount = slot + 1;
    }
    *edge = i;
    return point;
}

static s32 lerp_rounded(s32 a, s32 b, f32 along)
{
    return (s32)lroundf(a + ((b - a) * along));
}

static void make_split_vertex(const Vtx *p, const Vtx *q, const Point *point, f32 along, Vtx *out)
{
    s32 i;

    *out = *p;
    for (i = 0; i < 3; i++)
        out->v.ob[i] = point->pos[i];
    for (i = 0; i < 2; i++)
        out->v.tc[i] = lerp_rounded(p->v.tc[i], q->v.tc[i], along);
    for (i = 0; i < 4; i++)
        out->v.cn[i] = lerp_rounded(p->v.cn[i], q->v.cn[i], along);
}

void seams_collect(Vtx *vertices, s32 count)
{
    Point *point;
    s32 i;

    sTriangleIndex = (count <= CACHED_VERTICES) ? 0 : CACHED_TRIS;
    if (count == sLastCount)
    {
        for (i = 0; i < count; i++)
            if (memcmp(sLastVertices[i].pos, vertices[i].v.ob, sizeof(sLastVertices[i].pos)) != 0)
                break;
        if (i == count)
        {
            for (i = 0; i < count; i++)
                vertices[i].v.ob[2] = sLastVertices[i].weldZ;
            return;
        }
    }

    sCachedCount = 0;
    sLastCount = (count <= CACHED_VERTICES) ? count : -1;
    for (i = 0; i < sLastCount; i++)
        memcpy(sLastVertices[i].pos, vertices[i].v.ob, sizeof(sLastVertices[i].pos));
    memset(sBuckets, 0xFF, sizeof(sBuckets));
    sPointCount = 0;
    for (i = 0; i < count; i++)
        add_point(vertices[i].v.ob);

    weld_points();
    for (i = 0; i < count; i++)
    {
        point = find_point(vertices[i].v.ob);
        if (point != NULL)
            vertices[i].v.ob[2] = point->weldZ;
        if (i < sLastCount)
            sLastVertices[i].weldZ = vertices[i].v.ob[2];
    }
}

/* Returns the number of triangles written to out, or zero if room is less than three vertices. With
   too little room for a split the triangle is written whole. */
s32 seams_split(const Vtx *triangle, Vtx *out, s32 room)
{
    Vtx stack[SPLIT_DEPTH_MAX][3], current[3], middle;
    const Vtx *p = NULL, *q = NULL, *r = NULL;
    const Point *point = NULL;
    s32 depth = 1, written = 0, limit = MIN(room / 3, SPLIT_OUT_MAX), edge;
    f32 along;

    if (limit < 1)
        return 0;

    memcpy(stack[0], triangle, sizeof(stack[0]));
    while (depth > 0)
    {
        depth--;
        memcpy(current, stack[depth], sizeof(current));
        point = NULL;
        if (((depth + 2) <= SPLIT_DEPTH_MAX) && ((written + depth + 2) <= limit))
            point = triangle_split(current, &edge, &along);
        if (point == NULL)
        {
            memcpy(&out[written * 3], current, sizeof(current));
            written++;
            continue;
        }

        /* Colours and texture coordinates always come from this draw. */
        p = &current[edge];
        q = &current[(edge + 1) % 3];
        r = &current[(edge + 2) % 3];
        make_split_vertex(p, q, point, along, &middle);
        stack[depth][0] = *p;
        stack[depth][1] = middle;
        stack[depth][2] = *r;
        depth++;
        stack[depth][0] = middle;
        stack[depth][1] = *q;
        stack[depth][2] = *r;
        depth++;
    }
    return written;
}
