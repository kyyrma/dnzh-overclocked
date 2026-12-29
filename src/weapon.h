#ifndef WEAPON_H
#define WEAPON_H

#include "common.h"
#include "code0/code0.h"
#include "anim.h"
#include "configfile.h"
#include "limbs.h"
#include "gamenames.h"

/* weapon model slots past the player's weapons */
#define WEAPON_ENFORCER_PEACEKEEPER 29
#define WEAPON_ENFORCER_BLASTER     33
#define WEAPON_RIPPER_KNIFE         45

#define WEAPON_FLAG_OWNED        1
#define WEAPON_FLAG_PAIRED       2
#define WEAPON_FLAG_SPECIAL_AMMO 4

/* a looping fire sound that plays once per shot fades out this far into the cycle */
#define WEAPON_SHOT_SOUND_TICKS 2
#define WEAPON_SHOT_FADE_FRAMES 6

typedef enum {
    WEAPON_FISTS = 0,
    WEAPON_BLASTER = 2,
    WEAPON_PEACEKEEPER,
    WEAPON_CLAW_12,
    WEAPON_SAWED_OFF,
    WEAPON_MP_10,
    WEAPON_RIFLE,
    WEAPON_GRENADE_LAUNCHER,
    WEAPON_GAS_LAUNCHER,
    WEAPON_PIPEBOMB,
    WEAPON_PIPEBOMB_REMOTE,
    WEAPON_DYNAMITE,
    WEAPON_BOMB,
    WEAPON_TRIPBOMB,
    WEAPON_FREEZETHROWER,
    WEAPON_GATLING_GUN,
    WEAPON_GAMMA_CANNON,
    WEAPON_HAVOC,
    WEAPON_HAVOC_HEATSEEKERS,
    WEAPON_VOLT_CANNON = 20,
    WEAPON_THUNDERSTRIKE,
    WEAPON_PEACEKEEPER_MAGNUM,
    WEAPON_SNIPER_RIFLE,
    WEAPON_COUNT,
} Weapon;

enum {
    WEAPON_STATE_FLAGS,
    WEAPON_STATE_AMMO,
    WEAPON_STATE_RELOAD_TICKS = 3,
    WEAPON_STATE_CLIP_SPENT,
    WEAPON_STATE_CLIP_SIZE,
    WEAPON_STATE_SPECIAL_AMMO_COUNT = 7,
    WEAPON_STATE_CYCLE_TICKS = 8,
    WEAPON_STATE_CYCLE_ACTIVE,
};

typedef enum { HAND_RIGHT, HAND_LEFT, HAND_COUNT } Hand;

static inline Hand weapon_hand_of_limb(s32 limb)
{
    return (limb == LIMB_LEFT_HAND) ? HAND_LEFT : HAND_RIGHT;
}

static inline bool weapon_is_one_handed(s16 weapon)
{
    return (weapon == WEAPON_BLASTER) || (weapon == WEAPON_PEACEKEEPER) || (weapon == WEAPON_MP_10);
}

static inline bool weapon_is_busy(s16 player, s16 weapon)
{
    const s16 *state = gWeaponState[player][weapon];

    return (gWeaponBusy[player] != 0) || (gPlayerReloading[player] != 0) || (state[WEAPON_STATE_RELOAD_TICKS] != 0) ||
           (state[WEAPON_STATE_CYCLE_ACTIVE] != 0) || (state[WEAPON_STATE_CYCLE_TICKS] != 0);
}

static inline bool weapon_is_paired(s16 player, s16 weapon)
{
    return (gWeaponState[player][weapon][WEAPON_STATE_FLAGS] & WEAPON_FLAG_PAIRED) != 0;
}

static inline void weapon_set_paired(s16 player, s16 weapon, bool on)
{
    s16 *flags = &gWeaponState[player][weapon][WEAPON_STATE_FLAGS];

    *flags = on ? (*flags | WEAPON_FLAG_PAIRED) : (*flags & ~WEAPON_FLAG_PAIRED);
}

static inline bool weapon_is_thrown(s16 weapon)
{
    return (weapon >= WEAPON_PIPEBOMB) && (weapon <= WEAPON_TRIPBOMB);
}

static inline bool weapon_is_single(s16 player, s16 weapon)
{
    return weapon_is_one_handed(weapon) && !weapon_is_paired(player, weapon);
}

static inline bool weapon_is_long_when_single(s16 player, s16 weapon)
{
    return configAltFire && (weapon == WEAPON_MP_10) && weapon_is_single(player, weapon);
}

static inline Hold weapon_hold(s16 player, s16 weapon)
{
    if (weapon == WEAPON_FISTS)
        return HOLD_BARE;
    if (!weapon_is_one_handed(weapon))
        return HOLD_LONG;
    return weapon_is_paired(player, weapon) ? HOLD_PAIR : HOLD_ONE_HANDED;
}

static inline bool weapon_is_long(s16 player, s16 weapon)
{
    return !weapon_is_thrown(weapon) && (weapon_hold(player, weapon) == HOLD_LONG);
}

void weapon_set_fire_rates(void);
s32 weapon_pair_cycle(s32 row, s32 cycle);
s32 weapon_pair_off_hand(s32 row, s32 cycle);
/* Paired guns take turns, and the right one starts each cycle. */
Hand weapon_firing_hand(s16 player, s16 weapon);
s32 weapon_from_pickup(s32 picnum);
bool weapon_sounds_each_shot(s32 weapon, s32 sprite);
f32 weapon_damage_rate(s16 player, s16 weapon);

#endif
