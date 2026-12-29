#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/41940.h"
#include "code0/95500.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "code1/code1.h"

#include "bots.h"
#include "gamenames.h"
#include "options.h"
#include "player_state.h"
#include "weapon.h"
#include "coop.h"

#define SIDE_STEP_UNITS 320

typedef struct {
    s32 x, y, z;
    s16 ang, sectnum;
} Spot;

static const s16 sSides[] = { ANGLE_QUARTER_TURN, -ANGLE_QUARTER_TURN, ANGLE_HALF_TURN };

u8 gCoop;

static bool sHidden[MAXPLAYERS];
static bool sWasCutscene;
static s16 sTriggeredBy;
static Spot sHostBefore;

static void place(s16 player, Spot spot)
{
    gPlayer[player].xpos = spot.x;
    gPlayer[player].ypos = spot.y;
    gPlayer[player].zpos = spot.z;
    gPlayer[player].ang = spot.ang;
    gPlayer[player].cursectnum = spot.sectnum;
}

static Spot spot_of(s16 player)
{
    return (Spot){ gPlayer[player].xpos, gPlayer[player].ypos, gPlayer[player].zpos, gPlayer[player].ang,
                   gPlayer[player].cursectnum };
}

static void move_to(s16 player, Spot spot)
{
    place(player, spot);
    setSprite(PLAYER_SPRITE(&gPlayer[player]), spot.x, spot.y, spot.z + PLAYER_EYE_HEIGHT(&gPlayer[player]));
}

/* the distance the game's nearest-player search measures */
static s32 measure_from(s16 player, const SpriteType *spr)
{
    return klabs(PLAYER_LAST_X(&gPlayer[player]) - spr->x) + klabs(PLAYER_LAST_Y(&gPlayer[player]) - spr->y) +
           (klabs(PLAYER_LAST_Z(&gPlayer[player]) - spr->z + NEAREST_PLAYER_BELOW_EYE_Z_UNITS) >>
            NEAREST_PLAYER_HEIGHT_SHIFT);
}

static void cutscene_ended(void)
{
    s16 player = sTriggeredBy;

    sTriggeredBy = 0;
    if ((player <= 0) || player_is_dead(&gPlayer[player]) || player_is_dead(&gPlayer[0]))
        return;

    move_to(player, spot_of(0));
    move_to(0, sHostBefore);
}

static bool is_in_cutscene(void)
{
    return gCoop && player_is_in_cutscene(&gPlayer[0]);
}

void coop_load_map(void)
{
    s16 player;

    gCoop = (MENU_STATE_MULTIPLAYER(&gMenuState) == 0) && (gPlayerCount > 1);
    if (gCoop)
        options_split_views();
    for (player = 0; player < MAXPLAYERS; player++)
        sHidden[player] = false;
    sWasCutscene = false;
    sTriggeredBy = 0;
}

void coop_tick(void)
{
    bool cutscene = is_in_cutscene();
    s16 player;

    if (sWasCutscene && !cutscene)
        cutscene_ended();
    sWasCutscene = cutscene;

    if (!gCoop)
        return;
    for (player = 1; player < gPlayerCount; player++)
    {
        SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];

        if (cutscene && !player_is_dead(&gPlayer[player]))
        {
            sHidden[player] = true;
            body->cstat = (body->cstat | CSTAT_INVISIBLE) & ~CSTAT_SOLID;
        }
        else if (sHidden[player])
        {
            sHidden[player] = false;
            body->cstat = (body->cstat & ~CSTAT_INVISIBLE) | CSTAT_SOLID;
        }
    }
}

/* Only show bot views in an all-bot match. */
s32 coop_count_views(void)
{
    if (is_in_cutscene())
        return 1;
    return (bots_count_humans() > 0) ? bots_count_humans() : gPlayerCount;
}

bool coop_is_sitting_out(s16 player)
{
    return (player > 0) && is_in_cutscene();
}

bool coop_can_respawn(s16 player)
{
    s16 other;

    if (!gCoop)
        return false;
    for (other = 0; other < gPlayerCount; other++)
        if ((other != player) && !player_is_dead(&gPlayer[other]) && player_has_health(other))
            return true;
    return false;
}

void coop_stand_beside(s16 player)
{
    s32 eyes = gPlayer[0].zpos;
    s32 i, z;

    if (!gCoop || (player == 0))
        return;

    for (i = 0; i < ARRAY_COUNT(sSides); i++)
    {
        s16 ang = (gPlayer[0].ang + sSides[(player - 1 + i) % ARRAY_COUNT(sSides)]) & ANGLE_MASK;
        s32 x = gPlayer[0].xpos + ((table_cos(ang) * SIDE_STEP_UNITS) >> SINE_SHIFT);
        s32 y = gPlayer[0].ypos + ((table_sin(ang) * SIDE_STEP_UNITS) >> SINE_SHIFT);
        s16 sectnum = gPlayer[0].cursectnum;

        updateSector(x, y, &sectnum);
        if (sectnum < 0)
            continue;
        if (!canSee(gPlayer[0].xpos, gPlayer[0].ypos, eyes, gPlayer[0].cursectnum, x, y, eyes, sectnum))
            continue;

        z = getFlorzOfSlope(sectnum, x, y) - PLAYER_EYE_HEIGHT(&gPlayer[player]);
        place(player, (Spot){ x, y, z, gPlayer[0].ang, sectnum });
        return;
    }
    place(player, spot_of(0));
}

/* Cutscenes use player 0. Move the host to the trigger until cutscene_ended. */
void coop_move_host_to_trigger(s16 player)
{
    if (!gCoop || is_in_cutscene() || (player <= 0) || (player >= gPlayerCount) || player_is_dead(&gPlayer[player]) ||
        player_is_dead(&gPlayer[0]))
        return;

    sTriggeredBy = player;
    sHostBefore = spot_of(0);
    move_to(0, spot_of(player));
}

s16 coop_find_nearest_player(SpriteType *spr, s32 *dist)
{
    s32 away;
    s32 best = measure_from(0, spr);
    s16 player;
    s16 nearest = 0;

    if (gCoop)
    {
        for (player = 1; player < gPlayerCount; player++)
        {
            away = measure_from(player, spr);
            if (!player_is_dead(&gPlayer[player]) && ((away < best) || player_is_dead(&gPlayer[nearest])))
            {
                nearest = player;
                best = away;
            }
        }
    }
    if (dist != NULL)
        *dist = best;
    return nearest;
}

bool coop_is_other_player_near(SpriteType *spr, s16 sprite, s32 dist)
{
    SpriteType *other;
    s16 player;

    if (!gCoop)
        return false;
    for (player = 0; player < gPlayerCount; player++)
    {
        other = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
        if ((PLAYER_SPRITE(&gPlayer[player]) != sprite) && !player_is_dead(&gPlayer[player]) &&
            ((klabs(other->x - spr->x) + klabs(other->y - spr->y)) <= dist))
            return true;
    }
    return false;
}

void coop_wake_around_others(void)
{
    s16 player;

    if (!gCoop)
        return;
    for (player = 1; player < gPlayerCount; player++)
    {
        if (!player_is_dead(&gPlayer[player]))
            wakeActorsAround(PLAYER_SPRITE(&gPlayer[player]));
    }
}

void coop_remember_positions(void)
{
    s16 player;

    for (player = 0; player < (gCoop ? gPlayerCount : 1); player++)
    {
        PLAYER_LAST_X(&gPlayer[player]) = gPlayer[player].xpos;
        PLAYER_LAST_Y(&gPlayer[player]) = gPlayer[player].ypos;
        PLAYER_LAST_Z(&gPlayer[player]) = gPlayer[player].zpos;
    }
}

void coop_share_key(s32 key)
{
    s16 player;

    if (!gCoop)
        return;
    for (player = 0; player < gPlayerCount; player++)
        gPlayer[player].keys[key] = 1;
}

void coop_give_respawn_kit(s16 player)
{
    gWeaponState[player][WEAPON_FISTS][WEAPON_STATE_FLAGS] |= WEAPON_FLAG_OWNED;
    resetPlayerInventory(player);
    PLAYER_SPAWN_WEAPON(&gPlayer[player]) = WEAPON_FISTS;
    PLAYER_SPAWN_HEALTH(&gPlayer[player]) = RESPAWN_HEALTH;
}

bool coop_blocks_damage(s16 player, s16 source)
{
    return gCoop && (gConfig.multiplayer.friendly_fire == CONFIG_OFF) && (source >= 0) &&
           (gpSprite[source].statnum == STAT_PLAYER) && (SPRITE_OWNER(&gpSprite[source]) != player);
}

musHandle coop_play_player_sound(s16 player, u16 sound)
{
    if (player < coop_count_views())
        return playSfx(sound);
    return playSfxAtSprite(sound, PLAYER_SPRITE(&gPlayer[player]));
}

musHandle coop_play_select_sound(s16 player, u16 sound)
{
    if (bots_is_bot(player))
        return 0;
    return playSfx(sound);
}
