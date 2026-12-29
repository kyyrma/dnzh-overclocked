#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/pragmas.h"

#include "bloodstains.h"
#include "configfile.h"
#include "framing.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gibs.h"
#include "mathutil.h"
#include "port_random.h"
#include "rigidbody.h"
#include "tickclock.h"
#include "vec3.h"
#include "pixelarc.h"

/* lengths are in drawing units: map x/4, y/4, z/64 */
#define QUAKE_UNIT                    3.5f /* one Quake unit in drawing units */
#define TRAIL_SPACING                 (3.0f * QUAKE_UNIT)
#define TRAIL_SCATTER                 (3.0f * QUAKE_UNIT)
#define TRAIL_PARTICLES_PER_TICK_MAX  24
#define PARTICLE_LIFE_TICKS           40
#define PARTICLE_FALL_DIVISOR         9.0f
#define PARTICLE_GRAVITY_PER_TICK     (RIGIDBODY_GIB_GRAVITY / PARTICLE_FALL_DIVISOR)
#define PARTICLE_PIXELS_AT_DISTANCE_1 (256.0f * QUAKE_UNIT)
#define PARTICLE_PIXELS_MIN           1
#define PARTICLE_PIXELS_MAX           3
#define PIXELS_PER_SCREEN_HEIGHT      480.0f
#define PARTICLES                     4096
#define HALF_BLOOD_SPACINGS           2
#define TICK_FRACTION_MAX             255

#define QUADS_PER_VERTEX_LOAD 8
#define COMMANDS_SPARE        2048
#define VERTICES_SPARE        2048
#define SHADES                4
#define DOT_TEXELS            4
#define DOT_SOLID_TEXELS      2
#define DOT_TEXEL_BITS        2 /* log2(DOT_TEXELS) */
#define VERTEX_PER_UNIT       2.0f
#define TEXCOORD_PER_TEXEL    32

/* project() keeps a particle a little past the screen's edge, and gives the depth in the N64's z-buffer scale */
#define CLIP_SLACK         1.1f
#define ZBUFFER_HALF_RANGE 511.0f
#define ZBUFFER_SUBUNITS   32.0f

#define SOLID 0xFF, 0xFF
#define CLEAR 0xFF, 0xFE

typedef struct {
    f32 pos[3];
    f32 speed[3];
    f32 gravity;
    s16 ticksLeft;
    u8 shade;
    u8 colour;
    u8 bornAtTickFraction;
    bool firstTick;
} Particle;

typedef struct {
    f32 prevPos[3];
    f32 flownSinceParticle;
    u32 tick;
} Trail;

/* RGBA5551, high byte first */
static const u8 sDot[DOT_TEXELS * DOT_TEXELS * 2] ALIGNED(8) = {
    CLEAR, CLEAR, CLEAR, CLEAR, CLEAR, SOLID, SOLID, CLEAR, CLEAR, SOLID, SOLID, CLEAR, CLEAR, CLEAR, CLEAR, CLEAR,
};

static const u8 sRed[SHADES][3] = { { 52, 4, 6 }, { 64, 5, 8 }, { 76, 7, 9 }, { 88, 9, 11 } };
static const u8 sGreen[SHADES][3] = { { 16, 52, 4 }, { 20, 64, 5 }, { 24, 76, 7 }, { 28, 88, 9 } };
static const u8 sYellow[SHADES][3] = { { 150, 128, 22 }, { 168, 146, 28 }, { 186, 164, 36 }, { 204, 182, 46 } };
static const u8 (*const sColours[])[3] = { [PIXELARC_RED] = sRed, [PIXELARC_GREEN] = sGreen,
                                            [PIXELARC_YELLOW] = sYellow };

static Particle sParticles[PARTICLES];
static s32 sNext, sParticleCount;
static Trail sTrails[MAXSPRITES];
static u32 sTick = 1;

static Particle *new_particle(const f32 pos[3], PixelarcColour colour, f32 tickFraction)
{
    Particle *particle = &sParticles[sNext];

    sNext = (sNext + 1) % PARTICLES;
    sParticleCount = MIN(sParticleCount + 1, PARTICLES);
    memcpy(particle->pos, pos, sizeof(particle->pos));
    memset(particle->speed, 0, sizeof(particle->speed));
    particle->gravity = PARTICLE_GRAVITY_PER_TICK;
    particle->ticksLeft = PARTICLE_LIFE_TICKS;
    particle->shade = (u8)port_random_below(SHADES);
    particle->colour = (u8)colour;
    particle->bornAtTickFraction = (u8)lroundf(tickFraction * TICK_FRACTION_MAX);
    particle->firstTick = true;
    return particle;
}

static void spawn_particle(const f32 pos[3], bool green, f32 tickFraction)
{
    f32 scattered[3];
    s32 axis;

    for (axis = 0; axis < 3; axis++)
    {
        f32 offset = ((port_random_byte() / (PORT_RANDOM_BYTE_MAX / 2.0f)) - 1.0f) * TRAIL_SCATTER;

        scattered[axis] = pos[axis] + offset;
    }
    new_particle(scattered, green ? PIXELARC_GREEN : PIXELARC_RED, tickFraction);
}

static void spawn_trail(s16 sprite, s32 spacingScale)
{
    const SpriteType *spr = &gpSprite[sprite];
    Trail *flown = &sTrails[sprite];
    f32 now[3] = { spr->x / XY_PER_UNIT, spr->y / XY_PER_UNIT, spr->z / HEIGHT_PER_UNIT };
    f32 step = TRAIL_SPACING * spacingScale;
    f32 way[3], length, along;
    bool green = bloodstains_is_gib_green(spr->picnum);
    s32 left = TRAIL_PARTICLES_PER_TICK_MAX;

    if (flown->tick != (sTick - 1))
        flown->flownSinceParticle = 0.0f;
    else
    {
        vec3_sub(now, flown->prevPos, way);
        length = vec3_length(way);

        for (along = step - flown->flownSinceParticle; (along <= length) && (left > 0); along += step, left--)
        {
            f32 share = along / length;
            f32 pos[3] = { flown->prevPos[0] + (way[0] * share), flown->prevPos[1] + (way[1] * share),
                           flown->prevPos[2] + (way[2] * share) };

            spawn_particle(pos, green, share);
        }
        flown->flownSinceParticle = (left > 0) ? (length - (along - step)) : 0.0f;
    }
    memcpy(flown->prevPos, now, sizeof(now));
    flown->tick = sTick;
}

static Particle *particle_at(s32 index)
{
    return &sParticles[(sNext - sParticleCount + index + PARTICLES) % PARTICLES];
}

static bool project(const f32 pos[3], s32 *quarterPixelX, s32 *quarterPixelY, f32 *depth, f32 *distance)
{
    f32 clip[4], x, y, z;

    framing_project_clip(gViewProjection, pos, clip);
    if (clip[3] <= 0.0f)
        return false;
    x = clip[0] / clip[3];
    y = clip[1] / clip[3];
    z = clip[2] / clip[3];
    if ((x < -CLIP_SLACK) || (x > CLIP_SLACK) || (y < -CLIP_SLACK) || (y > CLIP_SLACK) || (z < 0.0f) || (z > 1.0f))
        return false;

    *quarterPixelX = lroundf(((x * gViewportScaleX) + gViewportTransX) * RDP_SUBPIXELS);
    *quarterPixelY = lroundf(((-y * gViewportScaleY) + gViewportTransY) * RDP_SUBPIXELS);
    *depth = ((z * ZBUFFER_HALF_RANGE) + ZBUFFER_HALF_RANGE) * ZBUFFER_SUBUNITS;
    *distance = clip[3];
    return true;
}

void pixelarc_load_map(void)
{
    sParticleCount = 0;
    sTick++;
}

/* load_map leaves sTick above 1, so tick 0 is never the tick before */
void pixelarc_start_trail(s16 sprite)
{
    sTrails[sprite].tick = 0;
}

/* pos is where the particle is at the end of this tick, having left tickFraction into it */
void pixelarc_spawn_moving(const f32 pos[3], const f32 speed[3], f32 gravity, s16 lifeTicks, PixelarcColour colour,
                             f32 tickFraction)
{
    Particle *particle = new_particle(pos, colour, tickFraction);

    memcpy(particle->speed, speed, sizeof(particle->speed));
    particle->gravity = gravity;
    particle->ticksLeft = lifeTicks;
}

void pixelarc_tick(void)
{
    s32 i;
    s16 sprite;

    for (i = 0; i < sParticleCount; i++)
    {
        Particle *particle = particle_at(i);

        /* A short-lived drop can expire behind an older trail particle. */
        if (particle->ticksLeft <= 0)
            continue;
        particle->ticksLeft--;
        particle->firstTick = false;
        particle->speed[2] += particle->gravity;
        vec3_add_scaled(particle->pos, particle->speed, 1.0f);
    }
    while ((sParticleCount > 0) && (particle_at(0)->ticksLeft <= 0))
        sParticleCount--;

    if (configGibbing)
        for (i = 0; i < ARRAY_COUNT(gGibsInFlightStats); i++)
            for (sprite = gHeadSpriteStat[gGibsInFlightStats[i]]; sprite >= 0; sprite = gNextSpriteStat[sprite])
            {
                const SpriteType *spr = &gpSprite[sprite];
                const GibType *type = gibs_find_type(spr->picnum);

                if ((type != NULL) && (type->flags & GIBS_FLESH) && (spr->cstat & CSTAT_MODEL) &&
                    !(spr->cstat & CSTAT_INVISIBLE) && (spr->sectnum >= 0))
                    spawn_trail(sprite, (type->flags & GIBS_HALF_PIXEL_BLOOD) ? HALF_BLOOD_SPACINGS : 1);
            }
    sTick++;
}

/* screen-space quads at one depth each, as the game draws its sparks and snow (drawParticles) */
void pixelarc_draw(void)
{
    f32 blend = tickclock_get_blend();
    f32 pixel = (gViewportScaleY * 2.0f) / PIXELS_PER_SCREEN_HEIGHT;
    s32 tickFraction = lroundf(blend * TICK_FRACTION_MAX);
    s32 loaded = QUADS_PER_VERTEX_LOAD;
    s32 i;
    /* a filtered texture is read half a texel further along than an unfiltered one */
    s32 shift = configTextureFilter ? -(TEXCOORD_PER_TEXEL / 2) : 0;
    Gfx *load = NULL;

    if (sParticleCount == 0)
        return;

    gSPClearGeometryMode(gpDisplayList++, G_SHADE | G_CULL_BOTH | G_FOG | G_LIGHTING | G_TEXTURE_GEN |
                                              G_TEXTURE_GEN_LINEAR | G_LOD | G_SHADING_SMOOTH);
    gSPSetGeometryMode(gpDisplayList++, G_ZBUFFER);
    gDPSetRenderMode(gpDisplayList++, G_RM_ZB_CLD_SURF, G_RM_ZB_CLD_SURF2);
    gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEIDECALA_PRIM, G_CC_PASS2);
    gSPTexture(gpDisplayList++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureLUT(gpDisplayList++, G_TT_NONE);
    gDPSetTexturePersp(gpDisplayList++, G_TP_PERSP);
    gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
    gDPLoadTextureBlock(gpDisplayList++, sDot, G_IM_FMT_RGBA, G_IM_SIZ_16b, DOT_TEXELS, DOT_TEXELS, 0, G_TX_CLAMP,
                        G_TX_CLAMP, DOT_TEXEL_BITS, DOT_TEXEL_BITS, G_TX_NOLOD, G_TX_NOLOD);
    gDPSetDepthSource(gpDisplayList++, G_ZS_PRIM);

    for (i = 0; i < sParticleCount; i++)
    {
        const Particle *particle = particle_at(i);
        const u8 *colour = sColours[particle->colour][particle->shade];
        f32 pos[3], depth, distance, pixels;
        s32 x, y, half, corner, axis;

        if ((particle->ticksLeft <= 0) || (particle->firstTick && (particle->bornAtTickFraction > tickFraction)))
            continue;
        if (((gDisplayListMaxSize - (gpDisplayList - gDisplayList[gGfxTaskIndex])) < COMMANDS_SPARE) ||
            ((gVertexN64MaxSize - (gpVertexN64 - gVertexN64[gGfxTaskIndex])) < VERTICES_SPARE))
            break;

        for (axis = 0; axis < 3; axis++)
            pos[axis] = particle->pos[axis] - (particle->speed[axis] * (1.0f - blend));
        if (!project(pos, &x, &y, &depth, &distance))
            continue;

        pixels = CLAMP(floorf(PARTICLE_PIXELS_AT_DISTANCE_1 / distance), PARTICLE_PIXELS_MIN, PARTICLE_PIXELS_MAX);
        half = lroundf(pixels * pixel * (RDP_SUBPIXELS / 2.0f));
        half = CLAMP_MIN(half, 1) * (DOT_TEXELS / DOT_SOLID_TEXELS);

        if (loaded == QUADS_PER_VERTEX_LOAD)
        {
            load = gpDisplayList++;
            loaded = 0;
        }
        for (corner = 0; corner < 4; corner++)
        {
            Vtx *vertex = &gpVertexN64[corner];
            bool right = (corner == 0) || (corner == 3);
            bool top = (corner < 2);

            memset(vertex, 0, sizeof(*vertex));
            vertex->v.ob[0] = (s16)lroundf(pos[0] * VERTEX_PER_UNIT);
            vertex->v.ob[1] = (s16)lroundf(pos[1] * VERTEX_PER_UNIT);
            vertex->v.ob[2] = (s16)lroundf(pos[2] * VERTEX_PER_UNIT);
            vertex->v.tc[0] = (s16)((right ? (DOT_TEXELS * TEXCOORD_PER_TEXEL) : 0) + shift);
            vertex->v.tc[1] = (s16)((top ? 0 : (DOT_TEXELS * TEXCOORD_PER_TEXEL)) + shift);
            gSPModifyVertex(gpDisplayList++, (loaded * 4) + corner, G_MWO_POINT_XYSCREEN,
                            (((u32)(u16)(s16)(x + (right ? half : -half))) << 16) |
                                (u16)(s16)(y + (top ? -half : half)));
        }
        gDPSetPrimDepth(gpDisplayList++, depth, 0);
        gDPSetPrimColor(gpDisplayList++, 0, 0, colour[0], colour[1], colour[2], 0xFF);
        gSP2Triangles(gpDisplayList++, loaded * 4, (loaded * 4) + 1, (loaded * 4) + 2, 0, loaded * 4, (loaded * 4) + 2,
                      (loaded * 4) + 3, 0);
        loaded++;
        gpVertexN64 += 4;
        gSPVertex(load, gpVertexN64 - (loaded * 4), loaded * 4, 0);
    }

    gDPSetDepthSource(gpDisplayList++, G_ZS_PIXEL);
    /* the dot texture replaced the game's loaded tile */
    gLastPicnum = (u16)-1;
}
