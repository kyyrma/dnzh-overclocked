#include "common.h"
#include "code0/main.h"
#include "code0/FDE0.h"
#include "code0/41940.h"
#include "code0/7A430.h"
#include "code0/A06F0.h"
#include "code0/code0.h"

#include "bots.h"
#include "configfile.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "throw.h"
#include "weapon.h"
#include "weapon_dropdown.h"
#include "wheel.h"
#include "weapon_select.h"

static const char *const sNames[WEAPON_COUNT] = {
    [WEAPON_FISTS] = "FISTS",
    [WEAPON_BLASTER] = "M-80 BLASTER",
    [WEAPON_PEACEKEEPER] = "PEACEKEEPER",
    [WEAPON_CLAW_12] = "CLAW-12",
    [WEAPON_SAWED_OFF] = "SAWED-OFF",
    [WEAPON_MP_10] = "MP-10",
    [WEAPON_RIFLE] = ".30-30 RIFLE",
    [WEAPON_GRENADE_LAUNCHER] = "GRENADE\nLAUNCHER",
    [WEAPON_GAS_LAUNCHER] = "GAS LAUNCHER",
    [WEAPON_PIPEBOMB] = "PIPE BOMB",
    [WEAPON_DYNAMITE] = "DYNAMITE",
    [WEAPON_BOMB] = "BOMB",
    [WEAPON_TRIPBOMB] = "TRIPBOMB",
    [WEAPON_FREEZETHROWER] = "FREEZETHROWER",
    [WEAPON_GATLING_GUN] = "GATLING GUN",
    [WEAPON_GAMMA_CANNON] = "GAMMA CANNON",
    [WEAPON_HAVOC] = "HAVOC",
    [WEAPON_VOLT_CANNON] = "VOLT CANNON",
    [WEAPON_THUNDERSTRIKE] = "THUNDERSTRIKE",
    [WEAPON_SNIPER_RIFLE] = "SNIPER RIFLE",
};

typedef struct {
    const char *name;
    u8 weapons[WEAPON_SELECT_GROUP_SIZE];
} WeaponGroup;

static const WeaponGroup sGroupings[][WEAPON_SELECT_GROUPS] = {
    [WEAPON_GROUPING_VANILLA] = {
        { "PISTOLS", { WEAPON_BLASTER, WEAPON_PEACEKEEPER } },
        { "SHOTGUNS", { WEAPON_CLAW_12, WEAPON_SAWED_OFF } },
        { "SMG", { WEAPON_MP_10 } },
        { "RIFLE", { WEAPON_RIFLE } },
        { "LAUNCHERS", { WEAPON_GRENADE_LAUNCHER, WEAPON_GAS_LAUNCHER } },
        { "BOMBS", { WEAPON_PIPEBOMB, WEAPON_DYNAMITE, WEAPON_BOMB, WEAPON_TRIPBOMB } },
        { "FREEZER", { WEAPON_FREEZETHROWER } },
        { "HEAVY", { WEAPON_GATLING_GUN, WEAPON_GAMMA_CANNON } },
        { "SPECIAL", { WEAPON_HAVOC, WEAPON_VOLT_CANNON, WEAPON_THUNDERSTRIKE } },
        { "SNIPER", { WEAPON_SNIPER_RIFLE } },
    },
    [WEAPON_GROUPING_OVERCLOCKED] = {
        { "PISTOLS", { WEAPON_BLASTER, WEAPON_PEACEKEEPER } },
        { "SHOTGUNS", { WEAPON_CLAW_12, WEAPON_SAWED_OFF } },
        { "AUTO", { WEAPON_MP_10, WEAPON_GATLING_GUN } },
        { "LAUNCHERS", { WEAPON_GRENADE_LAUNCHER, WEAPON_GAS_LAUNCHER } },
        { "RIFLES", { WEAPON_RIFLE, WEAPON_SNIPER_RIFLE } },
        { "BOMBS", { WEAPON_PIPEBOMB, WEAPON_DYNAMITE, WEAPON_BOMB } },
        { "ENERGY", { WEAPON_FREEZETHROWER, WEAPON_GAMMA_CANNON, WEAPON_VOLT_CANNON } },
        { "HAVOC", { WEAPON_HAVOC } },
        { "BMF", { WEAPON_THUNDERSTRIKE } },
        { "TRIPBOMB", { WEAPON_TRIPBOMB } },
    },
};

typedef enum { SELECT_NONE, SELECT_KEY, SELECT_WHEEL, SELECT_PICKUP } SelectionSource;

static struct {
    SelectionSource source;
    s16 weapon;
} sPending[MAXPLAYERS];

static s16 sCurrent[MAXPLAYERS];
static s16 sLast[MAXPLAYERS];

static s16 held_weapon(s16 player)
{
    s16 held = player_weapon(player);

    return (held == WEAPON_PIPEBOMB_REMOTE) ? WEAPON_PIPEBOMB : held;
}

static bool mid_shot(s16 player)
{
    return weapon_is_busy(player, player_weapon(player)) || (gFirePressed[player] != 0);
}

static void choose(s16 player, s16 weapon, SelectionSource source)
{
    Pose *pose = player_pose(player);
    Actor *actor = player_actor(player);
    s16 *state = gWeaponState[player][weapon];

    sPending[player].source = SELECT_NONE;
    if (weapon == ACTOR_WEAPON(actor))
        return;
    if (mid_shot(player))
    {
        sPending[player].source = source;
        sPending[player].weapon = weapon;
        return;
    }

    gShotHoldTicks[player] = 0;
    POSE_UPPER_FADING_FRAME(pose) = -1;
    POSE_LOWER_FADING_FRAME(pose) = -1;
    ACTOR_WEAPON(actor) = weapon;
    state[WEAPON_STATE_CYCLE_ACTIVE] = 0;
    state[WEAPON_STATE_CYCLE_TICKS] = 0;
    state[WEAPON_STATE_CLIP_SPENT] = 0;
}

static void choose_from(s16 player, s32 group)
{
    const u8 *weapons = weapon_select_get_group(group);
    s16 current = held_weapon(player);
    s32 count = 0;
    s32 start = -1;
    s32 i;

    while ((count < WEAPON_SELECT_GROUP_SIZE) && (weapons[count] != 0))
    {
        if (weapons[count] == current)
            start = count;
        count++;
    }

    for (i = 1; i <= count; i++)
    {
        s16 weapon = weapons[(start + i) % count];

        if (canUseWeapon(player, weapon))
        {
            choose(player, weapon, SELECT_KEY);
            weapon_dropdown_show(player, weapon, group);
            return;
        }
    }

    weapon_dropdown_show(player, current, WEAPON_DROPDOWN_NO_GROUP);
    if (!configWeaponDropdown)
        showMessage(player, "NO WEAPON AVAILABLE");
}

static bool auto_equips(s16 player, s16 weapon, bool alreadyOwned)
{
    f32 held;

    if (alreadyOwned || (configAutoEquip == AUTO_EQUIP_OFF))
        return false;
    if (configAutoEquip == AUTO_EQUIP_ALWAYS)
        return true;
    held = weapon_damage_rate(player, held_weapon(player));
    return (held >= 0.0f) && (weapon_damage_rate(player, weapon) > held);
}

/* The game leaves an empty weapon in hand until Fire is pressed. */
static void put_away_spent_throwable(s16 player)
{
    u8 order[WEAPON_COUNT];
    s16 held = player_weapon(player);
    s32 i;

    if (!weapon_is_thrown(held) || (held == WEAPON_PIPEBOMB_REMOTE) || canUseWeapon(player, held) ||
        mid_shot(player) || throw_is_under_way(player) || (sPending[player].source != SELECT_NONE))
        return;
    if ((sLast[player] > WEAPON_FISTS) && (sLast[player] != held) && canUseWeapon(player, sLast[player]))
    {
        choose(player, sLast[player], SELECT_KEY);
        return;
    }
    for (i = weapon_select_list_order(order) - 1; i > 0; i--)
        if (!weapon_is_thrown(order[i]) && canUseWeapon(player, order[i]))
            break;
    choose(player, order[MAX(i, 0)], SELECT_KEY);
}

static void reset_selection(s16 player)
{
    /* Fists (zero) are a real choice, distinct from having no previous weapon. */
    sPending[player].source = SELECT_NONE;
    sCurrent[player] = -1;
    sLast[player] = -1;
}

void weapon_select_load_map(void)
{
    s16 player;

    for (player = 0; player < MAXPLAYERS; player++)
        reset_selection(player);
}

bool weapon_select_is_listed(s16 weapon)
{
    return (weapon >= 0) && (weapon < WEAPON_COUNT) && (sNames[weapon] != NULL);
}

const char *weapon_select_get_name(s16 weapon)
{
    return weapon_select_is_listed(weapon) ? sNames[weapon] : NULL;
}

const u8 *weapon_select_get_group(s32 group)
{
    return sGroupings[configWeaponGrouping][group].weapons;
}

const char *weapon_select_get_group_name(s32 group)
{
    return sGroupings[configWeaponGrouping][group].name;
}

s32 weapon_select_list_order(u8 *order)
{
    s32 count = 0;
    s32 group;
    s32 i;

    order[count++] = WEAPON_FISTS;
    for (group = 0; group < WEAPON_SELECT_GROUPS; group++)
    {
        const u8 *weapons = weapon_select_get_group(group);

        for (i = 0; (i < WEAPON_SELECT_GROUP_SIZE) && (weapons[i] != 0); i++)
            order[count++] = weapons[i];
    }
    return count;
}

void weapon_select_from_wheel(s16 player, s16 weapon)
{
    choose(player, weapon, SELECT_WHEEL);
}

s16 weapon_select_scroll(s16 player, s32 step)
{
    u8 order[WEAPON_COUNT];
    s32 count = weapon_select_list_order(order);
    s32 at = 0;
    s32 i;

    for (i = 0; i < count; i++)
        if (order[i] == held_weapon(player))
            at = i;

    for (i = 1; i < count; i++)
    {
        s16 weapon = order[(((at + (step * i)) % count) + count) % count];

        if (canUseWeapon(player, weapon))
        {
            sPending[player].source = SELECT_NONE;
            weapon_dropdown_show(player, weapon, WEAPON_DROPDOWN_NO_GROUP);
            return weapon;
        }
    }
    weapon_dropdown_show(player, held_weapon(player), WEAPON_DROPDOWN_NO_GROUP);
    return player_weapon(player);
}

void weapon_select_picked_up(s16 player, s16 weapon, bool alreadyOwned)
{
    Actor *actor = player_actor(player);

    if ((configAutoEquip == AUTO_EQUIP_OFF) && (ACTOR_WEAPON(actor) == WEAPON_FISTS))
    {
        sPending[player].source = SELECT_NONE;
        ACTOR_WEAPON(actor) = weapon;
        gFirePressed[player] = 0;
    }
    if (!auto_equips(player, weapon, alreadyOwned))
        return;

    choose(player, weapon, SELECT_PICKUP);
}

static bool has_control(s16 player)
{
    const Player *who;

    if (!player_is_in_live_play(player) || bots_is_bot(player))
        return false;

    who = &gPlayer[player];
    if (configfile_is_vanilla() || !player_has_health(player))
        return false;

    /* Match the control locks in func_8003B5F8 before the next game tick. */
    return !(player_actor(player)->flag & 0x40) &&
           (gWalkToSprite < 0) && !gCharacterSelectPending && !player_is_knocked_down(who) &&
           (PLAYER_TOILET_TICKS(who) <= 0);
}

bool weapon_select_ready(s16 player)
{
    return has_control(player) && (gInPauseMenu == 0) && !player_is_on_ladder(&gPlayer[player]) &&
           (gWeaponBusy[player] == 0) && (gPlayerReloading[player] == 0);
}

static bool pending_valid(s16 player)
{
    SelectionSource source = sPending[player].source;
    s16 weapon = sPending[player].weapon;

    /* Pickup grants ownership before adding ammo. Check usability only after the tick. */
    if (!has_control(player) || !canUseWeapon(player, weapon))
        return false;
    if (source == SELECT_PICKUP)
        return auto_equips(player, weapon, false);
    return (source != SELECT_WHEEL) || configQuickWheels;
}

void weapon_select_frame(void)
{
    s16 player;
    s32 group;

    for (player = 0; player < gPlayerCount; player++)
    {
        bool ready = weapon_select_ready(player);
        bool shortcuts = ready && !wheel_is_open(player) && !player_is_scoped(&gPlayer[player]);

        if (player_is_dead(&gPlayer[player]))
            reset_selection(player);
        if (sPending[player].source != SELECT_NONE)
        {
            if (!pending_valid(player))
                sPending[player].source = SELECT_NONE;
            else if (ready)
                choose(player, sPending[player].weapon, sPending[player].source);
        }

        if (ready && !wheel_is_open(player))
        {
            s16 held = player_weapon(player);

            if (weapon_select_is_listed(held) && (held != sCurrent[player]))
            {
                sLast[player] = sCurrent[player];
                sCurrent[player] = held;
            }
            put_away_spent_throwable(player);
        }

        /* Sample even when blocked so a held key cannot become a new press on return. */
        for (group = 0; group < WEAPON_SELECT_GROUPS; group++)
            if (input_player_pressed(player, ACT_WEAPON_GROUP_1 + group) && shortcuts)
                choose_from(player, group);

        if (input_player_pressed(player, ACT_WEAPON_FISTS) && shortcuts)
        {
            choose(player, WEAPON_FISTS, SELECT_KEY);
            weapon_dropdown_show(player, WEAPON_FISTS, WEAPON_DROPDOWN_NO_GROUP);
        }

        if (input_player_pressed(player, ACT_LAST_WEAPON) && shortcuts && (sLast[player] >= 0) &&
            canUseWeapon(player, sLast[player]))
            choose(player, sLast[player], SELECT_KEY);
    }
}
