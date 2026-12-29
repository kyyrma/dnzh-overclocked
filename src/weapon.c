#include "common.h"
#include "code0/37090.h"
#include "code0/7A430.h"
#include "code0/code0.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "weapon.h"

#define FIRE_TABLE_CYCLE     0
#define FIRE_TABLE_TICKS     3
#define FIRE_TABLE_REPEATS   0x8000
#define MP_10_FIRE_TICKS     2
#define MP_10_ALT_FIRE_TICKS 3
#define MP_10_PAIR_CYCLE     4
#define MP_10_PAIR_OFF_HAND  3
/* An off-hand shot on the main hand's tick replaces it. */
#define MAIN_HAND_TICK       1

/* Average damage per shot in tenths, including all pellets. See D_01025968 (gHitscanDamage)
   in static/11B300.c and func_8004BFDC (setOffBlast) for splash damage. The Volt Cannon
   fires every tick but hits every third tick. Havoc counts a three-shot single-player volley.
   BETTER skips weapons without a rating. */
static const s16 sShotDamage[WEAPON_COUNT] = {
    [WEAPON_FISTS] = 0,
    [WEAPON_BLASTER] = 80,
    [WEAPON_PEACEKEEPER] = 220,
    [WEAPON_CLAW_12] = 600,
    [WEAPON_SAWED_OFF] = 1200,
    [WEAPON_MP_10] = 70,
    [WEAPON_RIFLE] = 520,
    [WEAPON_GRENADE_LAUNCHER] = 1750,
    [WEAPON_GATLING_GUN] = 420,
    [WEAPON_GAMMA_CANNON] = 120,
    [WEAPON_HAVOC] = 4200,
    [WEAPON_VOLT_CANNON] = 33,
    [WEAPON_THUNDERSTRIKE] = 8750,
    [WEAPON_SNIPER_RIFLE] = 1520,
};

void weapon_set_fire_rates(void)
{
    u16 ticks = configAltFire ? MP_10_ALT_FIRE_TICKS : MP_10_FIRE_TICKS;

    gFireTable[WEAPON_MP_10][FIRE_TABLE_CYCLE] = FIRE_TABLE_REPEATS | ticks;
    gFireTable[WEAPON_MP_10][FIRE_TABLE_TICKS] = ticks;
}

s32 weapon_pair_cycle(s32 row, s32 cycle)
{
    return (configAltFire && (row == WEAPON_MP_10)) ? MP_10_PAIR_CYCLE : cycle;
}

s32 weapon_pair_off_hand(s32 row, s32 cycle)
{
    return (configAltFire && (row == WEAPON_MP_10)) ? MP_10_PAIR_OFF_HAND : (cycle / 2);
}

Hand weapon_firing_hand(s16 player, s16 weapon)
{
    bool paired = weapon_is_one_handed(weapon) && weapon_is_paired(player, weapon);
    bool offHand = gWeaponState[player][weapon][WEAPON_STATE_CYCLE_TICKS] != MAIN_HAND_TICK;

    return (paired && offHand) ? HAND_LEFT : HAND_RIGHT;
}

f32 weapon_damage_rate(s16 player, s16 weapon)
{
    s32 ticks;
    s32 shots = 1;

    if ((weapon < 0) || (weapon >= WEAPON_COUNT) || ((weapon != WEAPON_FISTS) && (sShotDamage[weapon] == 0)))
        return -1.0f;
    ticks = gFireTable[weapon][FIRE_TABLE_TICKS];
    if (weapon_is_paired(player, weapon))
    {
        ticks = weapon_pair_cycle(weapon, ticks);
        shots = (weapon_pair_off_hand(weapon, ticks) != MAIN_HAND_TICK) ? 2 : 1;
    }
    return (f32)(sShotDamage[weapon] * shots) / MAX(ticks, 1);
}

bool weapon_sounds_each_shot(s32 weapon, s32 sprite)
{
    return (gFireSounds[weapon][FIRE_SOUND_END] != 0) && weapon_is_single(SPRITE_OWNER(&gpSprite[sprite]), weapon);
}

/* The special ammo slots share a pickup with their gun, which comes first. */
s32 weapon_from_pickup(s32 picnum)
{
    s32 weapon;

    for (weapon = 0; weapon < ARRAY_COUNT(gWeaponPickupPicnum); weapon++)
        if ((picnum >= 0) && (gWeaponPickupPicnum[weapon] == picnum))
            return weapon;
    return -1;
}
