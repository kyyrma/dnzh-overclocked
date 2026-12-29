#ifndef VOICELINE_H
#define VOICELINE_H

#include "common.h"

/* Pick any line but the last. The list ends at count or the first zero. Return zero if no other line is available. */
u16 voiceline_pick(u32 *last, const u16 *lines, s32 count);

#endif
