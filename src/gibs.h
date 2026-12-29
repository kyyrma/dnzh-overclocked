#ifndef GIBS_H
#define GIBS_H

#include "common.h"
#include "code0/engine.h"

/* clipMove's z and its floor and ceiling distances for a gib, in map z */
#define GIBS_CLIP_Z_ABOVE_ORIGIN 0x400
#define GIBS_CLIP_HEADROOM       0x100

enum {
    STAT_PORT_FIRST = 995,
    STAT_FLYING_GIB = STAT_PORT_FIRST,
    STAT_MIST_BURSTING,
    STAT_MIST_CREEPING,
    STAT_FADING,
    STAT_AT_REST,
};

#define GIBS_IN_FLIGHT_STAT_COUNT 2
#define GIBS_AT_REST_STATS        STAT_AT_REST, STAT_FADING

extern const s16 gGibsInFlightStats[GIBS_IN_FLIGHT_STAT_COUNT];

enum { GIBS_FLESH = 1, GIBS_PUFF_TRAIL = 2, GIBS_HALF_PIXEL_BLOOD = 4 };

/* flesh is thrown at its own speeds, and everything else at launchPercent of the game's */
typedef struct {
    s16 first, last;
    u8 flags;
    u8 launchPercent;
} GibType;

const GibType *gibs_find_type(s16 picnum);
void gibs_tick(void);
void gibs_on_thrown(s16 piece, const SpriteType *from);
s16 gibs_throw_one(SpriteType *from, s16 picnum);
void gibs_move(s16 sprite, s32 dx, s32 dy);
bool gibs_try_bounce_off_floor(s16 sprite);
bool gibs_try_land_flying(s16 sprite);
void gibs_land_body(s16 sprite);
bool gibs_try_keep_effect(s16 sprite);
bool gibs_try_drop_debris(s16 sprite);
void gibs_uncount_effect(s16 sprite);
s16 gibs_pick_release(s16 stat, bool (*counts)(s16 sprite), s32 (*classOf)(s16 sprite));
bool gibs_is_bmf_burst(s32 damageType);
bool gibs_is_burst(s32 damageType);
void gibs_squish(s16 sprite);
void gibs_throw_green_chunks(s16 sprite, s32 count);
void gibs_on_egg_burst(s16 sprite);

#endif
