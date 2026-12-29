#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/41940.h"
#include "static/11B300.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "gibs.h"
#include "mathutil.h"
#include "player_state.h"
#include "port.h"
#include "port_random.h"
#include "mist.h"

#define CSTAT_PUFF    (CSTAT_PALETTE | CSTAT_CENTRED | CSTAT_FACING_SCREEN)
#define PUFF_PICTURES 4

#define CLIP_Z_ABOVE_FLOOR        0x1000
#define CLIP_HEADROOM             0x400
#define PUFF_CLIP_RADIUS_PER_SIZE 4 /* half the drawn radius, so a puff may reach halfway into a wall */
#define HEIGHT_PER_SIZE           0x40
#define PUFF_MAP_WIDTH_PER_SIZE   16
#define PUFF_SIZE_MIN             6
#define PUFF_SIZE_MAX             120
#define PUFFS_MIN                 3

#define AGE(spr)        SPRITE_XVEL(spr)
#define SPIN(spr)       SPRITE_YVEL(spr)
#define DRIFT_REMAINING(spr) SPRITE_ZVEL(spr)
#define LIFE(spr)       ((spr)->lotag)
#define HOVER(spr)      ((spr)->hitag)
#define SIZE_FULL(spr)  SPRITE_SHADE(spr)

#define TINT_MAROON ARRAY_COUNT(gAlphaPalette)

typedef struct {
    s16 stat;
    s32 puffs;
    s32 fullWidth;
    s32 puffWidthPercent;
    s32 driftPercent;
    s32 driftMinPercent;
    s32 hoverPercent;
    s32 middleAboveStart;
    s32 driftDivisorPerTick;
    s32 hoverDivisorPerTick;
    s32 spinMax;
    s32 sizeStart;
    s32 growTicks;
    s32 opacityMax;
    s32 fadeInTicks;
    s32 fadeOutTicks;
} Style;

static const s16 sPalettes[] = { [MIST_GREEN] = PALETTE_GAS_GREEN, [MIST_MAROON] = TINT_MAROON };

static AlphaPalette sTints[TINT_MAROON + 1] = {
    [TINT_MAROON] = { { 0x78, 0x06, 0x10 }, { 0x38, 0x00, 0x08 } },
};

static const Style sStyles[] = {
    [MIST_CREEPING] = {
        .stat = STAT_MIST_CREEPING,
        .puffs = 12,
        .fullWidth = 4096,
        .puffWidthPercent = 22,
        .driftPercent = 44,
        .driftMinPercent = 5,
        .hoverPercent = 9,
        .middleAboveStart = 0x1600,
        .driftDivisorPerTick = 10,
        .hoverDivisorPerTick = 4,
        .spinMax = 24,
        .sizeStart = 8,
        .growTicks = 56,
        .opacityMax = 72,
        .fadeInTicks = 10,
        .fadeOutTicks = 45,
    },
    [MIST_BURSTING] = {
        .stat = STAT_MIST_BURSTING,
        .puffs = 18,
        .fullWidth = 768,
        .puffWidthPercent = 50,
        .driftPercent = 25,
        .driftMinPercent = 6,
        .hoverPercent = 25,
        .middleAboveStart = 0,
        .driftDivisorPerTick = 3,
        .hoverDivisorPerTick = 2,
        .spinMax = 40,
        .sizeStart = 6,
        .growTicks = 11,
        .opacityMax = 235,
        .fadeInTicks = 2,
        .fadeOutTicks = 26,
    },
};

/* Saves retain the palette pointer. Populate its target before a save can be loaded. */
void mist_init(void)
{
    memcpy(sTints, gpAlphaPalette, sizeof(gAlphaPalette));
    gpAlphaPalette = sTints;
}

static s32 puff_count(const Style *style, s32 width)
{
    f32 share = MIN((f32)width / style->fullWidth, 1.0f);

    return MAX((s32)(style->puffs * share * share * share), PUFFS_MIN);
}

static void drift(const Style *style, s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];
    s32 step = DRIFT_REMAINING(spr) / style->driftDivisorPerTick;
    s16 sector = spr->sectnum;
    s32 z;

    if ((step == 0) || (sector < 0))
        return;

    z = getFlorzOfSlope(sector, spr->x, spr->y) - CLIP_Z_ABOVE_FLOOR;
    clipMove(&spr->x, &spr->y, &z, &sector, step * table_cos(spr->ang), step * table_sin(spr->ang),
             SIZE_FULL(spr) * PUFF_CLIP_RADIUS_PER_SIZE, CLIP_HEADROOM, CLIP_HEADROOM, CLIP_WALLS);
    sprite_enter_sector(sprite, sector);
    DRIFT_REMAINING(spr) -= step;
}

static void hover(const Style *style, SpriteType *spr)
{
    s32 z, ceilz, florz;

    if (spr->sectnum < 0)
        return;

    getzsOfSlope(spr->sectnum, spr->x, spr->y, &ceilz, &florz);
    z = florz - (spr->xrepeat * HEIGHT_PER_SIZE) - HOVER(spr);
    spr->z += (MAX(z, ceilz) - spr->z) / style->hoverDivisorPerTick;
}

static s32 opacity_of(const Style *style, const SpriteType *spr)
{
    s32 left = LIFE(spr) - AGE(spr);

    return (style->opacityMax * MIN(AGE(spr), style->fadeInTicks) * MIN(left, style->fadeOutTicks)) /
           (style->fadeInTicks * style->fadeOutTicks);
}

void mist_spawn(MistStyle which, MistColour colour, s32 x, s32 y, s32 z, s16 sector, s32 width, s32 ticks)
{
    const Style *style = &sStyles[which];
    s32 size = CLAMP(((width * style->puffWidthPercent) / 100) / PUFF_MAP_WIDTH_PER_SIZE, PUFF_SIZE_MIN, PUFF_SIZE_MAX);
    s32 driftMax = MAX((width * style->driftPercent) / 100, 1);
    s32 driftMin = (width * style->driftMinPercent) / 100;
    s32 hoverSpan = ((width * style->hoverPercent) / 100) * HEIGHT_PER_LENGTH;
    s32 middle, i;

    if ((sector < 0) || (ticks <= 0))
        return;

    middle = getFlorzOfSlope(sector, x, y) - z + style->middleAboveStart;
    for (i = puff_count(style, width); i > 0; i--)
    {
        s16 sprite = spawnSprite(x, y, z, sector, style->stat);
        SpriteType *spr;

        if (sprite == -1)
            break;

        spr = &gpSprite[sprite];
        spr->picnum = TILE_GAS_PUFF + port_random_below(PUFF_PICTURES);
        spr->cstat = CSTAT_PUFF;
        SPRITE_PAL(spr) = sPalettes[colour];
        spr->xrepeat = MIN(style->sizeStart, size);
        spr->yrepeat = spr->xrepeat;
        spr->ang = port_random() & ANGLE_MASK;
        AGE(spr) = 0;
        LIFE(spr) = ticks + style->fadeOutTicks;
        SIZE_FULL(spr) = (u8)size;
        DRIFT_REMAINING(spr) = port_random_between(driftMin, driftMax);
        HOVER(spr) = clamp_s16(MAX(middle + port_random_between(-hoverSpan, hoverSpan), 0));
        SPIN(spr) = port_random_between(-style->spinMax, style->spinMax);
        SPRITE_EXT_PITCH(&gSpriteExt[sprite]) = port_random() & ANGLE_MASK;
        SPRITE_EXT_FADE(&gSpriteExt[sprite]) = SPRITE_FADED;
    }
}

void mist_tick(void)
{
    s32 i, full;
    s16 sprite, next;

    for (i = 0; i < ARRAY_COUNT(sStyles); i++)
    {
        const Style *style = &sStyles[i];

        for (sprite = gHeadSpriteStat[style->stat]; sprite >= 0; sprite = next)
        {
            SpriteType *spr = &gpSprite[sprite];

            next = gNextSpriteStat[sprite];
            if (++AGE(spr) >= LIFE(spr))
            {
                deleteActor(sprite);
                continue;
            }

            drift(style, sprite);
            hover(style, spr);
            full = SIZE_FULL(spr);
            spr->xrepeat = MIN(MIN(style->sizeStart, full) + (AGE(spr) * MAX(full / style->growTicks, 1)), full);
            spr->yrepeat = spr->xrepeat;
            SPRITE_EXT_PITCH(&gSpriteExt[sprite]) -= SPIN(spr);
            SPRITE_EXT_FADE(&gSpriteExt[sprite]) = SPRITE_FADED - opacity_of(style, spr);
        }
    }
}
