#include "snapshot_sections.h"

#include "common.h"
#include "code0/engine.h"
#include "code0/code0.h"

#include "altfire_detonate.h"
#include "altfire_pair.h"
#include "altfire_scope.h"
#include "altfire_volley.h"
#include "computer.h"
#include "configfile.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "use.h"
#include "weapon.h"
#include "wheel.h"
#include "altfire.h"

static const AltFire *const sAltFires[WEAPON_COUNT] = {
    [WEAPON_BLASTER] = &gPairAltFire,      [WEAPON_PEACEKEEPER] = &gPairAltFire, [WEAPON_MP_10] = &gPairAltFire,
    [WEAPON_PIPEBOMB] = &gDetonateAltFire, [WEAPON_HAVOC] = &gVolleyAltFire,     [WEAPON_SNIPER_RIFLE] = &gScopeAltFire,
};

static bool sDown[MAXPLAYERS];

static const AltFire *find(s16 weapon)
{
    return ((weapon >= 0) && (weapon < WEAPON_COUNT)) ? sAltFires[weapon] : NULL;
}

void altfire_tick(s16 player, bool controlled)
{
    bool down = input_player_down(player, ACT_ALT_FIRE);
    bool able = controlled && !wheel_is_open(player) && !computer_is_open(player) && !use_is_reaching(player);
    bool pressed = input_went_down(down, &sDown[player]) && able;
    s16 inHand = player_weapon(player);
    s16 weapon;

    if (!configAltFire)
    {
        altfire_scope_cancel_recoil(player);
        return;
    }

    for (weapon = 0; weapon < WEAPON_COUNT; weapon++)
    {
        const AltFire *alt = sAltFires[weapon];

        if (alt == NULL)
            continue;
        if (pressed && (weapon == inHand) && (alt->press != NULL))
            alt->press(player, weapon);
        if (alt->tick != NULL)
            alt->tick(player, weapon, able && down && (weapon == inHand));
    }
}

void altfire_load_map(void)
{
    s16 weapon;

    for (weapon = 0; weapon < WEAPON_COUNT; weapon++)
        if ((sAltFires[weapon] != NULL) && (sAltFires[weapon]->load_map != NULL))
            sAltFires[weapon]->load_map();
}

bool altfire_trigger(s16 player, bool pulled)
{
    const AltFire *alt = find(player_weapon(player));

    if (!configAltFire || (alt == NULL) || (alt->trigger == NULL))
        return pulled;
    return alt->trigger(player, pulled);
}

void altfire_fired(s16 sprite, s16 weapon)
{
    const AltFire *alt = find(weapon);
    s16 player = sprite_player(sprite);

    if (configAltFire && (alt != NULL) && (alt->fired != NULL) && (player >= 0))
        alt->fired(player);
}
