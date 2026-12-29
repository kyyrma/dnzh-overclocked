#include "snapshot_sections.h"

#include "common.h"
#include "code0/pragmas.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "options.h"
#include "player_state.h"
#include "autocenter.h"

#define DELAY_TICKS  (TICKS_PER_SECOND / 2)
#define EASE_DIVISOR 16
#define EASE_MIN     2

static s32 sQuietTicks[MAXPLAYERS];
static s16 sLastPitch[MAXPLAYERS];

static bool is_looking(s16 player)
{
    return (input_player_value(player, ACT_LOOK_UP) > 0.0f) || (input_player_value(player, ACT_LOOK_DOWN) > 0.0f) ||
           (PLAYER_LOOK_PITCH(&gPlayer[player]) != sLastPitch[player]);
}

static bool can_level(s16 player)
{
    const Player *who = &gPlayer[player];
    bool moving = (PLAYER_FVEL(who) != 0) || (PLAYER_SVEL(who) != 0);

    return moving && player_is_on_foot(who) && !player_is_scoped(who) && (PLAYER_ZOOM(who) == FULL_VIEW_ZOOM);
}

void autocenter_tick(s16 player)
{
    Player *who = &gPlayer[player];
    s32 pitch = PLAYER_LOOK_PITCH(who);
    s32 step;

    if (!options_has_autocenter(player) || is_looking(player) || !can_level(player))
        sQuietTicks[player] = 0;
    else
        sQuietTicks[player]++;

    if (sQuietTicks[player] > DELAY_TICKS)
    {
        step = MAX(klabs(pitch) / EASE_DIVISOR, EASE_MIN);
        pitch = (pitch > 0) ? MAX(pitch - step, 0) : MIN(pitch + step, 0);
        PLAYER_LOOK_PITCH(who) = pitch;
    }
    sLastPitch[player] = PLAYER_LOOK_PITCH(who);
}
