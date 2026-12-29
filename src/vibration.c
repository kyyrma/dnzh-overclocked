#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/debug.h"
#include "code1/code1.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "weapon.h"
#include "window.h"
#include "vibration.h"

#define STRENGTH_MAX 255.0f
#define SETTING_MAX  7
#define SHOT_REST_MS 80

typedef struct {
    u8 low, high, milliseconds;
} Pulse;

/* Strength of the low-frequency motor on the left and the lighter high-frequency motor on the right. A shot
   from one gun of a pair uses only the motor on its side, so one-handed guns are stronger on the right. */
static const Pulse sPulses[WEAPON_COUNT] = {
    [WEAPON_BLASTER] = { 60, 90, 60 },
    [WEAPON_PEACEKEEPER] = { 110, 130, 80 },
    [WEAPON_PEACEKEEPER_MAGNUM] = { 130, 150, 90 },
    [WEAPON_CLAW_12] = { 150, 100, 110 },
    [WEAPON_SAWED_OFF] = { 200, 140, 140 },
    [WEAPON_MP_10] = { 70, 95, 50 },
    [WEAPON_RIFLE] = { 130, 100, 90 },
    [WEAPON_GRENADE_LAUNCHER] = { 130, 60, 110 },
    [WEAPON_GAS_LAUNCHER] = { 110, 50, 100 },
    [WEAPON_FREEZETHROWER] = { 0, 50, 40 },
    [WEAPON_GATLING_GUN] = { 80, 80, 60 },
    [WEAPON_GAMMA_CANNON] = { 0, 60, 50 },
    [WEAPON_HAVOC] = { 170, 100, 130 },
    [WEAPON_HAVOC_HEATSEEKERS] = { 170, 100, 130 },
    [WEAPON_VOLT_CANNON] = { 0, 60, 40 },
    [WEAPON_THUNDERSTRIKE] = { 220, 150, 180 },
    [WEAPON_SNIPER_RIFLE] = { 160, 120, 120 },
};

static u32 sCueEnd[MAXPLAYERS];
static u32 sShotStart[MAXPLAYERS][HAND_COUNT];

void vibration_cue(s16 player, s32 strength, s32 ticks)
{
    s32 milliseconds = (ticks * 1000) / TICKS_PER_SECOND;

    sCueEnd[player] = window_milliseconds() + milliseconds;
    input_rumble(player, strength / STRENGTH_MAX, strength / STRENGTH_MAX, milliseconds);
}

/* A shot would interrupt an active cue. SHOT_REST_MS also merges the pellets of a shotgun blast. */
void vibration_on_fired(s16 sprite, s16 shot)
{
    /* Magnum rounds have their own shot ID but use the Peacekeeper's pair flag. */
    s16 weapon = (shot == WEAPON_PEACEKEEPER_MAGNUM) ? WEAPON_PEACEKEEPER : shot;
    s16 player = sprite_player(sprite);
    u32 now = window_milliseconds();
    f32 scale = gConfig.rumblepak / (SETTING_MAX * STRENGTH_MAX);
    const Pulse *pulse;
    bool paired;
    Hand hand;

    if ((player < 0) || (shot < 0) || (shot >= WEAPON_COUNT) || (sPulses[shot].milliseconds == 0) ||
        (gConfig.rumblepak == 0) || !gNotPlayback)
        return;

    pulse = &sPulses[shot];
    paired = weapon_is_one_handed(weapon) && weapon_is_paired(player, weapon);
    hand = weapon_firing_hand(player, weapon);
    if (((s32)(sCueEnd[player] - now) > 0) || (now - sShotStart[player][hand] < SHOT_REST_MS))
        return;

    sShotStart[player][hand] = now;
    input_rumble(player, (paired && (hand == HAND_RIGHT)) ? 0.0f : pulse->low * scale,
                 (paired && (hand == HAND_LEFT)) ? 0.0f : pulse->high * scale, pulse->milliseconds);
}
