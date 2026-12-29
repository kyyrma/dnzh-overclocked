#ifndef PORT_RANDOM_H
#define PORT_RANDOM_H

#include "common.h"

/* Draw here when an effect should leave krand() alone. Demos reset gRandomSeed and gPortSeed
   and check them together. Keep the order of draws and their uses stable within each stream. */
#define PORT_RANDOM_MAX      0x7FFF
#define PORT_RANDOM_BYTE_MAX 0xFF

extern u32 gPortSeed;

/* the linear congruential generator of the C standard's sample rand() */
static inline s32 port_random(void)
{
    gPortSeed = (gPortSeed * 1103515245u) + 12345u;
    return (s32)((gPortSeed >> 16) & PORT_RANDOM_MAX);
}

static inline s32 port_random_below(s32 n)
{
    return port_random() % n;
}

static inline s32 port_random_between(s32 low, s32 high)
{
    return low + port_random_below(high - low + 1);
}

static inline f32 port_random_unit(void)
{
    return (f32)port_random() / PORT_RANDOM_MAX;
}

static inline s32 port_random_byte(void)
{
    return port_random() & PORT_RANDOM_BYTE_MAX;
}

#endif
