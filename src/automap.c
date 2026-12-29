#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/9410.h"
#include "code0/debug.h"
#include "code0/viewport.h"
#include "code0/code0.h"
#include "static/tileinfo.h"

#include "configfile.h"
#include "coop.h"
#include "draw2d.h"
#include "explored.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "player_state.h"
#include "port.h"
#include "smooth.h"
#include "automap.h"

#define ARROW_LINES    3
#define BACKDROP_QUADS 1
#define SHAPES_MAX     ((MAXWALLS + (MAXPLAYERS * ARROW_LINES) + BACKDROP_QUADS) * MAXPLAYERS)
#define FLOORS_MAX     8192
#define FLOOR_CORNERS  3
#define FAR_SCALE      160.0f
#define NEAR_SCALE     80.0f
#define LINE_WIDTH     0.55f
#define ARROW_LENGTH   11.0f
#define ARROW_BARB     5.0f
#define ARROW_BACK     4.0f
#define BACKDROP_ALPHA 150
#define FAINT_ALPHA    70
#define SOLID_ALPHA    0xFF

typedef enum { ZOOM_OFF, ZOOM_FAR, ZOOM_NEAR, ZOOM_COUNT } Zoom;
typedef enum { WALL_KIND_SOLID, WALL_KIND_STEP, WALL_KIND_DOOR, WALL_KIND_COUNT, WALL_KIND_HIDDEN = 0xFF } WallKind;
enum { OTHER_FLOOR, THIS_FLOOR, FLOOR_SIDES };

static const WallKind sDrawOrder[WALL_KIND_COUNT] = { WALL_KIND_STEP, WALL_KIND_DOOR, WALL_KIND_SOLID };

static const Color sColours[WALL_KIND_COUNT] = {
    [WALL_KIND_SOLID] = { 0xFF, 0xFF, 0xFF },
    [WALL_KIND_STEP] = { 0xC0, 0x30, 0x30 },
    [WALL_KIND_DOOR] = { 0xFF, 0x50, 0xFF },
};
static const Color sPlayerColour = { 0x40, 0xFF, 0x40 };
static const Color sFriendColour = { 0x40, 0xC0, 0xFF };
static const Color sBackdropColour = { 0, 0, 0 };

static Zoom sZoom[MAXPLAYERS];
static QuadCorners sShapes[SHAPES_MAX];
static s32 sShapeCount;
static TriangleCorners sFloors[FLOORS_MAX];
static s32 sFloorCount;
static u8 sWallKinds[MAXWALLS];
static u8 sWallOnFloor[BIT_BYTES(MAXWALLS)];
static s32 sKindCounts[FLOOR_SIDES][WALL_KIND_COUNT];
static f32 sWorldCentreX;
static f32 sWorldCentreY;
static f32 sAhead[2];
static f32 sScale;
static f32 sViewportCentreX;
static f32 sViewportCentreY;
static f32 sHalfWidth;
static f32 sHalfHeight;
static f32 sSqueeze;
static f32 sUnit;

static bool is_playing(s16 player)
{
    return player_is_in_live_play(player) && (PLAYER_SPRITE(&gPlayer[player]) >= 0);
}

bool automap_is_open(s16 player)
{
    return (configAutomap != AUTOMAP_OFF) && (sZoom[player] != ZOOM_OFF) && is_playing(player);
}

static bool is_shown(s16 sector)
{
    return (configAutomap == AUTOMAP_WHOLE) || explored_has_seen(sector);
}

static WallKind kind_of(s16 sector, s32 index)
{
    const WallType *wall = &gpWall[index];
    const SectorType *here;
    const SectorType *there;
    s16 both;

    if (wall->nextwall < 0)
        return is_shown(sector) ? WALL_KIND_SOLID : WALL_KIND_HIDDEN;
    if ((wall->nextwall < index) || (wall->nextsector < 0) || (!is_shown(sector) && !is_shown(wall->nextsector)))
        return WALL_KIND_HIDDEN;

    here = &gpSector[sector];
    there = &gpSector[wall->nextsector];
    both = wall->cstat | gpWall[wall->nextwall].cstat;
    if ((here->floorz == there->floorz) && (here->ceilingz == there->ceilingz) &&
        !(both & (WALLSTAT_MASKED | WALLSTAT_ONE_WAY)))
        return WALL_KIND_HIDDEN;
    return (both & CSTAT_BLOCKING) ? WALL_KIND_DOOR : WALL_KIND_STEP;
}

static bool on_floor_of(s16 sector, s32 feet)
{
    const SectorType *around = &gpSector[sector];

    return (feet >= around->ceilingz - STANDING_HEIGHT) && (feet <= around->floorz + STANDING_HEIGHT);
}

static void to_screen(f32 x, f32 y, f32 *screenX, f32 *screenY)
{
    f32 dx = x - sWorldCentreX;
    f32 dy = y - sWorldCentreY;

    *screenX = ((dy * sAhead[0]) - (dx * sAhead[1])) / sScale;
    *screenY = -((dx * sAhead[0]) + (dy * sAhead[1])) / sScale;
}

/* Liang-Barsky clipping. Keep the interval from entry to exit along the line. */
static bool clip(f32 *x0, f32 *y0, f32 *x1, f32 *y1)
{
    f32 dx = *x1 - *x0;
    f32 dy = *y1 - *y0;
    f32 from = 0.0f;
    f32 to = 1.0f;
    f32 edges[4][2] = {
        { -dx, *x0 + sHalfWidth },
        { dx, sHalfWidth - *x0 },
        { -dy, *y0 + sHalfHeight },
        { dy, sHalfHeight - *y0 },
    };
    s32 edge;

    for (edge = 0; edge < ARRAY_COUNT(edges); edge++)
    {
        f32 along = edges[edge][0];
        f32 room = edges[edge][1];

        if (along == 0.0f)
        {
            if (room < 0.0f)
                return false;
            continue;
        }
        if (along < 0.0f)
            from = MAX(from, room / along);
        else
            to = MIN(to, room / along);
    }
    if (from > to)
        return false;

    *x1 = *x0 + (dx * to);
    *y1 = *y0 + (dy * to);
    *x0 += dx * from;
    *y0 += dy * from;
    return true;
}

static bool line_shape(f32 *shape, f32 x0, f32 y0, f32 x1, f32 y1)
{
    f32 length, acrossX, acrossY;

    if (!clip(&x0, &y0, &x1, &y1))
        return false;

    length = sqrtf(((x1 - x0) * (x1 - x0)) + ((y1 - y0) * (y1 - y0)));
    if (length <= 0.0f)
        return false;

    acrossX = (-(y1 - y0) / length) * (LINE_WIDTH * 0.5f) * sUnit;
    acrossY = ((x1 - x0) / length) * (LINE_WIDTH * 0.5f) * sUnit;
    shape[0] = sViewportCentreX + ((x0 + acrossX) * sSqueeze);
    shape[1] = sViewportCentreY + y0 + acrossY;
    shape[2] = sViewportCentreX + ((x0 - acrossX) * sSqueeze);
    shape[3] = sViewportCentreY + y0 - acrossY;
    shape[4] = sViewportCentreX + ((x1 - acrossX) * sSqueeze);
    shape[5] = sViewportCentreY + y1 - acrossY;
    shape[6] = sViewportCentreX + ((x1 + acrossX) * sSqueeze);
    shape[7] = sViewportCentreY + y1 + acrossY;
    return true;
}

static void add_line(f32 x0, f32 y0, f32 x1, f32 y1)
{
    if ((sShapeCount < SHAPES_MAX) && line_shape(sShapes[sShapeCount], x0, y0, x1, y1))
        sShapeCount++;
}

static void flush_shapes(const Color *colour, u8 alpha, s32 from, s32 to)
{
    if (to == from)
        return;

    gDPSetPrimColor(gpDisplayList++, 0, 0, colour->r, colour->g, colour->b, alpha);
    draw2d_quads(sShapes + from, to - from);
}

static void classify_walls(s32 feet)
{
    s16 sector;
    s32 index;

    memset(sWallKinds, WALL_KIND_HIDDEN, sizeof(sWallKinds));
    memset(sWallOnFloor, 0, sizeof(sWallOnFloor));
    memset(sKindCounts, 0, sizeof(sKindCounts));
    for (sector = 0; sector < gNumSectors; sector++)
    {
        const SectorType *around = &gpSector[sector];
        bool onFloor = on_floor_of(sector, feet);

        for (index = around->wallptr; index < around->wallptr + around->wallnum; index++)
        {
            WallKind kind = kind_of(sector, index);

            if (kind == WALL_KIND_HIDDEN)
                continue;
            sWallKinds[index] = kind;
            sKindCounts[onFloor][kind]++;
            if (onFloor)
                bit_set(sWallOnFloor, index);
        }
    }
}

static void draw_walls(void)
{
    s32 starts[FLOOR_SIDES][WALL_KIND_COUNT];
    s32 ends[FLOOR_SIDES][WALL_KIND_COUNT];
    s32 from = sShapeCount;
    s32 onFloor, order, index;
    WallKind kind;

    for (onFloor = OTHER_FLOOR; onFloor < FLOOR_SIDES; onFloor++)
    {
        for (order = 0; order < WALL_KIND_COUNT; order++)
        {
            kind = sDrawOrder[order];
            starts[onFloor][kind] = sShapeCount;
            ends[onFloor][kind] = sShapeCount;
            sShapeCount += sKindCounts[onFloor][kind];
        }
    }
    if (sShapeCount > SHAPES_MAX)
    {
        sShapeCount = from;
        return;
    }

    for (index = 0; index < gNumWalls; index++)
    {
        const WallType *wall = &gpWall[index];
        const WallType *next = &gpWall[wall->point2];
        f32 x0, y0, x1, y1;

        kind = sWallKinds[index];
        if (kind == WALL_KIND_HIDDEN)
            continue;

        onFloor = bit_is_set(sWallOnFloor, index);
        to_screen(wall->x, wall->y, &x0, &y0);
        to_screen(next->x, next->y, &x1, &y1);
        if (line_shape(sShapes[ends[onFloor][kind]], x0, y0, x1, y1))
            ends[onFloor][kind]++;
    }

    for (onFloor = OTHER_FLOOR; onFloor < FLOOR_SIDES; onFloor++)
    {
        for (order = 0; order < WALL_KIND_COUNT; order++)
        {
            kind = sDrawOrder[order];
            flush_shapes(&sColours[kind], (onFloor == THIS_FLOOR) ? SOLID_ALPHA : FAINT_ALPHA, starts[onFloor][kind],
                         ends[onFloor][kind]);
        }
    }
}

static void floor_texture(s16 picnum, s16 *loaded)
{
    s16 tile = getTileId(picnum);
    u8 *texels;

    if (gpTileInfo[tile].picanm & PICANM_ANIMATION_MASK)
        tile += animateOffs(picnum, 0);
    if (tile == *loaded)
        return;

    *loaded = tile;
    texels = loadTile(tile);
    gDPLoadTLUT_pal16(gpDisplayList++, 0, texels);
    gDPLoadTextureBlock_4b(gpDisplayList++, texels + TILE_PALETTE_BYTES, G_IM_FMT_CI, gpTileInfo[tile].dimx,
                           gpTileInfo[tile].dimy, 0, 0, 0, tileMasks(tile), tileMaskt(tile), 0, 0);
}

static void draw_floors(s32 feet)
{
    s16 sector;
    s16 loaded = -1;

    if (configMapFloors == 0)
        return;

    gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEI_PRIM, G_CC_MODULATEI_PRIM);
    gDPSetTextureLUT(gpDisplayList++, G_TT_RGBA16);
    gDPSetPrimColor(gpDisplayList++, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF);
    gDPSetScissor(gpDisplayList++, G_SC_NON_INTERLACE, gViewportTransX - gViewportScaleX,
                  gViewportTransY - gViewportScaleY, gViewportTransX + gViewportScaleX,
                  gViewportTransY + gViewportScaleY);

    for (sector = 0; sector < gNumSectors; sector++)
    {
        const SectorType *around = &gpSector[sector];
        const Vertex *vertex = &gpSectorVertex[around->floorvtxptr];
        s32 from = sFloorCount;
        s32 triangle;
        s32 corner;

        if (!is_shown(sector) || !on_floor_of(sector, feet) || (around->floorstat & FLOORSTAT_SKY))
            continue;

        for (triangle = 0; (triangle < around->floorvtxnum) && (sFloorCount < FLOORS_MAX);
             triangle++, vertex += FLOOR_CORNERS)
        {
            f32 *shape = sFloors[sFloorCount];
            bool left = true;
            bool right = true;
            bool above = true;
            bool below = true;

            for (corner = 0; corner < FLOOR_CORNERS; corner++)
            {
                f32 x, y;

                to_screen(vertex[corner].v.ob[0] * WORLD_PER_MAP_XY, vertex[corner].v.ob[1] * WORLD_PER_MAP_XY, &x, &y);
                left &= (x < -sHalfWidth);
                right &= (x > sHalfWidth);
                above &= (y < -sHalfHeight);
                below &= (y > sHalfHeight);
                shape[(corner * 4) + 0] = sViewportCentreX + (x * sSqueeze);
                shape[(corner * 4) + 1] = sViewportCentreY + y;
                shape[(corner * 4) + 2] = vertex[corner].v.tc[0];
                shape[(corner * 4) + 3] = vertex[corner].v.tc[1];
            }
            if (!left && !right && !above && !below)
                sFloorCount++;
        }
        if (sFloorCount == from)
            continue;

        floor_texture(around->floorpicnum, &loaded);
        draw2d_triangles(sFloors + from, sFloorCount - from);
    }

    gLastPicnum = -1;
    gDPPipeSync(gpDisplayList++);
    gDPSetScissor(gpDisplayList++, G_SC_NON_INTERLACE, 0, 0, gScreenWidth, gScreenHeight);
    gDPSetTextureLUT(gpDisplayList++, G_TT_NONE);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
}

void automap_project(s32 x, s32 y, f32 *across, f32 *above)
{
    to_screen(x, y, across, above);
    *across /= sHalfWidth;
    *above /= -sHalfHeight;
}

static void draw_arrow(s16 player, const Color *colour)
{
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    f32 unit = sUnit;
    f32 turn = body->ang * RADIANS_PER_ANGLE;
    f32 aheadX = (sinf(turn) * sAhead[0]) - (cosf(turn) * sAhead[1]);
    f32 aheadY = -((cosf(turn) * sAhead[0]) + (sinf(turn) * sAhead[1]));
    s32 from = sShapeCount;
    f32 x, y, tipX, tipY, backX, backY;

    to_screen(body->x, body->y, &x, &y);
    tipX = x + (aheadX * ARROW_LENGTH * unit);
    tipY = y + (aheadY * ARROW_LENGTH * unit);
    backX = tipX - (aheadX * ARROW_BACK * unit);
    backY = tipY - (aheadY * ARROW_BACK * unit);
    add_line(x, y, tipX, tipY);
    add_line(tipX, tipY, backX - (aheadY * ARROW_BARB * unit), backY + (aheadX * ARROW_BARB * unit));
    add_line(tipX, tipY, backX + (aheadY * ARROW_BARB * unit), backY - (aheadX * ARROW_BARB * unit));
    flush_shapes(colour, SOLID_ALPHA, from, sShapeCount);
}

static void draw_backdrop(void)
{
    f32 *shape = sShapes[sShapeCount];
    s32 from = sShapeCount;

    if (sShapeCount >= SHAPES_MAX)
        return;

    shape[0] = sViewportCentreX - (sHalfWidth * sSqueeze);
    shape[1] = sViewportCentreY - sHalfHeight;
    shape[2] = sViewportCentreX + (sHalfWidth * sSqueeze);
    shape[3] = shape[1];
    shape[4] = shape[2];
    shape[5] = sViewportCentreY + sHalfHeight;
    shape[6] = shape[0];
    shape[7] = shape[5];
    sShapeCount++;
    flush_shapes(&sBackdropColour, BACKDROP_ALPHA, from, sShapeCount);
}

static void set_view(void)
{
    f32 yaw, pitch, turn;
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[gPlayerNum])];
    const PlayerView *view = &gPlayerCamera[gPlayerNum];

    smooth_view_fine(&yaw, &pitch);
    turn = ((VIEW_ANG(view) + VIEW_ANG_OFFSET(view) - ANGLE_QUARTER_TURN) + yaw) * RADIANS_PER_ANGLE;
    sAhead[0] = cosf(turn);
    sAhead[1] = sinf(turn);
    sWorldCentreX = body->x;
    sWorldCentreY = body->y;
    sSqueeze = ((f32)gScreenWidth / gScreenHeight) / ASPECT_RATIO;
    sViewportCentreX = gViewportTransX;
    sViewportCentreY = gViewportTransY;
    sHalfWidth = gViewportScaleX / sSqueeze;
    sHalfHeight = gViewportScaleY;
    sUnit = sqrtf(draw2d_hud_unit_y());
    sScale = ((sZoom[gPlayerNum] == ZOOM_NEAR) ? NEAR_SCALE : FAR_SCALE) / draw2d_hud_unit_y();
}

void automap_load_map(void)
{
    s16 player;

    for (player = 0; player < MAXPLAYERS; player++)
        sZoom[player] = ZOOM_OFF;
}

void automap_frame(void)
{
    s16 player;

    for (player = 0; player < gPlayerCount; player++)
    {
        bool pressed = input_player_pressed(player, ACT_MAP);
        bool shows = is_playing(player) && (configAutomap != AUTOMAP_OFF);

        if (!shows)
            sZoom[player] = ZOOM_OFF;
        else if (pressed)
            sZoom[player] = (sZoom[player] + 1) % ZOOM_COUNT;
    }
}

void automap_begin_draw(void)
{
    sShapeCount = 0;
    sFloorCount = 0;
}

void automap_draw(void)
{
    s32 feet;
    s16 other;

    set_view();
    feet = gpSprite[PLAYER_SPRITE(&gPlayer[gPlayerNum])].z;

    draw2d_begin_shapes();
    draw2d_side(SIDE_FILL);
    draw_backdrop();
    draw_floors(feet);
    classify_walls(feet);
    draw_walls();

    for (other = 0; other < gPlayerCount; other++)
        if ((other != gPlayerNum) && CAMPAIGN && !player_is_dead(&gPlayer[other]) &&
            (PLAYER_SPRITE(&gPlayer[other]) >= 0))
            draw_arrow(other, &sFriendColour);
    draw_arrow(gPlayerNum, &sPlayerColour);
    gDPPipeSync(gpDisplayList++);
}
