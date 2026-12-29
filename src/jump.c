#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"
#include "code0/pragmas.h"
#include "static/mapinfo.h"

#include "anim.h"
#include "configfile.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "jump.h"

#define WINDUP_TICKS     0
#define LAUNCH_SPEED     3072
#define JUMP_GRAVITY     320
#define AIR_PUSH         1.75f
#define AIR_STEER        0.35f
#define LAUNCH_CARRY     1.10f
#define LAUNCH_PUSH      0.25f
#define LANDING_CARRY    0.70f
#define WATER_EXIT_TICKS 8

typedef struct {
    s32 x, y;
    u8 pending;
} Carry;

typedef struct {
    Carry carry;
    bool grounded, launched;
    u8 waterExitTicks;
    s32 fallen, lastZ;
} Jumper;

static Jumper sJumpers[MAXPLAYERS];

static s32 approx_length(s32 x, s32 y)
{
    s32 longer = MAX(klabs(x), klabs(y));
    s32 shorter = MIN(klabs(x), klabs(y));

    return longer + (shorter >> 1);
}

bool jump_is_duke3d(s16 player)
{
    const Player *who = &gPlayer[player];

    /* The title's attract demos replay inputs that were recorded with the original jump. */
    if (!configDukeJump || !gNotPlayback || !player_is_on_foot(who))
        return false;
    if ((gMapNum == MAP_PROBING_THE_DEPTHS) && (PLAYER_RIDE_SPRITE(who) >= 0))
        return false;
    return !player_is_in_vent(who) && !player_is_in_water(who) && !player_is_ducking_in_cart(who) &&
           player_has_room_to_stand(who);
}

static bool airborne(s16 player)
{
    return jump_is_duke3d(player) && !player_is_on_floor(&gPlayer[player]);
}

static s32 wished_push(s16 player, s32 *x, s32 *y)
{
    const Player *who = &gPlayer[player];
    s32 ahead = PLAYER_FVEL(who);
    s32 aside = PLAYER_SVEL(who);
    s32 ang = who->ang & ANGLE_MASK;

    if ((ahead == 0) && (aside == 0))
        return 0;

    *x = (ahead * table_cos(ang)) + (aside * table_sin(ang));
    *y = (ahead * table_sin(ang)) - (aside * table_cos(ang));
    return approx_length(*x, *y);
}

static void apply_landing_carry(s16 player)
{
    Player *who = &gPlayer[player];
    Carry *kept = &sJumpers[player].carry;
    s32 landed, going;

    if (!kept->pending)
        return;
    if (!jump_is_duke3d(player))
    {
        kept->pending = false;
        return;
    }
    if (!player_is_on_floor(who))
        return;

    kept->pending = false;
    landed = approx_length(kept->x, kept->y);
    going = approx_length(who->xvect, who->yvect);
    if (going <= 0)
    {
        who->xvect = (s32)(kept->x * LANDING_CARRY);
        who->yvect = (s32)(kept->y * LANDING_CARRY);
    }
    else if (going < landed * LANDING_CARRY)
    {
        who->xvect = (s32)(who->xvect * ((landed * LANDING_CARRY) / going));
        who->yvect = (s32)(who->yvect * ((landed * LANDING_CARRY) / going));
    }
}

void jump_load_map(void)
{
    memset(sJumpers, 0, sizeof(sJumpers));
}

void jump_note_ground(s16 player)
{
    Jumper *jumper = &sJumpers[player];

    jumper->grounded = player_is_on_floor(&gPlayer[player]);
    jumper->launched = false;
}

s16 jump_windup(s16 player, s16 ticks)
{
    bool swimming = configDukeJump && gNotPlayback && player_is_at_surface(&gPlayer[player]);

    return (jump_is_duke3d(player) || swimming) ? WINDUP_TICKS : ticks;
}

s32 jump_launch(s16 player, s32 speed)
{
    Player *who = &gPlayer[player];
    Jumper *jumper = &sJumpers[player];
    s32 x, y;

    if (!jump_is_duke3d(player))
        return speed;

    jumper->launched = true;
    jumper->waterExitTicks = 0;
    jumper->carry.pending = false;
    who->xvect = (s32)(who->xvect * LAUNCH_CARRY);
    who->yvect = (s32)(who->yvect * LAUNCH_CARRY);
    if (wished_push(player, &x, &y) > 0)
    {
        who->xvect += (s32)(x * LAUNCH_PUSH);
        who->yvect += (s32)(y * LAUNCH_PUSH);
    }
    return LAUNCH_SPEED;
}

void jump_land_and_fall(s16 player)
{
    Player *who = &gPlayer[player];
    Jumper *jumper = &sJumpers[player];
    bool landed = !jumper->grounded && player_is_on_floor(who);

    if (player_is_on_floor(who) || (who->zvect <= 0))
        jumper->fallen = 0;
    else
        jumper->fallen += who->zvect;
    jumper->lastZ = who->zpos;

    if (player_is_underwater(who) || player_is_at_surface(who))
        jumper->waterExitTicks = WATER_EXIT_TICKS;
    else if (jumper->waterExitTicks > 0)
        jumper->waterExitTicks--;

    if (!jump_is_duke3d(player))
    {
        jumper->carry.pending = false;
        return;
    }

    if (landed)
    {
        PLAYER_JUMP_HELD(who) = (input_game_action(player, GAME_ACTION_JUMP) != 0);
        jumper->carry.x = who->xvect;
        jumper->carry.y = who->yvect;
        jumper->carry.pending = approx_length(who->xvect, who->yvect) > 0;
    }
    else if (!player_is_on_floor(who))
        jumper->carry.pending = false;

    if (!player_is_on_floor(who) && !jumper->launched && (jumper->waterExitTicks == 0))
        who->zvect += JUMP_GRAVITY - PLAYER_GRAVITY;
}

void jump_push(s16 player)
{
    Player *who = &gPlayer[player];
    s32 x, y;

    if (!airborne(player) || (wished_push(player, &x, &y) <= 0))
        return;

    who->xvect += (s32)(x * (AIR_PUSH - 1.0f));
    who->yvect += (s32)(y * (AIR_PUSH - 1.0f));
}

void jump_steer(s16 player)
{
    Player *who = &gPlayer[player];
    s32 x, y, wished, going;

    apply_landing_carry(player);
    if (!airborne(player))
        return;
    wished = wished_push(player, &x, &y);
    if (wished <= 0)
        return;

    going = approx_length(who->xvect, who->yvect);
    if (going <= 0)
        return;

    who->xvect += (s32)(((((f32)x * going) / wished) - who->xvect) * AIR_STEER);
    who->yvect += (s32)(((((f32)y * going) / wished) - who->yvect) * AIR_STEER);
}

/* the speed the game's own gravity gives after the same drop, which its fall damage was made for */
s32 jump_landing_speed(s16 player, s32 speed)
{
    const Jumper *jumper = &sJumpers[player];
    s32 fallen = jumper->fallen + CLAMP(gPlayer[player].zpos - jumper->lastZ, 0, speed);
    s32 ticks = 0;

    if (!configDukeJump || !gNotPlayback)
        return speed;
    while ((PLAYER_GRAVITY * ticks * (ticks + 1)) / 2 < fallen)
        ticks++;
    return MIN(speed, PLAYER_GRAVITY * ticks);
}

bool jump_runs_on(s16 player)
{
    return jump_is_duke3d(player) && ((PLAYER_FVEL(&gPlayer[player]) != 0) || (PLAYER_SVEL(&gPlayer[player]) != 0));
}

void jump_legs(s16 player, bool leaving, Anim **moving, Anim **still)
{
    if (jump_is_duke3d(player) && leaving && (*moving == &gAnimJumpRunning))
        *still = &gAnimJumpRunning;
}
