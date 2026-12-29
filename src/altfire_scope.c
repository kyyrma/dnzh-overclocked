#include "snapshot_sections.h"

#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/audio.h"
#include "code0/code0.h"

#include "configfile.h"
#include "framing.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "player_state.h"
#include "weapon.h"
#include "altfire_scope.h"

#define RECOIL_UP_MIN      6.0f
#define RECOIL_UP_MAX      8.0f
#define RECOIL_ASIDE_MIN   1.0f
#define RECOIL_ASIDE_MAX   4.0f
#define RECOIL_SCALE       8.0f
#define RECOILS_STACKED    4.0f
#define RISE_SHARE         0.75f
#define SETTLE_SHARE       0.08f
#define RETURN_SHARE       0.5f
#define RECOIL_AT_REST     0.5f
#define RECOIL_RANDOM_MASK 0x7FFF
#define SCOPE_ZOOM_MIN     2
#define SCOPE_ZOOM_MAX     8

/* One axis in game angle units. Apply the change in the rounded total each tick. */
typedef struct {
    f32 pending, temporary, retained;
    s32 roundedTotal;
} Recoil;

static bool sRaise[MAXPLAYERS], sLower[MAXPLAYERS];
static Recoil sUp[MAXPLAYERS], sAside[MAXPLAYERS];

static f32 krand_between(f32 low, f32 high)
{
    return lerp(low, high, (krand() & RECOIL_RANDOM_MASK) / (f32)RECOIL_RANDOM_MASK);
}

static void recoil_add(Recoil *recoil, f32 size, f32 limit)
{
    recoil->pending = CLAMP(recoil->pending + (size * RECOIL_SCALE), -limit, limit);
}

static s32 settle(Recoil *recoil)
{
    f32 step = recoil->pending * RISE_SHARE;
    s32 before = recoil->roundedTotal;

    recoil->pending -= step;
    recoil->temporary += (step * RETURN_SHARE) - (recoil->temporary * SETTLE_SHARE);
    recoil->retained += step * (1.0f - RETURN_SHARE);
    if ((fabsf(recoil->pending) < RECOIL_AT_REST) && (fabsf(recoil->temporary) < RECOIL_AT_REST))
        recoil->pending = recoil->temporary = 0.0f;
    recoil->roundedTotal = (s32)lroundf(recoil->temporary + recoil->retained);
    return recoil->roundedTotal - before;
}

static void press(s16 player, s16 weapon)
{
    if (configScopeHold)
        return;
    if (player_is_scoped(&gPlayer[player]))
        sLower[player] = true;
    else
        sRaise[player] = true;
}

static void tick(s16 player, s16 weapon, bool held)
{
    Player *who = &gPlayer[player];
    s32 up = settle(&sUp[player]);
    s32 aside = settle(&sAside[player]);

    if (configScopeHold)
    {
        sRaise[player] = held && !player_is_scoped(who);
        sLower[player] = !held && player_is_scoped(who);
    }
    PLAYER_LOOK_PITCH(who) = framing_clamp_look_pitch(player, PLAYER_LOOK_PITCH(who) - up);
    who->ang = (who->ang + aside) & ANGLE_MASK;
}

static void fired(s16 player)
{
    f32 sign;

    recoil_add(&sUp[player], krand_between(RECOIL_UP_MIN, RECOIL_UP_MAX),
               RECOIL_UP_MAX * RECOIL_SCALE * RECOILS_STACKED);
    sign = (krand() & 1) ? 1.0f : -1.0f;
    recoil_add(&sAside[player], sign * krand_between(RECOIL_ASIDE_MIN, RECOIL_ASIDE_MAX),
               RECOIL_ASIDE_MAX * RECOIL_SCALE * RECOILS_STACKED);
}

static void load_map(void)
{
    memset(sRaise, 0, sizeof(sRaise));
    memset(sLower, 0, sizeof(sLower));
    memset(sUp, 0, sizeof(sUp));
    memset(sAside, 0, sizeof(sAside));
}

const AltFire gScopeAltFire = {
    .press = press,
    .tick = tick,
    .fired = fired,
    .load_map = load_map,
};

void altfire_scope_cancel_recoil(s16 player)
{
    sUp[player] = (Recoil){0};
    sAside[player] = (Recoil){0};
}

bool altfire_scope_by_hand(s16 player)
{
    return configAltFire && (player_weapon(player) == WEAPON_SNIPER_RIFLE);
}

bool altfire_scope_take_raise(s16 player)
{
    bool raises = sRaise[player] && altfire_scope_by_hand(player) && !player_is_scoped(&gPlayer[player]);

    sRaise[player] = false;
    if (raises)
        sLower[player] = false;
    return raises;
}

bool altfire_scope_take_lower(s16 player)
{
    bool lowers = configAltFire ? sLower[player] : input_player_down(player, ACT_ALT_FIRE);

    sLower[player] = false;
    return lowers;
}

bool altfire_scope_step_zoom(s16 player, u8 *held)
{
    s32 step;
    s32 zoom;

    if (!gNotPlayback)
    {
        if (player != 0)
            return false;
        step = input_action_down(ACT_ZOOM_IN) - input_action_down(ACT_ZOOM_OUT);
    }
    else
        step = input_player_down(player, ACT_ZOOM_IN) - input_player_down(player, ACT_ZOOM_OUT);

    zoom = PLAYER_SCOPE_MODE(&gPlayer[player]);
    if (step == 0)
        *held = 0;
    else if (*held == 0)
    {
        *held = 1;
        if ((step > 0) && (zoom < SCOPE_ZOOM_MAX))
            zoom *= 2;
        if ((step < 0) && (zoom > SCOPE_ZOOM_MIN))
            zoom /= 2;
        if (zoom != PLAYER_SCOPE_MODE(&gPlayer[player]))
        {
            PLAYER_SCOPE_MODE(&gPlayer[player]) = zoom;
            playSfx2((zoom == SCOPE_ZOOM_MIN) ? SOUND_ZOOM_OUT : SOUND_ZOOM_IN, SOUND_FULL_VOLUME, SOUND_PAN_CENTRED,
                     true, -1);
        }
    }
    return true;
}
