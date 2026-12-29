#ifndef ANIM_H
#define ANIM_H

#include "common.h"
#include "code0/17B30.h"
#include "code0/code0.h"
#include "code0/pragmas.h"
#include "code0/data/D8D20.h"
#include "limbs.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"

#define ANIM_PLAYS_ONCE    1
#define ANIM_TURN(degrees) ((degrees) * (POSE_FULL_TURN / 360.0f))

#define ANIM_FRAMES(count)                                                                                             \
    struct {                                                                                                           \
        RootKey root[count];                                                                                           \
        LimbKey limbs[LIMB_COUNT][count];                                                                              \
    }

typedef enum { HOLD_BARE, HOLD_ONE_HANDED, HOLD_PAIR, HOLD_LONG, HOLD_COUNT } Hold;
typedef enum { SIDESTEP_RIGHT, SIDESTEP_LEFT, SIDESTEP_COUNT } Sidestep;

static inline s32 anim_frames(const Anim *anim)
{
    return klabs(ANIM_FRAME_COUNT(anim));
}

static inline LimbKey *anim_limb(const Anim *anim, s32 limb, s32 frame)
{
    return &ANIM_LIMB_KEYS(anim)[frame + (limb * anim_frames(anim))];
}

static inline void anim_pitch(const Anim *anim, s32 limb, s32 frame, f32 by)
{
    LIMB_KEY_PITCH(anim_limb(anim, limb, frame)) += (s16)by;
}

static inline bool anim_among(const Anim *anim, Anim *const *list, s32 count)
{
    s32 i;

    for (i = 0; i < count; i++)
        if (anim == list[i])
            return true;
    return false;
}

static inline bool anim_plays_once(const Anim *anim)
{
    return (anim != NULL) && (ANIM_FLAGS(anim) & ANIM_PLAYS_ONCE);
}

static inline f32 anim_ease(f32 at, f32 from, f32 to)
{
    f32 along = CLAMP((at - from) / (to - from), 0.0f, 1.0f);

    return along * along * (3.0f - (2.0f * along));
}

s32 anim_count(void);
Anim *anim_at(s32 index);
bool anim_original(s32 index);
bool anim_fits(const Anim *anim, const Skeleton *body);
Anim *anim_idle(const Skeleton *body);

Anim *anim_stand(Hold hold);
bool anim_hold_of(const Anim *stand, Hold *hold);
bool anim_aims(const Anim *anim);
bool anim_runs(const Anim *anim);
bool anim_is_leap(const Anim *anim);
Anim *anim_sidestep(Sidestep side);
bool anim_sidesteps(const Anim *anim, Sidestep *side);
void anim_make(Anim *made, void *frames, s32 count, s16 flags);
void anim_freeze(Anim *made, Anim *posed, s32 frame);
void anim_turned_from(const Anim *legs, s32 frame, Anim *square, s16 *turned);
Anim *anim_fired_standing(const Anim *fired);
bool anim_is_pump(const Anim *anim);
bool anim_is_lever(const Anim *anim);
void anim_hurry_blend(Pose *pose, bool upper, s16 blend);

#endif
