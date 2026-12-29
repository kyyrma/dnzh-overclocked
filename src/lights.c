#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"
#include "code0/data/DA790.h"
#include "code0/FDE0.h"

#include "blast.h"
#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "limbs.h"
#include "mathutil.h"
#include "player_state.h"
#include "port.h"
#include "port_random.h"
#include "tickclock.h"
#include "vec3.h"
#include "lights.h"

#define FIREBALL_FADE_LEVELS 256.0f
#define COLOUR_PAIR_MAX      (2 * 255.0f) /* maximum sum of primary and env for one channel */

/* Heights use map Z units, radii use map X and Y units. */
#define MUZZLE_AHEAD            256
#define MUZZLE_HEIGHT           0x2800
#define MUZZLE_RADIUS           2600.0f
#define MUZZLE_INTENSITY        0.9f
#define MUZZLE_TICKS            4
#define BLAST_HEIGHT            0x1000
#define BLAST_RADIUS            5200.0f
#define BLAST_INTENSITY         2.0f
#define BLAST_TICKS             20
#define FIRE_HEIGHT             0x800
#define FIRE_RADIUS             3600.0f
#define FIRE_INTENSITY          1.2f
#define FIRE_TICKS              6
#define FIRE_FLICKER            0.35f
#define MERGE_RADIUS_SHARE      0.25f
#define SHOCK_HEIGHT            0x1800
#define SHOCK_RADIUS            2600.0f
#define SHOCK_INTENSITY         1.0f
#define SHOCK_INTENSITY_MIN     0.15f
#define SHOCK_TICKS             2
#define SHOCK_PULSES_PER_SECOND 4.0f
/* added to each colour channel of a shocked body, out of 255 */
#define SHOCK_BODY_GLOW         190.0f

typedef struct {
    f32 place[3];
    f32 radius;
    f32 colour[3];
    s32 age;
    s32 life;
} PointLight;

static const f32 sBlastColour[3] = { 1.0f, 0.62f, 0.25f };
static const f32 sFireColour[3] = { 1.0f, 0.55f, 0.18f };
static const f32 sShockColour[3] = { 0.55f, 0.75f, 1.0f };

static Skeleton *const sRedEyed[] = {
    &gEnforcerActor,      &gEnforcerCaptainActor, &gBattleEnforcerActor, &gPigCopActor,  &gCowboyGruntActor,
    &gSavageGruntActor,   &gCapitalistPigActor,   &gSoldierGruntActor,   &gRoadHogActor, &gWarPigActor,
};

static PointLight sLights[LIGHTS_MAX];
static bool sEyesGlowing;

static f32 life_left(const PointLight *light, f32 blend)
{
    return 1.0f - ((light->age + blend) / light->life);
}

static f32 strength(const PointLight *light)
{
    return (light->colour[0] + light->colour[1] + light->colour[2]) * life_left(light, 0.0f);
}

static PointLight *same_light(const f32 *place, f32 radius)
{
    s32 i;

    for (i = 0; i < LIGHTS_MAX; i++)
    {
        PointLight *light = &sLights[i];
        f32 apart[3];

        vec3_sub(light->place, place, apart);
        if ((light->life != 0) && (light->radius == radius) &&
            (vec3_dot(apart, apart) < ((radius * MERGE_RADIUS_SHARE) * (radius * MERGE_RADIUS_SHARE))))
            return light;
    }
    return NULL;
}

static void add_light(s32 x, s32 y, s32 z, f32 radius, const f32 *colour, f32 intensity, s32 life)
{
    f32 place[3] = { x / XY_PER_UNIT, y / XY_PER_UNIT, z / HEIGHT_PER_UNIT };
    PointLight *light = same_light(place, radius / XY_PER_UNIT);
    f32 kept = (light != NULL) ? life_left(light, 0.0f) : 0.0f;
    s32 i;

    for (i = 0; (light == NULL) && (i < LIGHTS_MAX); i++)
        if (sLights[i].life == 0)
            light = &sLights[i];

    if (light == NULL)
    {
        light = &sLights[0];
        for (i = 1; i < LIGHTS_MAX; i++)
            if (strength(&sLights[i]) < strength(light))
                light = &sLights[i];
        kept = 0.0f;
    }

    memcpy(light->place, place, sizeof(place));
    light->radius = radius / XY_PER_UNIT;
    for (i = 0; i < 3; i++)
        light->colour[i] = MAX(colour[i] * intensity, light->colour[i] * kept);
    light->age = 0;
    light->life = life;
}

static void light_gunfire(void)
{
    s32 i;

    for (i = 0; i < MAXSPRITES; i++)
    {
        const SpriteType *spr = &gpSprite[i];
        const Actor *actor = sprite_actor(i);
        const AlphaPalette *tint;
        f32 colour[3];
        s16 flashColour;

        if ((actor == NULL) || sprite_is_free(spr))
            continue;
        if (!(actor->flag & ACTOR_MUZZLE_LIGHT) || (ACTOR_WEAPON(actor) >= ARRAY_COUNT(gWeaponFlashPalette)))
            continue;

        flashColour = gWeaponFlashPalette[ACTOR_WEAPON(actor)];
        if (flashColour == FLASH_PALETTE_NONE)
            continue;

        tint = &gpAlphaPalette[flashColour];
        colour[0] = (tint->primary.r + tint->env.r) / COLOUR_PAIR_MAX;
        colour[1] = (tint->primary.g + tint->env.g) / COLOUR_PAIR_MAX;
        colour[2] = (tint->primary.b + tint->env.b) / COLOUR_PAIR_MAX;
        add_light(spr->x + ((MUZZLE_AHEAD * table_cos(spr->ang)) >> SINE_SHIFT),
                  spr->y + ((MUZZLE_AHEAD * table_sin(spr->ang)) >> SINE_SHIFT), spr->z - MUZZLE_HEIGHT, MUZZLE_RADIUS,
                  colour, MUZZLE_INTENSITY, MUZZLE_TICKS);
    }
}

static void light_flame(const SpriteType *spr)
{
    add_light(spr->x, spr->y, spr->z - FIRE_HEIGHT, FIRE_RADIUS, sFireColour,
              FIRE_INTENSITY * (1.0f - (FIRE_FLICKER * port_random_unit())), FIRE_TICKS);
}

static void light_fires(void)
{
    s16 i;

    for (i = gHeadSpriteStat[STAT_GIBS]; i >= 0; i = gNextSpriteStat[i])
        if (gpSprite[i].picnum == GIB_FIRE)
            light_flame(&gpSprite[i]);

    for (i = gHeadSpriteStat[STAT_EFFECT]; i >= 0; i = gNextSpriteStat[i])
    {
        const SpriteType *spr = &gpSprite[i];
        f32 intensity = 0.0f;

        if ((SPRITE_OWNER(spr) == EFFECT_FLAME) || (SPRITE_OWNER(spr) == EFFECT_FLAME_TRAIL))
            light_flame(spr);
        else if ((SPRITE_OWNER(spr) == EFFECT_FIREBALL) || (SPRITE_OWNER(spr) == EFFECT_FIRE_DOME))
            intensity = 1.0f - (SPRITE_EXT_FADE(&gSpriteExt[i]) / FIREBALL_FADE_LEVELS);
        else if (SPRITE_OWNER(spr) == EFFECT_MODEL_BLAST)
            intensity = blast_dome_light(i);
        if (intensity > 0.0f)
            add_light(spr->x, spr->y, spr->z - BLAST_HEIGHT, BLAST_RADIUS, sBlastColour, BLAST_INTENSITY * intensity,
                      BLAST_TICKS);
    }
}

static bool is_shocked(s16 sprite)
{
    const Actor *actor = sprite_actor(sprite);

    return (actor != NULL) && (ACTOR_ANIMATION_ID(actor) == ANIMATION_SHOCKED);
}

static f32 shock_pulse(f32 blend)
{
    f32 seconds = (gGameTicks + blend) / TICKS_PER_SECOND;

    return SHOCK_INTENSITY_MIN +
           ((1.0f - SHOCK_INTENSITY_MIN) * 0.5f * (1.0f + sinf(seconds * SHOCK_PULSES_PER_SECOND * 2.0f * PI)));
}

static void light_shocks(void)
{
    s32 i;

    for (i = 0; i < MAXSPRITES; i++)
        if ((gActorSpriteMap[i] >= 0) && !sprite_is_free(&gpSprite[i]) && is_shocked(i))
            add_light(gpSprite[i].x, gpSprite[i].y, gpSprite[i].z - SHOCK_HEIGHT, SHOCK_RADIUS, sShockColour,
                      SHOCK_INTENSITY * shock_pulse(0.0f), SHOCK_TICKS);
}

static bool has_red_eyes(s16 sprite)
{
    const Skeleton *skeleton = getSkeleton(gpSprite[sprite].picnum);
    const Actor *actor = sprite_actor(sprite);
    s32 i;

    if ((skeleton == NULL) || (SKELETON_JOINT_COUNT(skeleton) <= LIMB_HEAD) || (actor == NULL) ||
        (ACTOR_HEALTH(actor) <= 0) || (gpSprite[sprite].statnum == STAT_CORPSE))
        return false;
    for (i = 0; i < ARRAY_COUNT(sRedEyed); i++)
        if (skeleton->model_list[LIMB_HEAD] == sRedEyed[i]->model_list[LIMB_HEAD])
            return true;
    return false;
}

void lights_load_map(void)
{
    memset(sLights, 0, sizeof(sLights));
}

void lights_before_tick(void)
{
    s32 i;

    /* the weapon code sets it again on every actor that fires this tick */
    for (i = 0; i < MAXACTORS; i++)
        if (gActor[i].flag & ACTOR_MUZZLE_LIGHT)
            gActor[i].flag &= ~ACTOR_MUZZLE_LIGHT;
}

void lights_after_tick(void)
{
    s32 i;

    for (i = 0; i < LIGHTS_MAX; i++)
        if ((sLights[i].life != 0) && (++sLights[i].age >= sLights[i].life))
            sLights[i].life = 0;

    if (!configDynamicLights || (gGameState != GAME_STATE_PLAY) || (gpSprite == NULL))
        return;

    light_gunfire();
    light_fires();
    light_shocks();
}

void lights_blast(int effect, int x, int y, int z)
{
    if (!configDynamicLights)
        return;
    if ((effect == EFFECT_BLAST_SMALL) || (effect == EFFECT_BLAST) || (effect == EFFECT_BLAST_LARGE))
        add_light(x, y, z - BLAST_HEIGHT, BLAST_RADIUS, sBlastColour, BLAST_INTENSITY, BLAST_TICKS);
}

void lights_glow_shocked(short sprite, unsigned short *r, unsigned short *g, unsigned short *b)
{
    f32 glow;

    if (!configDynamicLights || !is_shocked(sprite))
        return;
    glow = SHOCK_BODY_GLOW * shock_pulse(tickclock_get_blend());
    *r = (u16)MIN(*r + lroundf(sShockColour[0] * glow), 0xFF);
    *g = (u16)MIN(*g + lroundf(sShockColour[1] * glow), 0xFF);
    *b = (u16)MIN(*b + lroundf(sShockColour[2] * glow), 0xFF);
}

int lights_has_eyes(const void *texels)
{
    s32 i;

    if (texels == NULL)
        return false;

    for (i = 0; i < ARRAY_COUNT(sRedEyed); i++)
    {
        const ModelInfo *head = sRedEyed[i]->model_list[LIMB_HEAD];

        if ((head->ramaddr != NULL) && ((uintptr_t)texels - (uintptr_t)head->ramaddr < MODEL_DSIZE(head)))
            return true;
    }
    return false;
}

void lights_begin_eyes(short sprite, int limb)
{
    sEyesGlowing = configGlowingEyes && (limb == LIMB_HEAD) && has_red_eyes(sprite);
    if (sEyesGlowing)
        gSPExtraGeometryMode(gpDisplayList++, 0, G_GLOW_EXT);
}

void lights_end_eyes(void)
{
    if (sEyesGlowing)
        gSPExtraGeometryMode(gpDisplayList++, G_GLOW_EXT, 0);
    sEyesGlowing = false;
}

void lights_enable_world(void)
{
    gSPExtraGeometryMode(gpDisplayList++, G_LIT_EXT, G_LIT_EXT);
}

int lights_get_shown(float place[][4], float colour[][3])
{
    f32 blend = tickclock_get_blend();
    s32 count = 0;
    s32 i, c;

    for (i = 0; i < LIGHTS_MAX; i++)
    {
        const PointLight *light = &sLights[i];
        f32 left;

        if (light->life == 0)
            continue;

        left = life_left(light, blend);
        if (left <= 0.0f)
            continue;

        for (c = 0; c < 3; c++)
        {
            place[count][c] = light->place[c];
            colour[count][c] = light->colour[c] * left;
        }
        place[count][3] = light->radius;
        count++;
    }
    return count;
}
