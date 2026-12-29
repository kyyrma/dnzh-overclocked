#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/engine.h"

#include "gamedefs.h"
#include "mathutil.h"
#include "explored.h"

static u8 sSeen[BIT_BYTES(MAXSECTORS)];

void explored_forget(void)
{
    memset(sSeen, 0, sizeof(sSeen));
}

void explored_see(const u16 *sectors, s32 count)
{
    s32 i;

    for (i = 0; i < count; i++)
        if (sectors[i] < MAXSECTORS)
            bit_set(sSeen, sectors[i]);
}

bool explored_has_seen(s16 sector)
{
    return (sector >= 0) && (sector < MAXSECTORS) && bit_is_set(sSeen, sector);
}
