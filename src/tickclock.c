#include "common.h"

#include "gamedefs.h"
#include "tickclock.h"

#define TICK_SECONDS      (1.0 / TICKS_PER_SECOND)
#define TICKS_AT_ONCE_MAX 4

static f64 sPendingSeconds;

s32 tickclock_advance(f64 seconds)
{
    s32 ticks = 0;

    sPendingSeconds += seconds;
    while ((sPendingSeconds >= TICK_SECONDS) && (ticks < TICKS_AT_ONCE_MAX))
    {
        sPendingSeconds -= TICK_SECONDS;
        ticks++;
    }
    /* after a stall, drop the backlog so a slow frame does not force more ticks in the next */
    if (sPendingSeconds >= TICK_SECONDS)
        sPendingSeconds = 0.0;

    return ticks;
}

void tickclock_reset(void)
{
    sPendingSeconds = 0.0;
}

f32 tickclock_get_blend(void)
{
    return (f32)(sPendingSeconds / TICK_SECONDS);
}
