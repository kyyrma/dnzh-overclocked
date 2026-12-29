#include "common.h"

#include "port_random.h"
#include "voiceline.h"

u16 voiceline_pick(u32 *last, const u16 *lines, s32 count)
{
    s32 i, chosen;
    s32 fresh = 0;

    for (i = 0; (i < count) && (lines[i] != 0); i++)
        if (lines[i] != *last)
            fresh++;
    if (fresh == 0)
        return 0;
    chosen = port_random_below(fresh);
    for (i = 0;; i++)
        if ((lines[i] != *last) && (chosen-- == 0))
            break;
    *last = lines[i];
    return lines[i];
}
