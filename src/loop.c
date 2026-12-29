#include "common.h"
#include "audio/muffle.h"
#include "audio/playback.h"
#include "code0/4600.h"
#include "code0/7F6A0.h"
#include "code0/9410.h"
#include "code0/37090.h"
#include "code0/engine.h"
#include "code1/code1.h"
#include "code1/EB300.h"

#include "automap.h"
#include "cheats.h"
#include "computer.h"
#include "coop.h"
#include "cutscene_skip.h"
#include "demo.h"
#include "devtool.h"
#include "font.h"
#include "framing.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "image.h"
#include "inventory.h"
#include "levels.h"
#include "lights.h"
#include "debugmenu.h"
#include "mouselook.h"
#include "movers.h"
#include "objectives.h"
#include "options.h"
#include "photo.h"
#include "player_state.h"
#include "pose.h"
#include "profile.h"
#include "savegame.h"
#include "flicker.h"
#include "smooth.h"
#include "subtitles.h"
#include "textures.h"
#include "tickclock.h"
#include "weapon_select.h"
#include "wheel.h"
#include "loop.h"

#define FAST_TICKS_PER_FRAME 120

u8 gNewTick;

/* the tick's sprite pass runs in gVisibleSectors, which the original left as the last view's scan */
static void scan_last_view_sectors(void)
{
    s16 sector;

    if ((gGameState != GAME_STATE_PLAY) || (gpSector == NULL))
        return;

    gPlayerNum = VIEW_COUNT - 1;
    sector = PLAYER_VIEW_SECTNUM(&gPlayer[gPlayerNum]);
    if ((sector < 0) || (sector >= gNumSectors))
        return;

    setGlobalView();
    scanSectors(gGlobalPosX, gGlobalPosY, gGlobalPosZ, gGlobalAng, gGlobalSectnum);
}

static void load_requested_map(void)
{
    if (!gMapLoadRequest)
        return;

    switch (gMapLoadRequest)
    {
    case MAP_LOAD_NEXT_DEMO:
        startNextDemo();
        break;
    case MAP_LOAD_RECORD_DEMO:
        startDemoRecording();
        break;
    case MAP_LOAD_FIRST_DEMO:
        gClearScreen = 0;
        unblankVideo();
        gMapStartDelay = 0;
        startNextDemo();
        break;
    }
    loadMap(gLoadMapNum);
    gMapLoadRequest = 0;
    gDrawWorld = 1;
}

static void run_tick(void)
{
    cheats_tick();
    levels_tick();
    load_requested_map();

    gRetraceCount += RETRACES_PER_TICK;
    gRngSeed += RETRACES_PER_TICK;
    if (gPendingProcDelay != 0)
        gPendingProcDelay--;

    scan_last_view_sectors();
    tickGame();
    if ((gGameState != GAME_STATE_PLAY) || ((gMapStartDelay == 0) && (gInPauseMenu != 0)))
        tickMenuObjects();
    gNewTick = 1;
}

void loop_frame(double seconds)
{
    s32 ticks;
    s32 fastTicks = FAST_TICKS_PER_FRAME;

    profile_phase(PROFILE_FEATURES);
    photo_frame(seconds);
    options_vanilla_frame();
    if (!photo_is_free_camera())
    {
        wheel_frame();
        automap_frame();
        objectives_frame();
        computer_frame();
        inventory_frame();
        weapon_select_frame();
        options_toggle_view_frame();
        mouselook_frame();
        savegame_frame();
    }
    font_frame();
    muffle_frame();
    ticks = tickclock_advance(seconds * wheel_get_time_scale() * photo_get_time_scale());
    profile_phase(PROFILE_AUDIO);
    playback_advance(seconds);
    profile_phase(PROFILE_TICK);
    for (;;)
    {
        if (cutscene_skip_is_fast_forwarding() ? (fastTicks-- <= 0) : (ticks-- <= 0))
            break;
        profile_count(PROFILE_TICKS, 1);
        demo_before_tick();
        devtool_tick();
        lights_before_tick();
        smooth_before_tick();
        movers_before_tick();
        pose_before_tick();
        mouselook_before_tick();
        run_tick();
        cutscene_skip_after_tick();
        subtitles_tick();
        lights_after_tick();
        smooth_after_tick();
        flicker_after_tick();
        movers_after_tick();
        demo_after_tick();
        if (demo_has_started_this_tick())
            break;
    }
}

void loop_draw(void)
{
    s32 rngSeed;
    s32 randomSeed;

    /* Menu edits are complete and no display list refers to the old pictures. */
    textures_frame();
    smooth_apply(tickclock_get_blend());
    flicker_apply(tickclock_get_blend());
    framing_apply();
    photo_before_draw();

    /* a draw must not advance the random seeds */
    rngSeed = gRngSeed;
    randomSeed = gRandomSeed;
    /* prevents screen effects from piling, because the port draws more often than the original tick */
    keepScreenFlash(false);
    gModelMatrixCount = 0;
    automap_begin_draw();
    image_begin_frame();
    beginFrame();
    drawFrame();
    gDPFullSync(gpDisplayList++);
    gSPEndDisplayList(gpDisplayList++);
    gRngSeed = rngSeed;
    gRandomSeed = randomSeed;
    keepScreenFlash(true);
    gNewTick = 0;

    photo_after_draw();
    framing_restore();
    flicker_restore();
    smooth_restore();
}

void loop_before_swap(void)
{
    debugmenu_draw();
    savegame_after_draw();
    photo_save_capture();
}
