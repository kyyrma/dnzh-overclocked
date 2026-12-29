#include "snapshot_sections.h"

#include <stdio.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"
#include "code0/A06F0.h"

#include "configfile.h"
#include "coop.h"
#include "gamenames.h"
#include "player_state.h"
#include "weapon.h"
#include "altfire_volley.h"

#define VOLLEY_ROCKETS       3
#define VOLLEY_TIMEOUT_TICKS 45

static s16 sVolleyPendingTicks[MAXPLAYERS];
static bool sVolley[MAXPLAYERS];
static bool sStraight[MAXSPRITES];

static void press(s16 player, s16 weapon)
{
    const s16 *state = gWeaponState[player][weapon];
    char need[32];

    if (!CAMPAIGN || (state[WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO) || (sVolleyPendingTicks[player] > 0))
        return;
    if (weapon_is_busy(player, weapon))
        return;
    if (state[WEAPON_STATE_AMMO] < VOLLEY_ROCKETS)
    {
        snprintf(need, sizeof(need), "NEED %d ROCKETS FOR VOLLEY", VOLLEY_ROCKETS);
        showMessage(player, need);
        return;
    }
    sVolleyPendingTicks[player] = VOLLEY_TIMEOUT_TICKS;
}

static void tick(s16 player, s16 weapon, bool held)
{
    if (sVolleyPendingTicks[player] > 0)
        sVolleyPendingTicks[player]--;
    if ((player_weapon(player) != weapon) ||
        (gWeaponState[player][weapon][WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO))
        sVolleyPendingTicks[player] = 0;
}

static bool trigger(s16 player, bool pulled)
{
    if (gWeaponState[player][WEAPON_HAVOC][WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO)
        return pulled;
    return pulled || (sVolleyPendingTicks[player] > 0);
}

static void fired(s16 player)
{
    sVolley[player] = sVolleyPendingTicks[player] > 0;
    if (!sVolley[player])
        return;

    sVolleyPendingTicks[player] = 0;
    gWeaponState[player][WEAPON_HAVOC][WEAPON_STATE_AMMO] -= VOLLEY_ROCKETS - 1;
}

static void load_map(void)
{
    memset(sVolleyPendingTicks, 0, sizeof(sVolleyPendingTicks));
    memset(sVolley, 0, sizeof(sVolley));
    memset(sStraight, 0, sizeof(sStraight));
}

const AltFire gVolleyAltFire = {
    .press = press,
    .tick = tick,
    .trigger = trigger,
    .fired = fired,
    .load_map = load_map,
};

bool altfire_volley_fires_one(s16 player)
{
    return configAltFire && CAMPAIGN && (player >= 0) && !sVolley[player];
}

void altfire_volley_launched(s16 rocket, s16 player)
{
    sStraight[rocket] = altfire_volley_fires_one(player);
}

bool altfire_volley_flies_straight(s16 rocket)
{
    return sStraight[rocket];
}
