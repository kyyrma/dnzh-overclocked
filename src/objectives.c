#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/debug.h"
#include "code0/pragmas.h"
#include "code0/code0.h"
#include "static/mapinfo.h"

#include "automap.h"
#include "computer.h"
#include "configfile.h"
#include "framing.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "objectiveinfo.h"
#include "player_state.h"
#include "port.h"
#include "objectives.h"

#define SHOWN_TICKS    (5 * TICKS_PER_SECOND)
#define TURN_TICKS     8
#define TURN_TOLERANCE 64

typedef struct {
    s32 ticksLeft, yawLeft, pitchLeft;
    s16 expectedYaw, expectedPitch;
    s16 slot, point;
} Turn;

static Objective sMarks[MAXPLAYERS][OBJECTIVE_SLOTS];
static s16 sPoint[MAXPLAYERS][OBJECTIVE_SLOTS];
static Turn sTurns[MAXPLAYERS];
static s32 sShownUntil[MAXPLAYERS];

void objectives_reset_view(void)
{
    memset(sMarks, 0, sizeof(sMarks));
    memset(sPoint, 0, sizeof(sPoint));
    memset(sTurns, 0, sizeof(sTurns));
    memset(sShownUntil, 0, sizeof(sShownUntil));
}

bool objectives_are_shown(s16 player)
{
    if ((configObjectiveMarkers == OBJECTIVES_OFF) || !player_is_in_campaign_play(player))
        return false;
    return (configObjectiveMarkers == OBJECTIVES_ALWAYS) || (gGameTicks < sShownUntil[player]);
}

const Objective *objectives_mark(s16 player, s32 slot)
{
    if (!sMarks[player][slot].name || !player_is_in_campaign_play(player))
        return NULL;
    return &sMarks[player][slot];
}

static void update_mark(s16 player, s32 slot, const ObjectiveChain *chain)
{
    const Player *who = &gPlayer[player];
    s32 index = objectives_advance(player, slot, chain);
    const ObjectiveWaypoint *at = &chain->points[index];
    const char *name = (at->label && !at->shared) ? at->label : chain->label;
    s32 i;

    sPoint[player][slot] = index;
    /* Only authored shared hints merge. A lone remaining objective keeps its individual name. */
    for (i = 1; at->shared && (i < slot); i++)
    {
        Objective *other = &sMarks[player][i];

        if (other->name && (other->x == at->x) && (other->y == at->y) && (other->z == at->z))
        {
            other->name = at->label;
            return;
        }
    }
    sMarks[player][slot] = (Objective){ name,
                                        at->x,
                                        at->y,
                                        at->z,
                                        distance_3d(who->xpos, who->ypos, who->zpos, at->x, at->y, at->z),
                                        index == chain->count - 1 };
}

static bool can_turn(s16 player)
{
    const Player *who = &gPlayer[player];

    return player_has_hands_free(who) && !automap_is_open(player) && !computer_is_open(player) &&
           !input_turn_axis(player) && !input_look_axis(player);
}

/* Prefer a direction the player is already looking towards. Revealing the hints again must not restart a turn. */
static void face_objective(s16 player)
{
    const Player *who = &gPlayer[player];
    Turn *turn = &sTurns[player];
    s32 slot, best = ANGLE_HALF_TURN + 1;

    if (turn->ticksLeft || !can_turn(player))
        return;
    for (slot = 1; slot < OBJECTIVE_SLOTS; slot++)
    {
        const Objective *mark = objectives_mark(player, slot);
        s32 x, y, yaw, pitch;
        f32 across, rise;

        if (!mark)
            continue;
        x = mark->x - who->xpos;
        y = mark->y - who->ypos;
        across = sqrtf(((f32)x * x) + ((f32)y * y));
        yaw = (across < PLAYER_EYE_LEVEL / HEIGHT_PER_LENGTH) ? 0 : angle_delta(who->ang, getAngle(x, y));
        rise = (mark->z - who->zpos) / (f32)HEIGHT_PER_LENGTH;
        pitch = who->third_person ? 0 : (s32)(atan2f(rise, across) * ANGLE_PER_RADIAN) - PLAYER_LOOK_PITCH(who);
        if ((klabs(yaw) < TURN_TOLERANCE) && (klabs(pitch) < TURN_TOLERANCE))
        {
            turn->ticksLeft = 0;
            return;
        }
        if (klabs(yaw) < best)
        {
            best = klabs(yaw);
            *turn = (Turn){ TURN_TICKS, yaw, pitch, who->ang, PLAYER_LOOK_PITCH(who), slot, sPoint[player][slot] };
        }
    }
}

static void turn_tick(s16 player)
{
    Player *who = &gPlayer[player];
    Turn *turn = &sTurns[player];
    s32 yaw, pitch;

    if (!turn->ticksLeft)
        return;
    /* A mouse motion or a new landmark during the turn returns control immediately. */
    if (!can_turn(player) || (who->ang != turn->expectedYaw) || (PLAYER_LOOK_PITCH(who) != turn->expectedPitch) ||
        !sMarks[player][turn->slot].name || (sPoint[player][turn->slot] != turn->point))
    {
        turn->ticksLeft = 0;
        return;
    }
    yaw = turn->yawLeft / turn->ticksLeft;
    pitch = turn->pitchLeft / turn->ticksLeft;
    turn->ticksLeft--;
    turn->yawLeft -= yaw;
    turn->pitchLeft -= pitch;
    who->ang = (who->ang + yaw) & ANGLE_MASK;
    gpSprite[PLAYER_SPRITE(who)].ang = who->ang;
    if (!who->third_person)
        PLAYER_LOOK_PITCH(who) = framing_clamp_look_pitch(player, PLAYER_LOOK_PITCH(who) + pitch);
    turn->expectedYaw = who->ang;
    turn->expectedPitch = PLAYER_LOOK_PITCH(who);
}

void objectives_tick(void)
{
    s16 player;
    s32 slot;

    if (!CAMPAIGN || (gGameState != GAME_STATE_PLAY))
        return;
    for (player = 0; player < gPlayerCount; player++)
    {
        memset(sMarks[player], 0, sizeof(sMarks[player]));
        if (!player_is_in_campaign_play(player))
        {
            if (player_is_dead(&gPlayer[player]))
                objectives_reset_player(player);
            sTurns[player].ticksLeft = 0;
            sShownUntil[player] = 0;
            continue;
        }
        for (slot = 1; slot < OBJECTIVE_SLOTS; slot++)
        {
            const ObjectiveChain *chain = objectives_current_chain(player, slot);

            if (chain)
                update_mark(player, slot, chain);
        }
        if (configObjectiveMarkers == OBJECTIVES_OFF)
        {
            sTurns[player].ticksLeft = 0;
            sShownUntil[player] = 0;
        }
        turn_tick(player);
    }
}

void objectives_frame(void)
{
    s16 player;

    for (player = 0; player < gPlayerCount; player++)
    {
        if (input_player_pressed(player, ACT_OBJECTIVES) && player_is_in_campaign_play(player) &&
            (configObjectiveMarkers != OBJECTIVES_OFF))
        {
            sShownUntil[player] = gGameTicks + SHOWN_TICKS;
            face_objective(player);
        }
    }
}
