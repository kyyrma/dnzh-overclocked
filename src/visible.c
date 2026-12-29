#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/4600.h"
#include "code0/code0.h"

#include "coop.h"
#include "explored.h"
#include "mathutil.h"
#include "player_state.h"
#include "visible.h"

static u16 sSeen[MAXPLAYERS][SCAN_SECTOR_MAX];
static s32 sCount[MAXPLAYERS];
static u8 sSeenBits[MAXPLAYERS][BIT_BYTES(MAXSECTORS)];
static bool sListed[MAXSECTORS];

void visible_load_map(void)
{
    memset(sCount, 0, sizeof(sCount));
    memset(sSeenBits, 0, sizeof(sSeenBits));
}

void visible_store_view(void)
{
    u16 *seen;
    s32 count;
    s32 i;

    if ((gPlayerNum < 0) || (gPlayerNum >= MAXPLAYERS))
        return;

    seen = sSeen[gPlayerNum];
    count = MIN(gVisibleSectorCnt, MAXSECTORS);
    sCount[gPlayerNum] = count;
    memcpy(seen, gVisibleSectors, sizeof(u16) * count);
    memset(sSeenBits[gPlayerNum], 0, sizeof(sSeenBits[gPlayerNum]));
    for (i = 0; i < count; i++)
        if (seen[i] < MAXSECTORS)
            bit_set(sSeenBits[gPlayerNum], seen[i]);
    if (!player_is_watching_camera(&gPlayer[gPlayerNum]))
        explored_see(seen, count);
}

void visible_merge_views(void)
{
    s32 view, i;

    if (VIEW_COUNT <= 1)
        return;

    memset(sListed, 0, sizeof(sListed));
    gVisibleSectorCnt = 0;
    for (view = 0; view < VIEW_COUNT; view++)
    {
        for (i = 0; i < sCount[view]; i++)
        {
            u16 sectnum = sSeen[view][i];

            if ((sectnum >= MAXSECTORS) || sListed[sectnum])
                continue;
            sListed[sectnum] = true;
            gVisibleSectors[gVisibleSectorCnt++] = sectnum;
        }
    }
    gVisibleSectors[gVisibleSectorCnt] = -1;
}

bool visible_is_sector_seen(s16 sectnum)
{
    s32 view;

    if ((sectnum < 0) || (sectnum >= MAXSECTORS))
        return false;
    for (view = 0; view < VIEW_COUNT; view++)
        if (bit_is_set(sSeenBits[view], sectnum))
            return true;
    return false;
}
