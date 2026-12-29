#include <math.h>
#include <stdlib.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/graphics.h"
#include "static/mapinfo.h"

#include "configfile.h"
#include "gfx_modes.h"
#include "image.h"
#include "mathutil.h"
#include "player_state.h"
#include "pose.h"
#include "skybox.h"
#include "skybox_asset.h"
#include "textures.h"

#define PANELS             16
#define ROWS               5
#define TEXCOORD_PER_TEXEL 32
#define JUMP_HEIGHT        0x4800 /* map Z units, a little over a full jump */
#define EASE_KEPT_PER_TICK 0.8f
#define EASE_TICKS_MAX     10.0f
#define G_CC_SKYBOX        TEXEL0, ENVIRONMENT, SHADE, ENVIRONMENT, TEXEL0, 0, SHADE, 0

static int sMap = -1;
static Picture sPicture;
static SkyboxLayout sLayout;
static SkyPanorama sPanorama;
static Vtx sRing[SKYBOX_MAX_WRAPS * (PANELS + 1) * ROWS];
static Vtx sWalls[SKYBOX_MAX_WRAPS][SKYBOX_MAX_TOWERS][2][2][3];
static Mtx sParallax[MAXPLAYERS], sRaised[MAXPLAYERS];

static void build_towers(f64 start, f32 unit)
{
    const f32 step = (2 * PI) / (SKYBOX_WIDTH * sLayout.wraps);
    const s32 scale = sPicture.height / SKYBOX_HEIGHT;

    for (s32 copy = 0; copy < sLayout.wraps; copy++)
        for (s32 i = 0; i < sLayout.count; i++)
        {
            const SkyboxTower *tower = &sLayout.towers[i];
            f32 angle = start + (copy * SKYBOX_WIDTH + tower->column) * step;
            f32 r = tower->radius * unit;
            f32 pixel = r * step;
            f32 yaw = tower->yaw * PI / 180;
            f32 height = tower->height + ((i + copy * 3) % 4 - 2) * sLayout.variation;
            height = fminf(SKYBOX_HEIGHT, fmaxf(1, height));
            const int u[] = { tower->left, tower->corner, tower->right };
            /* Reuse the same windows below the horizon to exclude adjoining rooftops. */
            const int t[] = { tower->top, tower->bottom, tower->top };
            const f32 z[] = { -height, 8, 92 };

            for (s32 side = 0; side < 2; side++)
                for (s32 edge = 0; edge < 2; edge++)
                {
                    /* The two inner edges share the same position, with a
                       separate tint on each wall to keep a sharp corner. */
                    f32 w = (side == edge) ? tower->width * pixel : 0;
                    f32 x = r + w * (side ? cosf(yaw) : sinf(yaw));
                    f32 y = w * (side ? sinf(yaw) : -cosf(yaw));
                    for (s32 j = 0; j < 3; j++)
                    {
                        Vtx *v = &sWalls[copy][i][side][edge][j];
                        v->v.ob[0] = x * cosf(angle) - y * sinf(angle);
                        v->v.ob[1] = x * sinf(angle) + y * cosf(angle);
                        v->v.ob[2] = z[j] * 16 * pixel;
                        v->v.tc[0] = (u[side + edge] * scale - edge) * TEXCOORD_PER_TEXEL;
                        v->v.tc[1] = t[j] * scale * TEXCOORD_PER_TEXEL;
                        v->v.cn[0] = v->v.cn[1] = v->v.cn[2] = side ? 172 : 246;
                        v->v.cn[3] = j == 2 ? 0 : 244;
                    }
                }
        }
}

static void load_skybox_matrix(Mtx *out, f32 matrix[4][4])
{
    /* A custom origin or lift can exceed the 16.16 translation range. */
    for (int i = 0; i < 3; i++)
        matrix[3][i] = fminf(32767, fmaxf(-32768, matrix[3][i]));
    grMtxF2L(matrix, out);
    gSPMatrix(gpDisplayList++, OS_K0_TO_PHYSICAL(out), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
}

/* A jump must not raise the skyline with it. Hold the height from the floor while a player is in the air,
   then ease to where they land. */
static f32 standing_height(void)
{
    static f32 heights[MAXPLAYERS], times[MAXPLAYERS];
    const Player *who = &gPlayer[gPlayerNum];
    f32 *height = &heights[gPlayerNum];
    const f32 time = gGameTicks + pose_get_blend();
    const f32 ticks = time - times[gPlayerNum];

    times[gPlayerNum] = time;
    if (player_is_watching_camera(who) || (ticks < 0.0f) || (ticks > EASE_TICKS_MAX))
        *height = gGlobalPosZ;
    *height = CLAMP(*height, gGlobalPosZ - JUMP_HEIGHT, gGlobalPosZ + JUMP_HEIGHT);
    if (player_is_on_floor(who) || player_is_on_ladder(who) || player_is_in_water(who))
        *height = lerp(gGlobalPosZ, *height, powf(EASE_KEPT_PER_TICK, ticks));
    else
        *height = fmaxf(*height, gGlobalPosZ);
    return *height;
}

/* Build Z increases downwards. Both layers share the optional height band. */
static void raise_skybox(void)
{
    const f32 height = standing_height();
    const f32 up = (height - sLayout.startZ) / (sLayout.fullZ - sLayout.startZ);
    const f32 down = (sLayout.endZ - height) / (sLayout.endZ - sLayout.fadeZ);
    const f32 lift = fminf(1, fmaxf(0, fminf(up, down)));
    f32 matrix[4][4];

    grMtxL2F(matrix, &gpDynamic->mtx4[gPlayerNum]);
    matrix[2][2] *= 1 + sLayout.stretch * lift;
    /* The fog cap must stay below the viewer, even at full lift. */
    const f32 bottom = sRing[ROWS - 1].v.ob[2] * matrix[2][2];
    matrix[3][2] -= fminf(sLayout.rise * lift * 0.5f, bottom - 1);
    load_skybox_matrix(&sRaised[gPlayerNum], matrix);
}

static void draw_towers(Mtx *base)
{
    const f32 travel = sLayout.travel;
    f32 matrix[4][4];
    grMtxL2F(matrix, base);
    matrix[3][0] -= (gGlobalPosX - sLayout.originX) * travel / 4;
    matrix[3][1] -= (gGlobalPosY - sLayout.originY) * travel / 4;
    matrix[3][2] -= (gGlobalPosZ - sLayout.originZ) * travel / 64;
    load_skybox_matrix(&sParallax[gPlayerNum], matrix);
    gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEIA, G_CC_PASS2);
    for (s32 copy = 0; copy < sLayout.wraps; copy++)
    {
        /* Two towers fit in the vertex cache. Each wall has two columns of three vertices. */
        for (s32 i = 0; i < sLayout.count; i += 2)
        {
            const s32 vertices = i + 1 < sLayout.count ? 24 : 12;
            gSPVertex(gpDisplayList++, sWalls[copy][i], vertices, 0);
            for (s32 a = 0; a < vertices; a += 6)
            {
                gSP2Triangles(gpDisplayList++, a, a + 3, a + 4, 0, a, a + 4, a + 1, 0);
                gSP2Triangles(gpDisplayList++, a + 1, a + 4, a + 5, 0, a + 1, a + 5, a + 2, 0);
            }
        }
    }
}

/* The cloud matrix follows the camera. It scales horizontal distances by 8 and
   vertical ones by 1/2. Keep the image proportions and fade out below the roofs. */
static void build_ring(void)
{
    /* Below the horizon the buildings disappear into the level fog. Close
       the bottom with the same fog so looking off a ledge never reveals sky. */
    static const struct {
        s16 row, height;
        u8 detail, alpha;
    } band[ROWS] = {
        { 0, -156, 255, 244 }, { 174, 18, 255, 220 }, { 212, 68, 153, 241 }, { 236, 148, 0, 255 }, { 236, 148, 0, 255 }
    };
    /* Each original 64x64 tile has its own pair of columns and starts at U=0.
       A picture spans all 16 panels before its texture coordinates restart. */
    const bool tiled = !sPicture.pixels;
    const s32 repeats = tiled ? PANELS : sLayout.wraps;
    const s32 panels = tiled ? 1 : PANELS;
    const s32 rows = tiled ? 2 : ROWS;
    const s32 total = repeats * panels;
    /* A single wrap needs a smaller mesh to keep heights within signed 16-bit vertices. */
    const f32 unit = repeats == 1 ? 0.5f : 1.0f;
    const f32 radius = 1024.0f * unit;
    const f64 start = tiled ? 0 : PI / 2 - (2 * PI / repeats) * sLayout.offset / SKYBOX_WIDTH;
    const f32 rowHeight = 16.0f * radius * (2 * PI) / (SKYBOX_WIDTH * repeats);
    const s32 scale = sPicture.height / SKYBOX_HEIGHT;
    Vtx *v = sRing;
    s32 copy, i, j;

    sPanorama.sections = repeats;
    sPanorama.panels = panels;
    sPanorama.rows = rows;
    sPanorama.vertices = sRing;
    if (!tiled && sLayout.count)
        build_towers(start, unit);
    for (copy = 0; copy < repeats; copy++)
        for (i = 0; i <= panels; i++)
        {
            s32 index = (copy * panels + i) % total;
            /* The original renderer truncates to whole degrees before converting to radians. */
            f32 angle = tiled ? DEG2RAD(360 * index / total) : start + index * (2 * PI / total);
            s16 x = cosf(angle) * radius;
            s16 y = sinf(angle) * radius;

            for (j = 0; j < rows; j++, v++)
            {
                v->v.ob[0] = (j == ROWS - 1) ? 0 : x;
                v->v.ob[1] = (j == ROWS - 1) ? 0 : y;
                if (tiled)
                {
                    /* Bottom first to retain the original diagonal and winding. */
                    v->v.ob[2] = j ? -0x2000 : 0;
                    v->v.tc[0] = i ? 0x7FF : 0;
                    v->v.tc[1] = j ? 0 : 0x7FF;
                    v->v.cn[0] = v->v.cn[1] = v->v.cn[2] = v->v.cn[3] = 255;
                    continue;
                }
                v->v.ob[2] = band[j].height * rowHeight;
                /* Centre the samples on the edges for bilinear filtering. */
                v->v.tc[0] = i * sPicture.width * TEXCOORD_PER_TEXEL / PANELS - TEXCOORD_PER_TEXEL / 2;
                v->v.tc[1] = band[j].row * scale * TEXCOORD_PER_TEXEL - TEXCOORD_PER_TEXEL / 2;
                v->v.cn[0] = v->v.cn[1] = v->v.cn[2] = sLayout.count ? band[j].detail * 4 / 5 : band[j].detail;
                v->v.cn[3] = band[j].alpha;
            }
        }
}

void skybox_reset(void)
{
    free((void *)sPicture.pixels);
    sPicture = (Picture){ 0 };
    sPanorama = (SkyPanorama){ 0 };
    sMap = -1;
}

const SkyPanorama *skybox_prepare(s16 firstTile)
{
    const int map = configUseReplacements && gMapNum >= 0 && gMapNum < TOTAL_MAP_COUNT ? gMapNum : -1;
    const Player *who = &gPlayer[gPlayerNum];

    /* ZERO's death is staged against the moon. Keep the pack cached for the next shot. */
    if (map == MAP_ZERO_HOUR && player_is_in_cutscene(who) &&
        gpSprite[player_camera_sprite(who)].hitag == CAMERA_HITAG_ZERO_DEATH)
        return NULL;

    /* Cache misses too. The pack manager invalidates the active slot on edits. */
    if (sMap != map)
    {
        skybox_reset();
        sMap = map;
        if (map != -1 && skybox_load(map, &sPicture, &sLayout))
        {
            textures_bleed_transparent((u8 *)sPicture.pixels, sPicture.width, sPicture.height);
            image_forget_texture(sPicture.pixels);
        }
    }
    if (!sPicture.pixels && firstTile == -1)
        return NULL;
    if (!sPanorama.vertices)
        build_ring();
    sPanorama.firstTile = sPicture.pixels ? -1 : firstTile;
    return &sPanorama;
}

void skybox_begin_picture(void)
{
    const FogColor *fog;

    /* Let the player's texture filter apply inside the filtered sky pass. */
    gfx_modes_set_filtered(false);
    fog = &gFog[gPlayerNum].color[0];
    gSPClearGeometryMode(gpDisplayList++, G_CULL_BOTH | G_FOG);
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetEnvColor(gpDisplayList++, fog->r, fog->g, fog->b, 255);
    gDPSetCombineMode(gpDisplayList++, G_CC_SKYBOX, G_CC_PASS2);
    gDPLoadTextureTile(gpDisplayList++, sPicture.pixels, G_IM_FMT_RGBA, G_IM_SIZ_32b, sPicture.width, sPicture.height,
                       0, 0, sPicture.width - 1, sPicture.height - 1, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
    gLastPicnum = (u16)-1;
    if (sLayout.stretch || sLayout.rise)
        raise_skybox();
}

void skybox_end_picture(void)
{
    const bool raised = sLayout.stretch || sLayout.rise;
    if (sLayout.count)
        draw_towers(raised ? &sRaised[gPlayerNum] : &gpDynamic->mtx4[gPlayerNum]);
    if (raised || sLayout.count)
        gSPMatrix(gpDisplayList++, OS_K0_TO_PHYSICAL(&gpDynamic->mtx4[gPlayerNum]),
                  G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gfx_modes_set_filtered(true);
}
