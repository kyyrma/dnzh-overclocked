#include <string.h>

#include "common.h"
#include "code0/8EFE0.h"
#include "code0/code0.h"
#include "code0/engine.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "lights.h"
#include "mathutil.h"
#include "model.h"
#include "port_random.h"
#include "replacements.h"
#include "blast.h"

/* the game draws a sprite as a model only when its picnum has one, so the blast borrows a prop's */
#define CARRIER_PICNUM 1919
#define FULL_SIZE      64
#define SMALL_SIZE     40
#define SMALL_PUFFS    8
/* the blast was modelled standing up in Blender, where the game stands a prop's model along its depth */
#define UPRIGHT_ROLL   0x600

#define AGE(spr)       SPRITE_XVEL(spr)
#define KIND(spr)      SPRITE_YVEL(spr)
#define FLASH_PART     "flash"

#define KIND_SPHERE    ARRAY_COUNT(sClips)
#define SPHERE_PICNUM  2134
#define SPHERE_START   8
#define SPHERE_GROWTH  6
#define SPHERE_SIZE    56
#define SPHERE_SPIN    16
#define SPHERE_FADE    16
#define FADE_GONE      256

static const u8 sHeat[] = { 90, 130, 160, 190, 200, 205, 210, 212, 210, 205, 200, 190, 160, 130, 90 };

static const struct {
    s32 effect;
    const char *clip;
    f32 fadeFrom;
} sClips[] = {
    { EFFECT_BLAST, "starburst", 0.68f },
    { EFFECT_FIRE_DOME, "fireball", 0.0f },
    { EFFECT_CAR_BLAST, "mushroom", 0.68f },
};

static f32 sFadeFrom;

static void colour_part(const char *name, f32 life)
{
    f32 at = CLAMP(life, 0.0f, 1.0f) * (ARRAY_COUNT(sHeat) - 1);
    s32 from = MIN((s32)at, (s32)ARRAY_COUNT(sHeat) - 2);
    s32 heat = (s32)(sHeat[from] + ((sHeat[from + 1] - sHeat[from]) * (at - from)));
    s32 alpha = (life <= sFadeFrom) ? 255 : (s32)(255.0f * (1.0f - life) / (1.0f - sFadeFrom));

    alpha = CLAMP(alpha, 0, 255);
    if ((name != NULL) && (strncmp(name, FLASH_PART, strlen(FLASH_PART)) == 0))
    {
        gDPSetPrimColor(gpDisplayList++, 0, 0, 255, 255, 255, alpha);
        gDPSetEnvColor(gpDisplayList++, 255, 255, 0, 0);
        return;
    }
    gDPSetPrimColor(gpDisplayList++, 0, 0, 255, heat, 0, alpha);
    gDPSetEnvColor(gpDisplayList++, heat, 0, 0, 0);
}

static void tick_sphere(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];

    spr->ang = (spr->ang + SPHERE_SPIN) & ANGLE_MASK;
    if (spr->xrepeat < SPHERE_SIZE)
    {
        spr->xrepeat = spr->yrepeat = spr->xrepeat + SPHERE_GROWTH;
        return;
    }
    SPRITE_EXT_FADE(&gSpriteExt[sprite]) += SPHERE_FADE;
    if (SPRITE_EXT_FADE(&gSpriteExt[sprite]) >= FADE_GONE)
        deleteSprite(sprite);
}

bool blast_swap_effect(s32 *effect, s32 *arg, s32 x, s32 y, s32 z)
{
    s32 kind = -1;
    s32 i;

    for (i = 0; configExplosions3d && (i < ARRAY_COUNT(sClips)); i++)
    {
        if (sClips[i].effect != *effect)
            continue;
        if (model_find_clip(replacements_get_special(SPECIAL_BLAST), sClips[i].clip) >= 0)
            kind = i;
    }
    if (kind < 0)
    {
        if (*effect == EFFECT_CAR_BLAST)
            *effect = EFFECT_BLAST;
        return true;
    }
    /* the game adds a second dome upside down in the air, and the model is whole already */
    if ((*effect == EFFECT_FIRE_DOME) && (*arg != 0))
        return false;

    lights_blast(*effect, x, y, z);
    *arg = (kind << 8) | (((*effect == EFFECT_BLAST) && (*arg <= SMALL_PUFFS)) ? SMALL_SIZE : FULL_SIZE);
    *effect = EFFECT_MODEL_BLAST;
    return true;
}

void blast_thunderstrike(s32 x, s32 y, s32 z, s16 sectnum)
{
    if (configOverclockedBmfDeath)
        spawnEffect(x, y, z, sectnum, EFFECT_MODEL_BLAST, KIND_SPHERE << 8);
}

void blast_start(s16 sprite, s32 arg)
{
    SpriteType *spr = &gpSprite[sprite];

    AGE(spr) = 0;
    KIND(spr) = arg >> 8;
    spr->cstat = CSTAT_MODEL | CSTAT_PALETTE;
    spr->ang = port_random() & ANGLE_MASK;
    if (KIND(spr) == KIND_SPHERE)
    {
        spr->picnum = SPHERE_PICNUM;
        spr->xrepeat = spr->yrepeat = SPHERE_START;
        SPRITE_PAL(spr) = PALETTE_GHOST;
        return;
    }
    spr->picnum = CARRIER_PICNUM;
    spr->xrepeat = spr->yrepeat = arg & 0xFF;
    SPRITE_EXT_ROLL(&gSpriteExt[sprite]) = UPRIGHT_ROLL;
}

void blast_tick(s16 sprite)
{
    SpriteType *spr = &gpSprite[sprite];
    const Model *model;
    s32 clip;

    if (KIND(spr) == KIND_SPHERE)
    {
        tick_sphere(sprite);
        return;
    }
    model = replacements_get_special(SPECIAL_BLAST);
    clip = model_find_clip(model, sClips[KIND(spr)].clip);
    AGE(spr)++;
    if ((clip < 0) || (AGE(spr) >= model_get_clip_ticks(model, clip)))
        deleteSprite(sprite);
}

f32 blast_dome_light(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Model *model;
    s32 kind = KIND(spr);
    f32 ticks;

    if ((kind < 0) || (kind >= ARRAY_COUNT(sClips)) || (sClips[kind].effect != EFFECT_FIRE_DOME))
        return 0.0f;
    model = replacements_get_special(SPECIAL_BLAST);
    ticks = model_get_clip_ticks(model, model_find_clip(model, sClips[kind].clip));
    return (ticks > AGE(spr)) ? 1.0f - (AGE(spr) / ticks) : 0.0f;
}

bool blast_draw(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    Model *model;

    if ((spr->statnum != STAT_EFFECT) || (SPRITE_OWNER(spr) != EFFECT_MODEL_BLAST) || (KIND(spr) == KIND_SPHERE))
        return false;
    model = replacements_get_special(SPECIAL_BLAST);
    sFadeFrom = sClips[KIND(spr)].fadeFrom;
    model_draw_parts(model, model_find_clip(model, sClips[KIND(spr)].clip), (f32)AGE(spr), colour_part);
    return true;
}
