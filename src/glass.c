#include "snapshot_sections.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/graphics.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/9410.h"
#include "code0/21500.h"
#include "code0/24610.h"
#include "code0/41940.h"

#include "configfile.h"
#include "decal.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "mathutil.h"
#include "port_random.h"
#include "tickclock.h"
#include "vec3.h"
#include "glass.h"

/* Use map XY units on all three axes. Divide map Z by HEIGHT_PER_LENGTH. */
#define LENGTH_PER_VERTEX 2
#define DRAWN_PER_LENGTH  (1.0f / XY_PER_UNIT)

#define CORNERS      4
#define RAYS         12
#define RAY_MAX      (RAYS + CORNERS)
#define RINGS        4
#define PIECE_MAX    (RAY_MAX * RINGS)
#define PANE_MAX     32
#define SHARD_MAX    512
#define VERTEX_CACHE 32

#define RAY_JITTER  0.25f
#define RING_BIAS   1.3f
#define RING_JITTER 0.2f
#define HIT_MARGIN  0.1f
#define SIDE_PROBE  16.0f

#define PLANE_REACH        64.0f /* maximum shot distance from the plane */
#define EDGE_SLACK         0.1f  /* fraction of pane width or height allowed beyond each edge */
#define HOLE_RADIUS        110.0f
#define FALL_AREA_FRACTION 0.4f
#define PASS_MAX           4

/* speeds are per tick */
#define PUSH_NEAR    14.0f
#define PUSH_FAR     5.0f
#define PUSH_REACH   512.0f
#define PUSH_SPREAD  0.4f
#define SCATTER      4.0f
#define GRAVITY      6.0f
#define SPIN_RADIANS 0.16f
#define LENGTH_PER_HANG_TICK 160.0f /* shards farther from the shot start falling later */
#define LIFE_TICKS   100
/* in vertex steps, on top of the decal depth bias the floor decals use */
#define REST_LIFT    1
#define REST_SCALE   0.45f
#define REST_TRIES   3
#define REST_STEP    4

/* Vary the lighting to show cracks. Turn uses game angles, lean offsets the normal's Z component. */
#define FACET_SHADE      24.0f
#define FACET_TURN       20.0f
#define FACET_LEAN       8.0f
#define MIRROR_TURN      45.0f
#define MIRROR_LEAN      16.0f
#define NORMAL_LENGTH    127.0f

#define CRAZE_TEXELS_PER_LENGTH 0.25f
#define CRAZE_SHIFT_TEXELS      32.0f
#define CRAZE_ALPHA             0xD0
#define CRAZE_SIZE              64
#define CRAZE_SIZE_BITS         6
#define CRAZE_SHARPNESS         1.5f
#define CRAZE_WHITE             0xF0
#define CRAZE_SOLID             15
#define COLOUR_BITS             5
#define COLOUR_MAX              31
#define TEXCOORD_PER_TEXEL      32.0f

#define ALPHA_SOLID   0xFF
#define ALPHA_GLASS   0xAB
#define ALPHA_THIN    0x55
#define WALLSTAT_THIN 0x200
#define WALLSTAT_SOLID 0x41

#define SIZE_MEDIUM      1024
#define SIZE_LARGE       2048
#define SOUND_BREAK_SMALL  1045
#define SOUND_BREAK_MEDIUM 1039
#define SOUND_BREAK_LARGE  1042
#define SOUND_BREAK_COUNT  3

/* the corners run as drawMaskWall leaves them: top and bottom of the wall's first end, then bottom and top of its second */
enum { FIRST_TOP, FIRST_BOTTOM, SECOND_BOTTOM, SECOND_TOP };

typedef struct {
    f32 outline[CORNERS][2], middle[2], facet[2], area;
    u8 corners;
    bool gone;
} Piece;

typedef struct {
    s16 wall, next;
    f32 corner[CORNERS][3];
    s16 texcoord[CORNERS][2];
    f32 along[3], out[3];
    f32 width, height, lostArea;
    Piece pieces[PIECE_MAX];
    s32 count;
    bool used;
} Pane;

typedef struct {
    f32 at[2], side;
    bool shot;
} Blow;

typedef struct {
    f32 at[3], velocity[3], axis[3], spin;
    f32 corner[CORNERS][3];
    s16 texcoord[CORNERS][2], craze[CORNERS][2];
    s16 sector, tile, shade, hang, age;
    u8 pal, alpha, colour[3], corners;
    bool used, crazed, resting;
    s32 landingOrder;
} Shard;

static Pane sPanes[PANE_MAX];
/* breaks a pane that falls at once while every other is cracked and standing */
static Pane sSpare;
static Shard sShards[SHARD_MAX];
static s32 sNextLandingOrder;
static u8 sCraze[CRAZE_SIZE * CRAZE_SIZE] ALIGNED(8);
static bool sCrazeMade;

static f32 random_spread(f32 amount)
{
    return ((port_random_unit() * 2.0f) - 1.0f) * amount;
}

static void place(const Pane *pane, const f32 on[2], f32 at[3], s16 texcoord[2])
{
    f32 across = on[0] / pane->width;
    f32 down = on[1] / pane->height;
    s32 axis;

    for (axis = 0; axis < 3; axis++)
        at[axis] = lerp(lerp(pane->corner[FIRST_TOP][axis], pane->corner[SECOND_TOP][axis], across),
                        lerp(pane->corner[FIRST_BOTTOM][axis], pane->corner[SECOND_BOTTOM][axis], across), down);
    for (axis = 0; (texcoord != NULL) && (axis < 2); axis++)
        texcoord[axis] =
            (s16)lroundf(lerp(lerp(pane->texcoord[FIRST_TOP][axis], pane->texcoord[SECOND_TOP][axis], across),
                              lerp(pane->texcoord[FIRST_BOTTOM][axis], pane->texcoord[SECOND_BOTTOM][axis], across),
                              down));
}

static u8 alpha_of(const Pane *pane)
{
    u16 cstat = gpWall[pane->wall].cstat;

    if (!(cstat & WALLSTAT_TRANSLUCENT))
        return ALPHA_SOLID;
    return (cstat & WALLSTAT_THIN) ? ALPHA_THIN : ALPHA_GLASS;
}

static void colour_at(const Pane *pane, const Piece *piece, f32 across, u8 colour[3])
{
    const WallType *first = &gpWall[pane->wall];
    const WallType *second = &gpWall[first->point2];
    f32 facet = piece->facet[0] * FACET_SHADE;

    colour[0] = (u8)CLAMP(lerp(WALL_RED(first), WALL_RED(second), across) + facet, 0.0f, 255.0f);
    colour[1] = (u8)CLAMP(lerp(WALL_GREEN(first), WALL_GREEN(second), across) + facet, 0.0f, 255.0f);
    colour[2] = (u8)CLAMP(lerp(WALL_BLUE(first), WALL_BLUE(second), across) + facet, 0.0f, 255.0f);
}

static void craze_at(const Piece *piece, const f32 on[2], s16 texcoord[2])
{
    s32 axis;

    for (axis = 0; axis < 2; axis++)
        texcoord[axis] = (s16)lroundf(((on[axis] * CRAZE_TEXELS_PER_LENGTH) + (piece->facet[axis] * CRAZE_SHIFT_TEXELS)) *
                                      TEXCOORD_PER_TEXEL);
}

/* Use the grain tile's brightness as the alpha of a white overlay. */
static void make_craze(void)
{
    const u8 *tile = loadTile(getTileId(TILE_CRAZED_GLASS));
    f32 bright[TILE_PALETTE_COLOURS];
    f32 low = COLOUR_MAX * 3.0f;
    f32 high = 0.0f;
    s32 i;

    for (i = 0; i < TILE_PALETTE_COLOURS; i++)
    {
        u16 colour = (u16)((tile[i * 2] << 8) | tile[(i * 2) + 1]);

        bright[i] = (f32)(((colour >> ((COLOUR_BITS * 2) + 1)) & COLOUR_MAX) +
                          ((colour >> (COLOUR_BITS + 1)) & COLOUR_MAX) + ((colour >> 1) & COLOUR_MAX));
        low = MIN(low, bright[i]);
        high = MAX(high, bright[i]);
    }
    for (i = 0; i < ARRAY_COUNT(sCraze); i++)
    {
        s32 index = (tile[TILE_PALETTE_BYTES + (i / 2)] >> ((i & 1) ? 0 : 4)) & (TILE_PALETTE_COLOURS - 1);
        f32 share = (bright[index] - low) / MAX(high - low, 1.0f);

        sCraze[i] = (u8)(CRAZE_WHITE | lroundf(powf(share, CRAZE_SHARPNESS) * CRAZE_SOLID));
    }
    sCrazeMade = true;
}

static void load_craze(void)
{
    if (!sCrazeMade)
        make_craze();
    gDPSetTextureLUT(gpDisplayList++, G_TT_NONE);
    gDPLoadTextureBlock(gpDisplayList++, sCraze, G_IM_FMT_IA, G_IM_SIZ_8b, CRAZE_SIZE, CRAZE_SIZE, 0, G_TX_WRAP,
                        G_TX_WRAP, CRAZE_SIZE_BITS, CRAZE_SIZE_BITS, G_TX_NOLOD, G_TX_NOLOD);
    gDPSetEnvColor(gpDisplayList++, 0xFF, 0xFF, 0xFF, CRAZE_ALPHA);
}

static void unload_craze(void)
{
    gDPSetTextureLUT(gpDisplayList++, G_TT_RGBA16);
    gLastPicnum = (u16)-1;
}

static Pane *pane_of(u16 wall)
{
    s32 i;

    for (i = 0; i < PANE_MAX; i++)
        if (sPanes[i].used && ((sPanes[i].wall == wall) || (sPanes[i].next == wall)))
            return &sPanes[i];
    return NULL;
}

static Pane *free_pane(void)
{
    s32 i;

    for (i = 0; i < PANE_MAX; i++)
        if (!sPanes[i].used)
            return &sPanes[i];
    return NULL;
}

/* the side a pane is struck from is the sector of the wall that was struck, and its shards fly out of the other */
static void face_out(Pane *pane)
{
    const f32 *first = pane->corner[FIRST_TOP];
    const f32 *second = pane->corner[SECOND_TOP];
    s16 sector = gpWall[pane->wall].sectnum;

    pane->out[0] = pane->along[1];
    pane->out[1] = -pane->along[0];
    updateSector((s32)(((first[0] + second[0]) * 0.5f) + (pane->out[0] * SIDE_PROBE)),
                 (s32)(((first[1] + second[1]) * 0.5f) + (pane->out[1] * SIDE_PROBE)), &sector);
    if (sector == gpWall[pane->wall].sectnum)
        vec3_scale(pane->out, -1.0f);
}

static bool measure(u16 wall, Pane *pane)
{
    s32 corner, axis;

    memset(pane, 0, sizeof(Pane));
    pane->wall = wall;
    pane->next = gpWall[wall].nextwall;
    drawMaskWall(wall);
    for (corner = 0; corner < CORNERS; corner++)
    {
        for (axis = 0; axis < 3; axis++)
            pane->corner[corner][axis] = (f32)(gWallVertex[corner].ob[axis] * LENGTH_PER_VERTEX);
        memcpy(pane->texcoord[corner], gWallVertex[corner].tc, sizeof(pane->texcoord[corner]));
    }
    pane->along[0] = pane->corner[SECOND_TOP][0] - pane->corner[FIRST_TOP][0];
    pane->along[1] = pane->corner[SECOND_TOP][1] - pane->corner[FIRST_TOP][1];
    pane->width = vec3_length(pane->along);
    pane->height = ((pane->corner[FIRST_BOTTOM][2] - pane->corner[FIRST_TOP][2]) +
                    (pane->corner[SECOND_BOTTOM][2] - pane->corner[SECOND_TOP][2])) * 0.5f;
    if ((pane->width < 1.0f) || (pane->height < 1.0f))
        return false;
    vec3_scale(pane->along, 1.0f / pane->width);
    face_out(pane);
    return true;
}

static bool locate(const Pane *pane, s32 x, s32 y, s32 z, f32 on[2])
{
    const f32 *first = pane->corner[FIRST_TOP];
    f32 from[2] = { x - first[0], y - first[1] };
    f32 across = ((from[0] * pane->along[0]) + (from[1] * pane->along[1])) / pane->width;
    f32 top = lerp(first[2], pane->corner[SECOND_TOP][2], across);
    f32 bottom = lerp(pane->corner[FIRST_BOTTOM][2], pane->corner[SECOND_BOTTOM][2], across);
    f32 down = (((f32)z / HEIGHT_PER_LENGTH) - top) / MAX(bottom - top, 1.0f);

    on[0] = CLAMP(across, 0.0f, 1.0f) * pane->width;
    on[1] = CLAMP(down, 0.0f, 1.0f) * pane->height;
    return (fabsf((from[0] * pane->out[0]) + (from[1] * pane->out[1])) < PLANE_REACH) && (across > -EDGE_SLACK) &&
           (across < (1.0f + EDGE_SLACK)) && (down > -EDGE_SLACK) && (down < (1.0f + EDGE_SLACK));
}

static void aim(const Pane *pane, u16 wall, bool shot, Blow *blow)
{
    blow->side = (wall == pane->wall) ? 1.0f : -1.0f;
    blow->shot = shot && locate(pane, gShotHitX, gShotHitY, gShotHitZ, blow->at);
    if (!blow->shot)
    {
        blow->at[0] = pane->width * 0.5f;
        blow->at[1] = pane->height * 0.5f;
    }
}

static bool holds(const Piece *piece, const f32 on[2])
{
    bool left = false;
    bool right = false;
    s32 i;

    for (i = 0; i < piece->corners; i++)
    {
        const f32 *from = piece->outline[i];
        const f32 *to = piece->outline[(i + 1) % piece->corners];
        f32 side = ((to[0] - from[0]) * (on[1] - from[1])) - ((to[1] - from[1]) * (on[0] - from[0]));

        left |= (side > 0.0f);
        right |= (side < 0.0f);
    }
    return !(left && right);
}

static bool has_glass_at(const Pane *pane, const f32 on[2])
{
    s32 i;

    for (i = 0; i < pane->count; i++)
        if (!pane->pieces[i].gone && holds(&pane->pieces[i], on))
            return true;
    return false;
}

static void reach_edge(const Pane *pane, const f32 from[2], f32 angle, f32 edge[2])
{
    f32 way[2] = { cosf(angle), sinf(angle) };
    f32 size[2] = { pane->width, pane->height };
    f32 reach = pane->width + pane->height;
    s32 axis;

    for (axis = 0; axis < 2; axis++)
    {
        if (way[axis] > 0.0f)
            reach = MIN(reach, (size[axis] - from[axis]) / way[axis]);
        else if (way[axis] < 0.0f)
            reach = MIN(reach, -from[axis] / way[axis]);
    }
    edge[0] = from[0] + (way[0] * reach);
    edge[1] = from[1] + (way[1] * reach);
}

/* a crack runs to each corner of the pane, so no piece has to bend around one, and the rest spread between them */
static s32 cast_cracks(const Pane *pane, const f32 from[2], f32 edge[RAY_MAX][2])
{
    const f32 box[CORNERS][2] = { { 0.0f, 0.0f }, { pane->width, 0.0f }, { pane->width, pane->height },
                                  { 0.0f, pane->height } };
    s32 count = 0;
    s32 corner, i;

    for (corner = 0; corner < CORNERS; corner++)
    {
        const f32 *next = box[(corner + 1) % CORNERS];
        f32 start = atan2f(box[corner][1] - from[1], box[corner][0] - from[0]);
        f32 span = atan2f(next[1] - from[1], next[0] - from[0]) - start;
        s32 between;

        if (span < 0.0f)
            span += 2.0f * PI;
        between = lroundf((span / (2.0f * PI)) * RAYS) - 1;
        memcpy(edge[count++], box[corner], sizeof(edge[0]));
        for (i = 1; i <= between; i++)
            reach_edge(pane, from, start + ((span * (i + random_spread(RAY_JITTER))) / (between + 1)), edge[count++]);
    }
    return count;
}

static void add_piece(Pane *pane, f32 outline[CORNERS][2], s32 corners)
{
    Piece *piece = &pane->pieces[pane->count++];
    s32 i;

    memset(piece, 0, sizeof(Piece));
    memcpy(piece->outline, outline, corners * sizeof(outline[0]));
    piece->corners = (u8)corners;
    for (i = 0; i < corners; i++)
    {
        const f32 *next = outline[(i + 1) % corners];

        piece->middle[0] += outline[i][0] / corners;
        piece->middle[1] += outline[i][1] / corners;
        piece->area += ((outline[i][0] * next[1]) - (next[0] * outline[i][1])) * 0.5f;
    }
    piece->area = fabsf(piece->area);
    piece->facet[0] = random_spread(1.0f);
    piece->facet[1] = random_spread(1.0f);
}

/* cracks run from where the pane was first struck to its edge and rings cross them, closer together near the middle */
static void fracture(Pane *pane, const Blow *blow)
{
    f32 from[2] = { CLAMP(blow->at[0], pane->width * HIT_MARGIN, pane->width * (1.0f - HIT_MARGIN)),
                    CLAMP(blow->at[1], pane->height * HIT_MARGIN, pane->height * (1.0f - HIT_MARGIN)) };
    f32 edge[RAY_MAX][2], crossing[RAY_MAX][RINGS][2];
    s32 count = cast_cracks(pane, from, edge);
    s32 ray, ring, axis;

    for (ray = 0; ray < count; ray++)
        for (ring = 0; ring < RINGS; ring++)
        {
            f32 share = powf((f32)(ring + 1) / RINGS, RING_BIAS);

            if (ring < (RINGS - 1))
                share *= 1.0f + random_spread(RING_JITTER);
            for (axis = 0; axis < 2; axis++)
                crossing[ray][ring][axis] = lerp(from[axis], edge[ray][axis], share);
        }

    for (ray = 0; ray < count; ray++)
    {
        s32 next = (ray + 1) % count;
        f32 outline[CORNERS][2];

        memcpy(outline[0], from, sizeof(outline[0]));
        memcpy(outline[1], crossing[ray][0], sizeof(outline[0]));
        memcpy(outline[2], crossing[next][0], sizeof(outline[0]));
        add_piece(pane, outline, 3);
        for (ring = 1; ring < RINGS; ring++)
        {
            memcpy(outline[0], crossing[ray][ring - 1], sizeof(outline[0]));
            memcpy(outline[1], crossing[ray][ring], sizeof(outline[0]));
            memcpy(outline[2], crossing[next][ring], sizeof(outline[0]));
            memcpy(outline[3], crossing[next][ring - 1], sizeof(outline[0]));
            add_piece(pane, outline, CORNERS);
        }
    }
}

static Shard *free_shard(void)
{
    Shard *oldest = NULL;
    s32 i;

    for (i = 0; i < SHARD_MAX; i++)
    {
        Shard *shard = &sShards[i];

        if (!shard->used)
            return shard;
        if (shard->resting && ((oldest == NULL) || (shard->landingOrder < oldest->landingOrder)))
            oldest = shard;
    }
    return oldest;
}

static f32 reach_from(const Piece *piece, const Blow *blow, f32 away[2])
{
    away[0] = piece->middle[0] - blow->at[0];
    away[1] = piece->middle[1] - blow->at[1];
    return sqrtf((away[0] * away[0]) + (away[1] * away[1]));
}

static void drop(Pane *pane, Piece *piece, const Blow *blow, s32 hang, bool crazed)
{
    const WallType *wall = &gpWall[pane->wall];
    Shard *shard = free_shard();
    f32 away[2], reach, push, scatter;
    s32 i;

    piece->gone = true;
    pane->lostArea += piece->area;
    if (shard == NULL)
        return;
    memset(shard, 0, sizeof(Shard));
    place(pane, piece->middle, shard->at, NULL);
    for (i = 0; i < piece->corners; i++)
    {
        place(pane, piece->outline[i], shard->corner[i], shard->texcoord[i]);
        vec3_add_scaled(shard->corner[i], shard->at, -1.0f);
        craze_at(piece, piece->outline[i], shard->craze[i]);
    }

    reach = reach_from(piece, blow, away);
    reach = MAX(reach, 1.0f);
    push = lerp(PUSH_NEAR, PUSH_FAR, CLAMP(reach / PUSH_REACH, 0.0f, 1.0f)) *
           (1.0f - (port_random_unit() * PUSH_SPREAD));
    scatter = SCATTER * port_random_unit();
    vec3_add_scaled(shard->velocity, pane->out, push * blow->side);
    vec3_add_scaled(shard->velocity, pane->along, (away[0] / reach) * scatter);
    shard->velocity[2] += (away[1] / reach) * scatter;

    for (i = 0; i < 3; i++)
        shard->axis[i] = random_spread(1.0f);
    vec3_scale(shard->axis, 1.0f / MAX(vec3_length(shard->axis), 0.01f));
    shard->spin = random_spread(SPIN_RADIANS);
    shard->hang = (s16)hang;
    shard->crazed = crazed;

    colour_at(pane, piece, piece->middle[0] / pane->width, shard->colour);
    shard->alpha = alpha_of(pane);
    shard->pal = wall->pal;
    shard->shade = wall->shade;
    shard->tile = getTileId(wall->overpicnum);
    shard->sector = wall->sectnum;
    shard->corners = piece->corners;
    shard->used = true;
}

static void knock(Pane *pane, const Blow *blow)
{
    Piece *nearest = NULL;
    f32 nearestReach = 0.0f;
    f32 away[2];
    s32 i;

    for (i = 0; i < pane->count; i++)
    {
        Piece *piece = &pane->pieces[i];
        f32 reach;

        if (piece->gone)
            continue;
        reach = reach_from(piece, blow, away);
        if ((nearest == NULL) || (reach < nearestReach))
        {
            nearest = piece;
            nearestReach = reach;
        }
        if (reach < HOLE_RADIUS)
            drop(pane, piece, blow, 0, false);
    }
    if ((nearest != NULL) && !nearest->gone)
        drop(pane, nearest, blow, 0, false);
}

/* a piece hangs from the frame, which the outermost ring touches, or from a neighbour that hangs. The rest fall */
static void drop_loose(Pane *pane, const Blow *blow)
{
    bool held[PIECE_MAX] = { false };
    s32 rays = pane->count / RINGS;
    bool spreading = true;
    s32 i;

    while (spreading)
    {
        spreading = false;
        for (i = 0; i < pane->count; i++)
        {
            s32 ray = i / RINGS;
            s32 ring = i % RINGS;

            if (pane->pieces[i].gone || held[i])
                continue;
            if ((ring == (RINGS - 1)) || held[i + 1] || ((ring > 0) && held[i - 1]) ||
                held[(((ray + 1) % rays) * RINGS) + ring] || held[(((ray + rays - 1) % rays) * RINGS) + ring])
            {
                held[i] = true;
                spreading = true;
            }
        }
    }
    for (i = 0; i < pane->count; i++)
        if (!pane->pieces[i].gone && !held[i])
            drop(pane, &pane->pieces[i], blow, 0, false);
}

/* the game places a sound by a sprite, which it only reads as the sound starts */
static void play_at(const Pane *pane, const Blow *blow, u16 sound)
{
    f32 at[3];
    s16 soundSprite;

    place(pane, blow->at, at, NULL);
    soundSprite = spawnSprite((s32)at[0], (s32)at[1], (s32)at[2] * HEIGHT_PER_LENGTH, gpWall[pane->wall].sectnum,
                              STAT_SHARD);
    if (soundSprite == -1)
        return;
    playSfxAtSprite(sound + port_random_below(SOUND_BREAK_COUNT), soundSprite);
    deleteSprite(soundSprite);
}

static u16 break_sound(const Pane *pane)
{
    const f32 *top = pane->corner[FIRST_TOP];
    const f32 *bottom = pane->corner[SECOND_BOTTOM];
    s32 size = approxDistance3d((s32)top[0], (s32)top[1], (s32)top[2], (s32)bottom[0], (s32)bottom[1], (s32)bottom[2]);

    return (size < SIZE_MEDIUM) ? SOUND_BREAK_SMALL : ((size < SIZE_LARGE) ? SOUND_BREAK_MEDIUM : SOUND_BREAK_LARGE);
}

/* the mirror glass takes its picture from which way each corner faces, as the game leans the corners of a whole pane */
static void face_mirror(const Pane *pane, u16 wall, const Piece *piece, f32 across, f32 down, Vtx *vertex)
{
    const WallType *first = &gpWall[wall];
    const WallType *second = &gpWall[first->point2];
    f32 along = (wall == pane->wall) ? across : (1.0f - across);
    f32 angle = (f32)getAngle(second->x - first->x, second->y - first->y) + (ANGLE_FULL_TURN / 4.0f) +
                lerp(-MIRROR_TURN, MIRROR_TURN, along) + (piece->facet[0] * FACET_TURN);
    f32 facing[3] = { cosf((angle * 2.0f * PI) / ANGLE_FULL_TURN) * NORMAL_LENGTH,
                      sinf((angle * 2.0f * PI) / ANGLE_FULL_TURN) * NORMAL_LENGTH,
                      (MIRROR_LEAN * (1.0f - (2.0f * down)) * (1.0f - (2.0f * along))) +
                          (piece->facet[1] * FACET_LEAN) };
    s32 axis;

    vec3_scale(facing, NORMAL_LENGTH / vec3_length(facing));
    for (axis = 0; axis < 3; axis++)
        vertex->n.n[axis] = (s8)lroundf(facing[axis]);
}

static void fill_vertex(const Pane *pane, u16 wall, const Piece *piece, const f32 on[2], Vtx *vertex)
{
    f32 across = on[0] / pane->width;
    f32 at[3];
    u8 colour[3];

    memset(vertex, 0, sizeof(Vtx));
    place(pane, on, at, vertex->v.tc);
    vertex->v.ob[0] = (s16)lroundf(at[0] / LENGTH_PER_VERTEX);
    vertex->v.ob[1] = (s16)lroundf(at[1] / LENGTH_PER_VERTEX);
    vertex->v.ob[2] = (s16)lroundf(at[2] / LENGTH_PER_VERTEX);
    if (gpWall[wall].overpicnum == TILE_MIRROR_GLASS)
        face_mirror(pane, wall, piece, across, on[1] / pane->height, vertex);
    else
    {
        colour_at(pane, piece, across, colour);
        vertex->v.cn[0] = (u8)CLAMP_MAX(colour[0] + gShadeRed, 255);
        vertex->v.cn[1] = (u8)CLAMP_MAX(colour[1] + gShadeGreen, 255);
        vertex->v.cn[2] = (u8)CLAMP_MAX(colour[2] + gShadeBlue, 255);
    }
    vertex->v.cn[3] = alpha_of(pane);
}

static void draw_pieces(const Pane *pane, u16 wall)
{
    Gfx *load = NULL;
    Vtx *first = gpVertexN64;
    s32 loaded = 0;
    s32 i, corner;

    for (i = 0; i < pane->count; i++)
    {
        const Piece *piece = &pane->pieces[i];

        if (piece->gone)
            continue;
        if ((load == NULL) || ((loaded + piece->corners) > VERTEX_CACHE))
        {
            if (load != NULL)
                gSPVertex(load, first, loaded, 0);
            load = gpDisplayList++;
            first = gpVertexN64;
            loaded = 0;
        }
        for (corner = 0; corner < piece->corners; corner++)
            fill_vertex(pane, wall, piece, piece->outline[corner], gpVertexN64++);
        gSP1Triangle(gpDisplayList++, loaded, loaded + 1, loaded + 2, 0);
        if (piece->corners == CORNERS)
            gSP1Triangle(gpDisplayList++, loaded, loaded + 2, loaded + 3, 0);
        loaded += piece->corners;
    }
    if (load != NULL)
        gSPVertex(load, first, loaded, 0);
}

static void fly(const Shard *shard, f32 ticks, f32 at[3])
{
    memcpy(at, shard->at, sizeof(shard->at));
    vec3_add_scaled(at, shard->velocity, ticks);
    at[2] += GRAVITY * ticks * ticks * 0.5f;
}

/* a corner past a ledge would hang in the air or sink into a step */
static bool lies_level(const Shard *shard)
{
    s32 i;

    for (i = 0; i < shard->corners; i++)
    {
        s32 x = (s32)shard->corner[i][0];
        s32 y = (s32)shard->corner[i][1];
        s16 sector = shard->sector;

        updateSector(x, y, &sector);
        if ((sector < 0) || (abs(getFlorzOfSlope(sector, x, y) - getFlorzOfSlope(shard->sector, x, y)) > REST_STEP))
            return false;
    }
    return true;
}

static void land(Shard *shard, const f32 at[3])
{
    f32 widest = 0.0f;
    f32 along[2] = { 1.0f, 0.0f };
    f32 yaw = port_random_unit() * 2.0f * PI;
    f32 c = cosf(yaw);
    f32 s = sinf(yaw);
    s32 i, tries;

    for (i = 0; i < shard->corners; i++)
    {
        f32 reach = sqrtf((shard->corner[i][0] * shard->corner[i][0]) + (shard->corner[i][1] * shard->corner[i][1]));

        if (reach > widest)
        {
            widest = reach;
            along[0] = shard->corner[i][0] / reach;
            along[1] = shard->corner[i][1] / reach;
        }
    }
    for (i = 0; i < shard->corners; i++)
    {
        f32 across = ((shard->corner[i][0] * along[0]) + (shard->corner[i][1] * along[1])) * REST_SCALE;
        f32 down = shard->corner[i][2] * REST_SCALE;
        f32 flat[2] = { (along[0] * across) - (along[1] * down), (along[1] * across) + (along[0] * down) };

        shard->corner[i][0] = at[0] + (flat[0] * c) - (flat[1] * s);
        shard->corner[i][1] = at[1] + (flat[0] * s) + (flat[1] * c);
        shard->corner[i][2] = 0.0f;
    }
    memcpy(shard->at, at, sizeof(shard->at));
    for (tries = 0; (tries < REST_TRIES) && !lies_level(shard); tries++)
        for (i = 0; i < shard->corners; i++)
        {
            shard->corner[i][0] = (shard->corner[i][0] + at[0]) * 0.5f;
            shard->corner[i][1] = (shard->corner[i][1] + at[1]) * 0.5f;
        }
    shard->resting = true;
    shard->landingOrder = sNextLandingOrder++;
}

static void turn(const Shard *shard, f32 ticks, const f32 at[3], Matrix4f turned)
{
    const f32 *axis = shard->axis;
    f32 c = cosf(shard->spin * ticks);
    f32 s = sinf(shard->spin * ticks);
    s32 row, column;

    memset(turned, 0, sizeof(Matrix4f));
    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++)
            turned[row][column] = ((1.0f - c) * axis[row] * axis[column]) + ((row == column) ? c : 0.0f);
    turned[0][1] += s * axis[2];
    turned[1][0] -= s * axis[2];
    turned[2][0] += s * axis[1];
    turned[0][2] -= s * axis[1];
    turned[1][2] += s * axis[0];
    turned[2][1] -= s * axis[0];
    for (row = 0; row < 3; row++)
    {
        vec3_scale(turned[row], DRAWN_PER_LENGTH);
        turned[3][row] = at[row] * DRAWN_PER_LENGTH;
    }
    turned[3][3] = 1.0f;
}

static void set_modes(void)
{
    gSPClearGeometryMode(gpDisplayList++, G_CULL_BOTH | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_LOD);
    gSPSetGeometryMode(gpDisplayList++, G_ZBUFFER | G_SHADE | G_FOG | G_SHADING_SMOOTH);
    gDPSetRenderMode(gpDisplayList++, G_RM_FOG_SHADE_A, G_RM_AA_ZB_XLU_SURF2);
    gDPSetCombineMode(gpDisplayList++, G_CC_LIT_TEXEL_ENV_FADE, G_CC_PASS2);
    gDPSetAlphaCompare(gpDisplayList++, G_AC_NONE);
    gDPSetTextureLUT(gpDisplayList++, G_TT_RGBA16);
    gSPTexture(gpDisplayList++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
}

static void draw_layer(const Shard *shard, const s16 texcoord[CORNERS][2], u8 alpha)
{
    s32 i;

    for (i = 0; i < shard->corners; i++)
    {
        Vtx *vertex = &gpVertexN64[i];
        const f32 *corner = shard->corner[i];

        memset(vertex, 0, sizeof(Vtx));
        if (shard->resting)
        {
            vertex->v.ob[0] = (s16)lroundf(corner[0] / LENGTH_PER_VERTEX);
            vertex->v.ob[1] = (s16)lroundf(corner[1] / LENGTH_PER_VERTEX);
            vertex->v.ob[2] = (s16)(lroundf((f32)getFlorzOfSlope(shard->sector, (s32)corner[0], (s32)corner[1]) /
                                            (HEIGHT_PER_LENGTH * LENGTH_PER_VERTEX)) -
                                    REST_LIFT);
        }
        else
        {
            vertex->v.ob[0] = (s16)lroundf(corner[0]);
            vertex->v.ob[1] = (s16)lroundf(corner[1]);
            vertex->v.ob[2] = (s16)lroundf(corner[2]);
        }
        vertex->v.tc[0] = texcoord[i][0];
        vertex->v.tc[1] = texcoord[i][1];
        vertex->v.cn[0] = (u8)CLAMP_MAX(shard->colour[0] + gShadeRed, 255);
        vertex->v.cn[1] = (u8)CLAMP_MAX(shard->colour[1] + gShadeGreen, 255);
        vertex->v.cn[2] = (u8)CLAMP_MAX(shard->colour[2] + gShadeBlue, 255);
        vertex->v.cn[3] = alpha;
    }
    gSPVertex(gpDisplayList++, gpVertexN64, shard->corners, 0);
    gSP1Triangle(gpDisplayList++, 0, 1, 2, 0);
    if (shard->corners == CORNERS)
        gSP1Triangle(gpDisplayList++, 0, 2, 3, 0);
    gpVertexN64 += shard->corners;
}

static void draw_shard(const Shard *shard, f32 ticks)
{
    Mtx *placed = &gpDynamic->mtx3[gModelMatrixCount++];
    Matrix4f turned;
    f32 at[3];

    fly(shard, ticks, at);
    turn(shard, ticks, at, turned);
    grMtxF2L(turned, placed);
    gSPMatrix(gpDisplayList++, OS_K0_TO_PHYSICAL(placed), G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    setPaletteShade(shard->pal, shard->shade);
    loadTileTexture(shard->tile);
    gDPSetEnvColor(gpDisplayList++, 0xFF, 0xFF, 0xFF, shard->alpha);
    draw_layer(shard, shard->texcoord, shard->alpha);
    if (shard->crazed)
    {
        load_craze();
        draw_layer(shard, shard->craze, CRAZE_ALPHA);
        unload_craze();
    }
    gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
}

/* Landed shards share one modelview matrix. Load the grain texture once for the second pass. */
static void draw_resting(void)
{
    Mtx *placed = &gpDynamic->mtx3[gModelMatrixCount++];
    Matrix4f scaled;
    s32 i;

    memset(scaled, 0, sizeof(scaled));
    for (i = 0; i < 3; i++)
        scaled[i][i] = DRAWN_PER_LENGTH * LENGTH_PER_VERTEX;
    scaled[3][3] = 1.0f;
    grMtxF2L(scaled, placed);
    gSPMatrix(gpDisplayList++, OS_K0_TO_PHYSICAL(placed), G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    decal_set_mode(true);
    for (i = 0; i < SHARD_MAX; i++)
    {
        const Shard *shard = &sShards[i];

        if (!shard->used || !shard->resting)
            continue;
        setPaletteShade(shard->pal, shard->shade);
        loadTileTexture(shard->tile);
        gDPSetEnvColor(gpDisplayList++, 0xFF, 0xFF, 0xFF, shard->alpha);
        draw_layer(shard, shard->texcoord, shard->alpha);
    }
    load_craze();
    for (i = 0; i < SHARD_MAX; i++)
    {
        const Shard *shard = &sShards[i];

        if (shard->used && shard->resting && shard->crazed)
            draw_layer(shard, shard->craze, CRAZE_ALPHA);
    }
    unload_craze();
    decal_set_mode(false);
    gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
}

void glass_load_map(void)
{
    memset(sPanes, 0, sizeof(sPanes));
    memset(sShards, 0, sizeof(sShards));
    sNextLandingOrder = 0;
}

static void shatter(Pane *pane, const Blow *blow)
{
    f32 away[2];
    s32 i;

    for (i = 0; i < pane->count; i++)
    {
        Piece *piece = &pane->pieces[i];

        if (!piece->gone)
            drop(pane, piece, blow, blow->shot ? (s32)(reach_from(piece, blow, away) / LENGTH_PER_HANG_TICK) : 0, true);
    }
    play_at(pane, blow, break_sound(pane));
    pane->used = false;
}

/* Return true only if enough glass remains to keep the wall in place. */
bool glass_strike(u16 wall)
{
    Pane *pane = pane_of(wall);
    Blow blow;

    if (pane == NULL)
    {
        pane = free_pane();
        if (pane == NULL)
            pane = &sSpare;
        if (!measure(wall, pane))
            return false;
    }
    aim(pane, wall, gShotHasHit != 0, &blow);
    if (!pane->used)
        fracture(pane, &blow);

    if (blow.shot && (pane != &sSpare))
    {
        knock(pane, &blow);
        drop_loose(pane, &blow);
        if (pane->lostArea < (pane->width * pane->height * FALL_AREA_FRACTION))
        {
            pane->used = true;
            play_at(pane, &blow, SOUND_BREAK_SMALL);
            return true;
        }
    }
    shatter(pane, &blow);
    return false;
}

void glass_pass_holes(s32 vx, s32 vy, s32 vz, s16 *sector, s16 *wall, s16 *sprite, s32 *x, s32 *y, s32 *z)
{
    s32 passes;

    for (passes = 0; configDnfGlass && (passes < PASS_MAX) && (*wall >= 0) && (*sector >= 0); passes++)
    {
        const Pane *pane = pane_of(*wall);
        WallType *struck = &gpWall[*wall];
        WallType *behind = &gpWall[(struck->nextwall >= 0) ? struck->nextwall : *wall];
        u16 struckStat = struck->cstat;
        u16 behindStat = behind->cstat;
        f32 on[2];

        if ((pane == NULL) || !locate(pane, *x, *y, *z, on) || has_glass_at(pane, on))
            return;
        struck->cstat &= ~WALLSTAT_SOLID;
        behind->cstat &= ~WALLSTAT_SOLID;
        hitScan(*x, *y, *z, *sector, vx, vy, vz, sector, wall, sprite, x, y, z, CLIPMASK_HITSCAN);
        struck->cstat = struckStat;
        behind->cstat = behindStat;
    }
}

s32 glass_clip_move(s32 *x, s32 *y, s32 *z, s16 *sector, s32 vx, s32 vy, s32 walldist, s32 ceildist, s32 flordist,
                    u32 cliptype)
{
    s32 fromX = *x;
    s32 fromY = *y;
    s32 fromZ = *z;
    s16 fromSector = *sector;
    s32 hit = clipMove(x, y, z, sector, vx, vy, walldist, ceildist, flordist, cliptype);

    while (configDnfGlass && (cliptype & CLIP_WALLS) && ((hit & CLIP_HIT_KIND) == CLIP_HIT_WALL))
    {
        u16 wall = hit & CLIP_HIT_INDEX;
        Pane *pane = pane_of(wall);
        WallType *struck;
        Blow blow;

        if (pane == NULL)
            break;
        struck = &gpWall[wall];
        aim(pane, wall, false, &blow);
        shatter(pane, &blow);
        struck->cstat &= ~(WALLSTAT_SOLID | WALLSTAT_MASKED);
        if (struck->nextwall >= 0)
            gpWall[struck->nextwall].cstat &= ~(WALLSTAT_SOLID | WALLSTAT_MASKED);
        *x = fromX;
        *y = fromY;
        *z = fromZ;
        *sector = fromSector;
        hit = clipMove(x, y, z, sector, vx, vy, walldist, ceildist, flordist, cliptype);
    }
    return hit;
}

void glass_tick(void)
{
    s32 i;

    for (i = 0; i < SHARD_MAX; i++)
    {
        Shard *shard = &sShards[i];
        f32 at[3];

        if (!shard->used)
            continue;
        if (shard->resting)
        {
            shard->used = configPersistentGibs;
            continue;
        }
        shard->age++;
        if (shard->age <= shard->hang)
            continue;
        fly(shard, (f32)(shard->age - shard->hang), at);
        updateSector((s32)at[0], (s32)at[1], &shard->sector);
        if ((shard->age > LIFE_TICKS) || (shard->sector < 0))
            shard->used = false;
        else if ((getFlorzOfSlope(shard->sector, (s32)at[0], (s32)at[1]) / HEIGHT_PER_LENGTH) < at[2])
        {
            if (configPersistentGibs && (SECTOR_LOTAG(&gpSector[shard->sector]) != SECTOR_WATER))
                land(shard, at);
            else
                shard->used = false;
        }
    }
}

/* Leave the same margin as the scene's pass checks. Both layers must fit before we start drawing. */
static bool has_room(s32 commands, s32 vertices)
{
    return (gDisplayListMaxSize - (gpDisplayList - gDisplayList[gGfxTaskIndex]) >= commands + 2048) &&
           (gVertexN64MaxSize - (gpVertexN64 - gVertexN64[gGfxTaskIndex]) >= vertices + 2048);
}

bool glass_draw_pane(u16 wall)
{
    const Pane *pane = configDnfGlass ? pane_of(wall) : NULL;
    const WallType *struck;

    if (pane == NULL)
        return false;
    /* Five mode commands, a palette and tile load, then at most a load and two triangles per piece. */
    if (!has_room(5 + 13 + 3 * pane->count, CORNERS * pane->count))
        return true;
    struck = &gpWall[pane->wall];
    gModelTintMode = 0;
    gMaskWallOpaque = 0;
    gDPSetAlphaCompare(gpDisplayList++, G_AC_NONE);
    gDPSetTextureLUT(gpDisplayList++, G_TT_RGBA16);
    gDPSetCombineMode(gpDisplayList++, G_CC_LIT_TEXEL_ENV_FADE, G_CC_PASS2);
    gDPSetRenderMode(gpDisplayList++, G_RM_FOG_SHADE_A, G_RM_AA_ZB_XLU_SURF2);
    gDPSetEnvColor(gpDisplayList++, 0xFF, 0xFF, 0xFF, alpha_of(pane));
    setPaletteShade(struck->pal, struck->shade);
    loadTileTexture(getTileId(struck->overpicnum));
    draw_pieces(pane, wall);
    gVertexNumber = 0;
    gLastPicnum = (u16)-1;
    return true;
}

void glass_draw(void)
{
    f32 blend = tickclock_get_blend();
    bool drawn = false;
    bool resting = false;
    s32 i;

    /* Per flying shard: matrix pair, tile and colour (14), craze (10), two layers (6).
       Resting shards share the matrix pair and craze. Allow for the mode and decal switches. */
    if (!has_room(7 + 2 + 32 * SHARD_MAX, 2 * CORNERS * SHARD_MAX))
        return;

    for (i = 0; (i < SHARD_MAX) && (gModelMatrixCount < MODEL_MTX_MAX); i++)
    {
        const Shard *shard = &sShards[i];

        if (!shard->used)
            continue;
        if (!drawn)
            set_modes();
        drawn = true;
        if (shard->resting)
            resting = true;
        else
            draw_shard(shard, MAX((f32)(shard->age - shard->hang - 1) + blend, 0.0f));
    }
    if (resting && (gModelMatrixCount < MODEL_MTX_MAX))
        draw_resting();
    if (drawn)
        gLastPicnum = (u16)-1;
}
