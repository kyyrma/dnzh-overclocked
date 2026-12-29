#include "snapshot_sections.h"

#include "common.h"
#include "code0/main.h"
#include "code0/4590.h"
#include "code0/64530.h"
#include "code0/7F6A0.h"
#include "code0/8E670.h"
#include "code0/9410.h"
#include "code0/code0.h"
#include "audio/playback.h"

#include "coop.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "cutscene_skip.h"

#define SKIP_GRACE_TICKS     10
#define OPENING_WINDOW_TICKS (3 * TICKS_PER_SECOND)
#define SKIP_FADE_TICKS      30

#define FAST_FADE_TICKS      8
#define FAST_SETTLE_TICKS    2
#define FAST_TICKS_MAX       (180 * TICKS_PER_SECOND)
#define FADE_OPAQUE          255

/* Reloading with gLevelRestarted set suppresses type 5 sector triggers (code0/64530.c).
   Once detected, the opening scene stays eligible for restart until it ends. */
typedef enum {
    OPENING_WAITING,
    OPENING_IN_CUTSCENE,
    OPENING_DISARMED,
} OpeningState;

/* Skip later cutscenes by running their scripts behind a black screen with the sound off. */
typedef enum {
    FAST_OFF,
    FAST_FADING,
    FAST_RUNNING,
} FastForward;

static s32 sLoadTick = -1;
static OpeningState sOpening = OPENING_DISARMED;
static bool sReloading;
static bool sStartWasDown;
static FastForward sFast = FAST_OFF;
static s32 sFastTicks;
static s32 sFastSettle;

static void stop_fast_forward(void)
{
    playback_set_silent(false);
    sFast = FAST_OFF;
}

static bool can_skip_now(void)
{
    if (!configSkipCutscenes || (gGameState != GAME_STATE_PLAY) || !CAMPAIGN || (gInPauseMenu != 0))
        return false;
    return gLevelExitCountdown == LEVEL_EXIT_IDLE;
}

static void start_fast_forward(void)
{
    input_suppress_held();
    sFast = FAST_FADING;
    sFastTicks = 0;
    sFastSettle = 0;
}

void cutscene_skip_load_map(void)
{
    sLoadTick = gGameTicks;
    sStartWasDown = false;
    sOpening = sReloading ? OPENING_DISARMED : OPENING_WAITING;
    sReloading = false;
    stop_fast_forward();
}

void cutscene_skip_tick(void)
{
    bool inCutscene = player_is_in_cutscene(&gPlayer[0]);
    bool startDown = input_start_down(0) || input_action_down(ACT_SKIP_CUTSCENE);
    bool startEdge;
    s32 elapsed;
    s32 death;
    s16 player;

    for (player = 1; gCoop && (player < gPlayerCount); player++)
        startDown = startDown || input_start_down(player) || input_player_down(player, ACT_SKIP_CUTSCENE);

    startEdge = input_went_down(startDown, &sStartWasDown);

    if (sFast != FAST_OFF)
        return;
    if (sOpening == OPENING_DISARMED)
    {
        if (startEdge && can_skip_now() && inCutscene && !player_is_dead(&gPlayer[0]))
            start_fast_forward();
        return;
    }

    elapsed = gGameTicks - sLoadTick;
    if ((sOpening == OPENING_WAITING) && (elapsed > OPENING_WINDOW_TICKS))
        sOpening = OPENING_DISARMED;
    else if (elapsed >= SKIP_GRACE_TICKS)
    {
        if (inCutscene)
            sOpening = OPENING_IN_CUTSCENE;
        else if (sOpening == OPENING_IN_CUTSCENE)
            sOpening = OPENING_DISARMED;
    }

    if ((sOpening == OPENING_DISARMED) || !startEdge || !can_skip_now())
        return;

    /* Solo also offers an early restart on death. In co-op, Start belongs to the respawn or death menu. */
    death = PLAYER_DEATH_STATE(&gPlayer[0]);
    if (death != 0)
    {
        if (gCoop || (death == DEATH_STATE_CRUSHED) || (death == DEATH_STATE_TIME_UP) || (death == DEATH_STATE_SCRIPTED))
            return;
    }
    else if (!inCutscene)
        return;

    sOpening = OPENING_DISARMED;
    sReloading = true;
    input_suppress_held();
    gLevelRestarted = 1;
    gDrawWorld = 0;
    gInPauseMenu = 0;
    clearMenuObjects();
    gClearScreen = 1;
    startFadeOut(SKIP_FADE_TICKS, FADE_THEN_RELOAD_MAP);
}

void cutscene_skip_after_tick(void)
{
    bool playing;

    if (sFast == FAST_OFF)
        return;
    if (gGameState != GAME_STATE_PLAY)
    {
        stop_fast_forward();
        return;
    }

    sFastTicks++;
    playing = player_is_in_cutscene(&gPlayer[0]) || (gLevelExitCountdown != LEVEL_EXIT_IDLE);
    if (sFast == FAST_FADING)
    {
        if (!playing)
        {
            stop_fast_forward();
            return;
        }
        setScreenFlash(SCREEN_FLASH_WHOLE, 0, 0, 0, (FADE_OPAQUE * sFastTicks) / FAST_FADE_TICKS);
        if (sFastTicks < FAST_FADE_TICKS)
            return;
        sFast = FAST_RUNNING;
        sFastTicks = 0;
        playback_set_silent(true);
        return;
    }

    playback_skip_tick();
    setScreenFlash(SCREEN_FLASH_WHOLE, 0, 0, 0, FADE_OPAQUE);
    sFastSettle = playing ? 0 : (sFastSettle + 1);
    if ((sFastSettle >= FAST_SETTLE_TICKS) || (sFastTicks >= FAST_TICKS_MAX))
        stop_fast_forward();
}

bool cutscene_skip_is_fast_forwarding(void)
{
    return sFast == FAST_RUNNING;
}

bool cutscene_skip_is_reloading(void)
{
    return sReloading;
}

bool cutscene_skip_is_level_settled(void)
{
    return (gLevelRestarted != 0) || ((gGameTicks - sLoadTick) >= SKIP_GRACE_TICKS);
}
