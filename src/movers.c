#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/64530.h"
#include "code0/code0.h"

#include "configfile.h"
#include "gamenames.h"
#include "mathutil.h"
#include "player_state.h"
#include "smooth.h"
#include "movers.h"

#define SNAP_HEIGHT           (SMOOTH_TELEPORT_DISTANCE * HEIGHT_PER_LENGTH)
#define VERTICES_PER_TRIANGLE 3

typedef struct {
    s32 floorz, ceilingz;
    s16 floorheinum, ceilingheinum;
} Heights;

typedef struct {
    s32 x, y;
} Corner;

typedef struct {
    const Vertex *vertexBuffer;
    s32 vertexCount;
    s32 vertexCapacity;
    Vertex *vertices;
    Heights heights[MAXSECTORS];
    Corner corners[MAXWALLS];
} LevelGeometry;

static LevelGeometry sPrev, sCur, sSaved;
static s8 sSavedStaleHeights[MAXSECTORS];
static s16 sSavedPlayerSector[MAXPLAYERS];
static bool sMoved, sApplied;

static s32 vertex_count(void)
{
    s32 count = 0;
    s32 i;

    for (i = 0; i < gNumSectors; i++)
    {
        const SectorType *sector = &gpSector[i];

        count = CLAMP_MIN(count, sector->floorvtxptr + (sector->floorvtxnum * VERTICES_PER_TRIANGLE));
        count = CLAMP_MIN(count, sector->ceilingvtxptr + (sector->ceilingvtxnum * VERTICES_PER_TRIANGLE));
    }
    return count;
}

static void capture(LevelGeometry *level)
{
    s32 i, count;

    level->vertexBuffer = NULL;
    if (!configSmoothMotion || (gGameState != GAME_STATE_PLAY) || !gpSector || !gpWall || !gpSectorVertex)
        return;

    count = vertex_count();
    if (level->vertexCapacity < count)
    {
        Vertex *grown = realloc(level->vertices, count * sizeof(Vertex));

        if (grown == NULL)
            return;
        level->vertices = grown;
        level->vertexCapacity = count;
    }
    level->vertexBuffer = gpSectorVertex;
    level->vertexCount = count;
    memcpy(level->vertices, gpSectorVertex, count * sizeof(Vertex));

    for (i = 0; i < gNumSectors; i++)
    {
        level->heights[i].floorz = gpSector[i].floorz;
        level->heights[i].ceilingz = gpSector[i].ceilingz;
        level->heights[i].floorheinum = gpSector[i].floorheinum;
        level->heights[i].ceilingheinum = gpSector[i].ceilingheinum;
    }
    for (i = 0; i < gNumWalls; i++)
    {
        level->corners[i].x = gpWall[i].x;
        level->corners[i].y = gpWall[i].y;
    }
}

static bool same_level(const LevelGeometry *a, const LevelGeometry *b)
{
    return (a->vertexBuffer != NULL) && (a->vertexBuffer == b->vertexBuffer) && (a->vertexCount == b->vertexCount);
}

static bool blend_heights(s32 sector, f32 blend)
{
    const Heights *a = &sPrev.heights[sector];
    const Heights *b = &sCur.heights[sector];

    if (memcmp(a, b, sizeof(Heights)) == 0)
        return false;
    if ((klabs(a->floorz - b->floorz) > SNAP_HEIGHT) || (klabs(a->ceilingz - b->ceilingz) > SNAP_HEIGHT))
        return false;

    gpSector[sector].floorz = lerp_s32(a->floorz, b->floorz, blend);
    gpSector[sector].ceilingz = lerp_s32(a->ceilingz, b->ceilingz, blend);
    gpSector[sector].floorheinum = lerp_s32(a->floorheinum, b->floorheinum, blend);
    gpSector[sector].ceilingheinum = lerp_s32(a->ceilingheinum, b->ceilingheinum, blend);
    return true;
}

/* in the half units of the floor vertices, so a corner and its vertices move together */
static s32 lerp_halves(s32 a, s32 b, f32 t)
{
    return (lerp_s32(a >> 1, b >> 1, t) * 2) | (b & 1);
}

static bool blend_corner(s32 wall, f32 blend)
{
    const Corner *a = &sPrev.corners[wall];
    const Corner *b = &sCur.corners[wall];

    if ((a->x == b->x) && (a->y == b->y))
        return false;
    if (smooth_is_teleport(a->x - b->x, a->y - b->y))
        return false;

    gpWall[wall].x = lerp_halves(a->x, b->x, blend);
    gpWall[wall].y = lerp_halves(a->y, b->y, blend);
    return true;
}

static void blend_vertices(f32 blend)
{
    s32 i, axis;

    for (i = 0; i < sCur.vertexCount; i++)
    {
        const s16 *a = sPrev.vertices[i].v.ob;
        const s16 *b = sCur.vertices[i].v.ob;

        /* x and y only, in half units: the game rebuilds z for sectors marked SECTOR_HEIGHTS_STALE */
        for (axis = 0; axis < 2; axis++)
            if ((a[axis] != b[axis]) && (klabs(a[axis] - b[axis]) <= SMOOTH_TELEPORT_DISTANCE / 2))
                gpSectorVertex[i].v.ob[axis] = lerp_s32(a[axis], b[axis], blend);
    }
}

void movers_before_tick(void)
{
    capture(&sPrev);
}

void movers_after_tick(void)
{
    capture(&sCur);
    sMoved =
        same_level(&sPrev, &sCur) && ((memcmp(sPrev.heights, sCur.heights, gNumSectors * sizeof(Heights)) != 0) ||
                                      (memcmp(sPrev.corners, sCur.corners, gNumWalls * sizeof(Corner)) != 0) ||
                                      (memcmp(sPrev.vertices, sCur.vertices, sCur.vertexCount * sizeof(Vertex)) != 0));
}

void movers_apply(f32 blend)
{
    s32 sector, wall, i;

    sApplied = same_level(&sPrev, &sCur) && (gpSectorVertex == sCur.vertexBuffer);
    if (!sApplied)
        return;

    /* renderPlayerScene finds each player's sector again, against the blended walls */
    for (i = 0; i < MAXPLAYERS; i++)
        sSavedPlayerSector[i] = gPlayer[i].cursectnum;
    if (!sMoved)
        return;

    capture(&sSaved);
    sApplied = same_level(&sCur, &sSaved);
    if (!sApplied)
        return;

    memcpy(sSavedStaleHeights, gSectorStaleHeights, sizeof(sSavedStaleHeights));
    for (sector = 0; sector < gNumSectors; sector++)
    {
        bool moved = blend_heights(sector, blend);

        for (wall = gpSector[sector].wallptr; wall < gpSector[sector].wallptr + gpSector[sector].wallnum; wall++)
            moved |= blend_corner(wall, blend);

        if (moved)
            gSectorStaleHeights[sector] |= SECTOR_HEIGHTS_STALE;
    }
    blend_vertices(blend);
}

void movers_restore(void)
{
    s32 i;

    if (!sApplied)
        return;

    sApplied = false;
    for (i = 0; i < MAXPLAYERS; i++)
        gPlayer[i].cursectnum = sSavedPlayerSector[i];
    if (!sMoved)
        return;

    for (i = 0; i < gNumSectors; i++)
    {
        gpSector[i].floorz = sSaved.heights[i].floorz;
        gpSector[i].ceilingz = sSaved.heights[i].ceilingz;
        gpSector[i].floorheinum = sSaved.heights[i].floorheinum;
        gpSector[i].ceilingheinum = sSaved.heights[i].ceilingheinum;
    }
    for (i = 0; i < gNumWalls; i++)
    {
        gpWall[i].x = sSaved.corners[i].x;
        gpWall[i].y = sSaved.corners[i].y;
    }
    memcpy(gpSectorVertex, sSaved.vertices, sSaved.vertexCount * sizeof(Vertex));
    memcpy(gSectorStaleHeights, sSavedStaleHeights, sizeof(sSavedStaleHeights));
}
