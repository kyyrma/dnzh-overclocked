#include <math.h>
#include <stdio.h>

#include "common.h"
#include "code0/code0.h"

#include "blast.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gibcap.h"
#include "model.h"
#include "player_state.h"
#include "replacements.h"
#include "severedlimb.h"
#include "tickclock.h"
#include "use.h"
#include "weaponmodel.h"
#include "propmodel.h"

#define CLIP_NAME_LENGTH 64
#define CLIP_ON          "on"
#define CLIP_OFF         "off"
#define CLIP_RUNNING     "running"
#define CLIP_USE         "use"
#define CLIP_LOOP        "loop"

static s32 switch_clip(const Model *model, s16 sprite, s32 on, f32 *clipTicks, bool *looping)
{
    const char *suffix = model_get_clip_name(model, on) + (sizeof(CLIP_ON) - 1);
    char name[CLIP_NAME_LENGTH];
    s32 clip;
    f32 onTicks, runningTicks;

    if (!use_prop_is_on(sprite))
    {
        snprintf(name, sizeof(name), CLIP_OFF "%s", suffix);
        clip = model_find_clip(model, name);
        return (clip >= 0) ? clip : model_find_clip(model, CLIP_OFF);
    }
    onTicks = model_get_clip_ticks(model, on);
    if (*clipTicks < onTicks)
        return on;
    snprintf(name, sizeof(name), CLIP_RUNNING "%s", suffix);
    clip = model_find_clip(model, name);
    runningTicks = model_get_clip_ticks(model, clip);
    if (runningTicks <= 0.0f)
        return on;
    *clipTicks = fmodf(*clipTicks - onTicks, runningTicks);
    *looping = true;
    return clip;
}

static s32 used_clip(s16 sprite, const Model *model, f32 *clipTicks, bool *looping)
{
    s32 clip;
    f32 loopTicks;

    *clipTicks = 0.0f;
    *looping = false;
    if (model == NULL)
        return -1;
    if (use_get_prop_used_ticks(sprite, clipTicks))
    {
        s32 on = model_find_clip_variant(model, CLIP_ON, use_get_prop_switch_seed(sprite));

        if (on >= 0)
            return use_prop_was_switched_on(sprite) ? switch_clip(model, sprite, on, clipTicks, looping) : -1;
        clip = model_find_clip(model, CLIP_USE);
        if (clip >= 0)
            return clip;
    }

    clip = model_find_clip(model, CLIP_LOOP);
    loopTicks = model_get_clip_ticks(model, clip);
    if (loopTicks <= 0.0f)
        return -1;
    *clipTicks = fmodf((f32)gGameTicks + tickclock_get_blend(), loopTicks);
    *looping = true;
    return clip;
}

bool propmodel_is_playing(s16 sprite)
{
    f32 clipTicks;
    bool looping;
    const Model *model = replacements_get_prop(gpSprite[sprite].picnum);
    s32 clip = used_clip(sprite, model, &clipTicks, &looping);

    return (clip >= 0) && !looping && (clipTicks < model_get_clip_ticks(model, clip));
}

bool propmodel_draw(s16 picnum)
{
    f32 clipTicks;
    bool looping;
    s32 clip;
    Model *model;

    if (blast_draw(gDrawSpriteNum) || severedlimb_draw(gDrawSpriteNum))
        return true;

    /* Palette effects use the original four-bit indices for both intensity and alpha.
       An RGBA prop lacks those indices, and some effects switch to an animated mask. */
    if (gModelTintMode)
        return false;

    model = replacements_get_prop(picnum);
    clip = used_clip(gDrawSpriteNum, model, &clipTicks, &looping);
    if (model_draw(model, clip, clipTicks) || weaponmodel_draw_pickup(picnum))
        return true;
    gibcap_draw(picnum);
    return false;
}

bool propmodel_get_bounds(s16 picnum, f32 low[3], f32 high[3])
{
    const ModelInfo *original = prop_model(picnum);
    const Model *replaced = replacements_get_prop(picnum);

    if (replaced != NULL)
    {
        model_get_bounds(replaced, low, high);
        return true;
    }
    if (weaponmodel_get_pickup_bounds(picnum, low, high))
        return true;
    if (original == NULL)
        return false;

    low[0] = original->xmin;
    low[1] = original->ymin;
    low[2] = original->zmin;
    high[0] = original->xmax;
    high[1] = original->ymax;
    high[2] = original->zmax;
    return true;
}
