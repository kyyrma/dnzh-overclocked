#include "snapshot_sections.h"

#include <stdio.h>

#include "common.h"
#include "code0/code0.h"
#include "code0/A06F0.h"

#include "gamenames.h"
#include "weapon.h"
#include "weapon_select.h"
#include "altfire_pair.h"

enum { PAIR_CHOICE_UNAVAILABLE, PAIR_CHOICE_SINGLE, PAIR_CHOICE_PAIRED };

static u8 sChoice[MAXPLAYERS][WEAPON_COUNT];

static void press(s16 player, s16 weapon)
{
    s16 *state = gWeaponState[player][weapon];
    bool paired = weapon_is_paired(player, weapon);
    s32 clip, loaded;
    char need[32];

    if ((state[WEAPON_STATE_RELOAD_TICKS] != 0) || (state[WEAPON_STATE_CYCLE_ACTIVE] != 0))
        return;
    if (sChoice[player][weapon] == PAIR_CHOICE_UNAVAILABLE)
    {
        snprintf(need, sizeof(need), "NEED A SECOND %s", weapon_select_get_name(weapon));
        showMessage(player, need);
        return;
    }

    clip = state[WEAPON_STATE_CLIP_SIZE];
    loaded = (clip * (paired ? 2 : 1)) - state[WEAPON_STATE_CLIP_SPENT];
    state[WEAPON_STATE_CLIP_SPENT] = MAX((clip * (paired ? 1 : 2)) - loaded, 0);
    weapon_set_paired(player, weapon, !paired);
    sChoice[player][weapon] = paired ? PAIR_CHOICE_SINGLE : PAIR_CHOICE_PAIRED;
}

static void tick(s16 player, s16 weapon, bool held)
{
    s16 *state = gWeaponState[player][weapon];
    bool paired = weapon_is_paired(player, weapon);
    u8 *choice = &sChoice[player][weapon];

    if (!(state[WEAPON_STATE_FLAGS] & WEAPON_FLAG_OWNED) || ((*choice == PAIR_CHOICE_PAIRED) && !paired))
        *choice = PAIR_CHOICE_UNAVAILABLE;
    if ((*choice == PAIR_CHOICE_UNAVAILABLE) && paired)
        *choice = PAIR_CHOICE_PAIRED;
    if ((*choice == PAIR_CHOICE_SINGLE) && paired)
        weapon_set_paired(player, weapon, false);
}

const AltFire gPairAltFire = {
    .press = press,
    .tick = tick,
};

void altfire_pair_start(s16 player)
{
    s16 weapon;

    for (weapon = 0; weapon < WEAPON_COUNT; weapon++)
    {
        if (!weapon_is_paired(player, weapon))
            sChoice[player][weapon] = PAIR_CHOICE_UNAVAILABLE;
        else if (configAltFire && (sChoice[player][weapon] == PAIR_CHOICE_SINGLE))
            weapon_set_paired(player, weapon, false);
    }
}

bool altfire_pair_is_carried(s16 player, s16 weapon)
{
    return (sChoice[player][weapon] != PAIR_CHOICE_UNAVAILABLE) || weapon_is_paired(player, weapon);
}

s32 altfire_pair_spread(s16 player, s16 shot, s32 spread)
{
    /* Magnum rounds have their own shot ID but use the Peacekeeper's pair flag. */
    s16 weapon = (shot == WEAPON_PEACEKEEPER_MAGNUM) ? WEAPON_PEACEKEEPER : shot;

    return (configAltFire && weapon_is_single(player, weapon)) ? (spread / 2) : spread;
}
