#include <math.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/audio.h"
#include "code0/41940.h"
#include "code0/87010.h"
#include "code0/8E670.h"
#include "code0/A06F0.h"
#include "code0/code0.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "player_state.h"
#include "weapon.h"
#include "tripbomb_pickup.h"

#define TRIPBOMB_TRIPPED  3
#define STR_TRIPBOMB      49
#define STR_MAGNAVOLT     52
#define SFX_PICKUP        697
#define PICKUP_REACH      1024
#define PICKUP_AIM_COSINE 0.94f

static bool can_recover(s16 player, s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];
    s16 other;

    if ((spr->statnum != STAT_THROWN) || ((spr->picnum != TILE_TRIPBOMB) && (spr->picnum != TILE_MAGNAVOLT)) ||
        (spr->lotag != WEAPON_TRIPBOMB) || (SPRITE_YVEL(spr) >= TRIPBOMB_TRIPPED))
        return false;

    /* A map placement carries a level tag here, so compare against players without indexing by the tag. */
    for (other = 0; other < gPlayerCount; other++)
        if ((other != player) && (spr->hitag >= 0) && (spr->hitag == PLAYER_SPRITE(&gPlayer[other])))
            return !CAMPAIGN && ((gGameType != GAME_TYPE_TEAM) || (gPlayerTeam[other] != gPlayerTeam[player]));
    return true;
}

static s16 find_aimed_at(s16 player)
{
    const Player *who = &gPlayer[player];
    f32 heading = who->ang / ANGLE_PER_RADIAN;
    f32 pitch = PLAYER_LOOK_PITCH(who) / ANGLE_PER_RADIAN;
    f32 aimX = cosf(heading);
    f32 aimY = sinf(heading);
    f32 aimZ = tanf(pitch);
    f32 aimLength = sqrtf((aimX * aimX) + (aimY * aimY) + (aimZ * aimZ));
    f32 best = PICKUP_AIM_COSINE;
    s16 found = -1;
    s16 i;

    for (i = gHeadSpriteStat[STAT_THROWN]; i >= 0; i = gNextSpriteStat[i])
    {
        const SpriteType *spr = &gpSprite[i];
        f32 x = spr->x - who->xpos;
        f32 y = spr->y - who->ypos;
        f32 z = (f32)(spr->z - who->zpos) / HEIGHT_PER_LENGTH;
        f32 length = sqrtf((x * x) + (y * y) + (z * z));
        f32 cosine;

        if (!can_recover(player, i) || (length >= PICKUP_REACH) || (length <= 0.0f))
            continue;
        cosine = ((x * aimX) + (y * aimY) + (z * aimZ)) / (length * aimLength);
        if (cosine <= best)
            continue;
        if (!player_can_see(who, spr->x, spr->y, spr->z, spr->sectnum))
            continue;
        best = cosine;
        found = i;
    }
    return found;
}

static s16 *ammo_count(s16 player, bool magnavolt)
{
    return &gWeaponState[player][WEAPON_TRIPBOMB][magnavolt ? WEAPON_STATE_SPECIAL_AMMO_COUNT : WEAPON_STATE_AMMO];
}

static bool has_room(s16 player, s16 sprite)
{
    return *ammo_count(player, gpSprite[sprite].picnum == TILE_MAGNAVOLT) < gWeaponAmmo[WEAPON_TRIPBOMB][AMMO_MAX];
}

s16 tripbomb_pickup_find(s16 player)
{
    s16 sprite = find_aimed_at(player);

    return ((sprite >= 0) && has_room(player, sprite)) ? sprite : -1;
}

void tripbomb_pickup_take(s16 player, s16 sprite)
{
    bool magnavolt;

    if (!can_recover(player, sprite) || !has_room(player, sprite))
        return;
    magnavolt = gpSprite[sprite].picnum == TILE_MAGNAVOLT;
    (*ammo_count(player, magnavolt))++;
    gWeaponState[player][WEAPON_TRIPBOMB][WEAPON_STATE_FLAGS] |=
        WEAPON_FLAG_OWNED | (magnavolt ? WEAPON_FLAG_SPECIAL_AMMO : 0);
    showMessage(player, gpWeaponStrInfo[magnavolt ? STR_MAGNAVOLT : STR_TRIPBOMB]);
    playSfxAtSprite(SFX_PICKUP, PLAYER_SPRITE(&gPlayer[player]));
    beams_forget(sprite);
    deleteActor(sprite);
}
