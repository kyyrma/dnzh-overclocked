#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code1/EB300.h"
#include "static/mapinfo.h"
#include "libmus.h"

#include "gamenames.h"
#include "menu_game.h"
#include "player_state.h"
#include "levels.h"

static s32 sPendingMap = -1;

int levels_get_count(void)
{
    return TOTAL_MAP_COUNT;
}

const char *levels_get_name(int level)
{
    return ((level >= 0) && (level < TOTAL_MAP_COUNT)) ? gMapChapter[level].mapname : "";
}

int levels_get_playing(void)
{
    return (gGameState == GAME_STATE_PLAY) ? gMapNum : -1;
}

bool levels_can_load(void)
{
    return (gGameState == GAME_STATE_TITLE) || (gGameState == GAME_STATE_PLAY);
}

void levels_request_load(int level)
{
    if ((level >= 0) && (level < TOTAL_MAP_COUNT))
        sPendingMap = level;
}

void levels_tick(void)
{
    if ((sPendingMap < 0) || !levels_can_load())
        return;

    MusStop(MUSFLAG_EFFECTS | MUSFLAG_SONGS, 0);
    menu_game_start_map(sPendingMap);
    sPendingMap = -1;
}
