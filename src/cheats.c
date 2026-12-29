#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/41940.h"
#include "code0/8E670.h"
#include "code0/95500.h"
#include "code0/debug.h"
#include "code0/code0.h"
#include "code1/code1.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "player_state.h"
#include "weapon.h"
#include "weapon_select.h"
#include "cheats.h"

#define INVULNERABLE_HEALTH 999
#define FULL_ARMOR          100
#define UNBOUNDED_Z         0x3FFFFFFF
#define FLY_RISE            682
#define FLY_DIVE            48
#define FLY_SPEED_MAX       0x900

typedef struct {
    const char *name;
    const char *flag;
    s32 *state;
    void (*apply)(bool on);
} Cheat;

typedef struct {
    const char *name;
    const char *flag;
    void (*give)(void);
} Give;

static s32 sFly;
static s32 sNoclip;

static void apply_invulnerable(bool on)
{
    if (!on && game_is_solo_live() && !player_is_dead(&gPlayer[0]) && player_has_health(0))
        ACTOR_HEALTH(player_actor(0)) = PLAYER_MAX_HEALTH(&gPlayer[0]);
}

static void give_weapons(void)
{
    s32 slot;

    for (slot = WEAPON_BLASTER; slot < WEAPON_COUNT; slot++)
    {
        s16 *weapon = gWeaponState[0][slot];

        if (!weapon_select_is_listed(slot))
            continue;

        weapon[WEAPON_STATE_FLAGS] |= WEAPON_FLAG_OWNED;
        weapon[WEAPON_STATE_AMMO] = gWeaponAmmo[slot][AMMO_MAX];
        if (weapon_is_one_handed(slot))
            weapon[WEAPON_STATE_FLAGS] |= WEAPON_FLAG_PAIRED;
    }
}

static void give_items(void)
{
    s32 item;

    ACTOR_ARMOR(player_actor(0)) = FULL_ARMOR;
    /* the computer's charge is its open or shut state */
    for (item = 0; item < ITEM_COUNT; item++)
    {
        if (item != ITEM_COMPUTER)
            INVENTORY_CHARGE(&gInventory[0])[item] = gItemMaxCharge[item];
    }
}

static void give_keys(void)
{
    s32 key;

    /* key 0 opens what needs no key and is always held */
    for (key = 1; key < MAXKEYS; key++)
        gPlayer[0].keys[key] = 1;
}

static const Cheat sCheats[] = {
    { "FLY", "-fly", &sFly },
    { "NOCLIP", "-noclip", &sNoclip },
    { "DISABLE AI", "-disableai", &gDisableAI },
    { "INVULNERABLE", "-invulnerable", &gInvulnerability, apply_invulnerable },
};

static const Give sGives[] = {
    { "GIVE ALL WEAPONS", "-allweapons", give_weapons },
    { "GIVE ALL ITEMS", "-allitems", give_items },
    { "GIVE ALL KEYS", "-allkeys", give_keys },
};

int cheats_get_count(void)
{
    return ARRAY_COUNT(sCheats);
}

const char *cheats_get_name(int index)
{
    return sCheats[index].name;
}

bool cheats_is_on(int index)
{
    return *sCheats[index].state != 0;
}

void cheats_set_on(int index, bool on)
{
    const Cheat *cheat = &sCheats[index];

    *cheat->state = on;
    if (cheat->apply != NULL)
        cheat->apply(on);
}

bool cheats_can_give(void)
{
    return game_is_solo_live();
}

int cheats_get_give_count(void)
{
    return ARRAY_COUNT(sGives);
}

const char *cheats_get_give_name(int index)
{
    return sGives[index].name;
}

void cheats_give(int index)
{
    sGives[index].give();
}

void cheats_apply_flag(const char *flag)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sCheats); i++)
        if (strcmp(flag, sCheats[i].flag) == 0)
            cheats_set_on(i, true);
    for (i = 0; i < ARRAY_COUNT(sGives); i++)
        if (strcmp(flag, sGives[i].flag) == 0)
            sGives[i].give();
}

void cheats_tick(void)
{
    if (gInvulnerability && game_is_solo_live() && !player_is_dead(&gPlayer[0]) && player_has_health(0))
        ACTOR_HEALTH(player_actor(0)) = INVULNERABLE_HEALTH;
}

bool cheats_is_flying(int player)
{
    const Player *who = &gPlayer[player];

    return sFly && player_is_on_foot(who) && !player_is_in_vent(who) && !player_is_ducking_in_cart(who);
}

void cheats_fly(int player)
{
    Player *who = &gPlayer[player];
    s32 zVelocity;

    if (!cheats_is_flying(player))
        return;

    zVelocity = (s32)(PLAYER_FVEL(who) * sinf(PLAYER_LOOK_PITCH(who) * RADIANS_PER_ANGLE) * FLY_DIVE);
    if (input_player_down(player, ACT_JUMP))
        zVelocity -= FLY_RISE;
    if (player_is_on_floor(who) && (zVelocity > 0))
        zVelocity = 0;
    who->zvect = CLAMP(zVelocity, -FLY_SPEED_MAX, FLY_SPEED_MAX);
}

void cheats_widen_vertical_limits(int player, int *ceiling, int *floor)
{
    if (!sNoclip || player_is_dead(&gPlayer[player]))
        return;

    *ceiling = -UNBOUNDED_Z;
    if (cheats_is_flying(player))
        *floor = UNBOUNDED_Z;
}

bool cheats_move_noclip(int player)
{
    Player *who = &gPlayer[player];
    s16 sector;

    if (!sNoclip || player_is_dead(who))
        return false;

    sector = who->cursectnum;
    who->xpos += who->xvect >> CLIP_MOVE_SHIFT;
    who->ypos += who->yvect >> CLIP_MOVE_SHIFT;
    updateSector(who->xpos, who->ypos, &sector);
    if (sector >= 0)
        who->cursectnum = sector;
    return true;
}

bool cheats_is_noclip(void)
{
    return sNoclip != 0;
}
