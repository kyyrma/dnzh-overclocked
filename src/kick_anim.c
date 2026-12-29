#include "snapshot_sections.h"

#include "common.h"

#include "anim.h"
#include "gamenames.h"
#include "kick_anim.h"

#define KICK_KNEE_UP_FRAME  8.0f
#define KICK_SPRUNG_FRAME   6.0f
#define KICK_STRUCK_FRAME   10.5f
#define KICK_HELD_FRAME     13.0f
#define KICK_FOLDED_FRAME   18.0f
#define KICK_LOWERING_FRAME 15.0f

#define LEAN_STRUCK  ANIM_TURN(-18.0f)
#define KNEE_GIVE    ANIM_TURN(22.0f)
#define GIVE_UPRIGHT 0.35f
#define HEAD_SHARE   0.6f
#define ARMS_SHARE   0.35f
#define HIPS_BACK    2.0f
#define HIPS_DOWN    6.0f

typedef ANIM_FRAMES(KICK_FRAMES) Frames;

static const struct {
    f32 chamber, struck, fold, footCocked, footStruck;
} sLegs[KICK_SIDES] = {
    [KICK_OUTSIDE] = { ANIM_TURN(-132.0f), ANIM_TURN(-98.0f), ANIM_TURN(128.0f), ANIM_TURN(-5.0f), ANIM_TURN(-12.0f) },
    [KICK_INSIDE] = { ANIM_TURN(-118.0f), ANIM_TURN(-110.0f), ANIM_TURN(105.0f), ANIM_TURN(-25.0f), ANIM_TURN(-25.0f) },
};

static Frames sFrames[HOLD_COUNT][KICK_SIDES];
static Anim sKicks[HOLD_COUNT][KICK_SIDES];

static void brace(Anim *kick, s32 frame, f32 raised, f32 thrust)
{
    f32 out = raised * thrust;
    f32 lean = out * LEAN_STRUCK;
    f32 give = raised * (GIVE_UPRIGHT + ((1.0f - GIVE_UPRIGHT) * thrust)) * KNEE_GIVE;

    anim_pitch(kick, LIMB_PELVIS, frame, lean);
    anim_pitch(kick, LIMB_RIGHT_THIGH, frame, -lean);
    anim_pitch(kick, LIMB_LEFT_THIGH, frame, -lean - give);
    anim_pitch(kick, LIMB_LEFT_SHIN, frame, 2.0f * give);
    anim_pitch(kick, LIMB_LEFT_FOOT, frame, -give);
    anim_pitch(kick, LIMB_HEAD, frame, -lean * HEAD_SHARE);
    anim_pitch(kick, LIMB_LEFT_UPPER_ARM, frame, -lean * ARMS_SHARE);
    anim_pitch(kick, LIMB_RIGHT_UPPER_ARM, frame, -lean * ARMS_SHARE);
    ROOT_KEY_Y(&ANIM_ROOT_KEYS(kick)[frame]) -= (s16)(out * HIPS_BACK);
    ROOT_KEY_Z(&ANIM_ROOT_KEYS(kick)[frame]) -= (s16)((give / KNEE_GIVE) * HIPS_DOWN);
}

static void build_kick(Hold hold, KickSide side)
{
    Anim *kick = &sKicks[hold][side];
    f32 chamber = sLegs[side].chamber;
    f32 footCocked = sLegs[side].footCocked;
    s32 frame;

    anim_make(kick, &sFrames[hold][side], KICK_FRAMES, ANIM_PLAYS_ONCE);
    anim_freeze(kick, anim_stand(hold), 0);
    for (frame = 0; frame < KICK_FRAMES; frame++)
    {
        f32 raised =
            anim_ease(frame, 0.0f, KICK_KNEE_UP_FRAME) - anim_ease(frame, KICK_LOWERING_FRAME, KICK_FRAMES - 1.0f);
        f32 thrust = anim_ease(frame, KICK_SPRUNG_FRAME, KICK_STRUCK_FRAME) -
                     anim_ease(frame, KICK_HELD_FRAME, KICK_FOLDED_FRAME);
        f32 foot = footCocked + ((sLegs[side].footStruck - footCocked) * thrust);

        anim_pitch(kick, LIMB_RIGHT_THIGH, frame, raised * (chamber + ((sLegs[side].struck - chamber) * thrust)));
        anim_pitch(kick, LIMB_RIGHT_SHIN, frame, raised * sLegs[side].fold * (1.0f - thrust));
        anim_pitch(kick, LIMB_RIGHT_FOOT, frame, raised * foot);
        if (side == KICK_OUTSIDE)
            brace(kick, frame, raised, thrust);
    }
}

Anim *kick_anim_of(Hold hold, KickSide side)
{
    if (sKicks[hold][side].ramaddr == NULL)
        build_kick(hold, side);
    return &sKicks[hold][side];
}

bool kick_anim_is_kick(const Anim *anim)
{
    s32 hold, side;

    for (hold = 0; hold < HOLD_COUNT; hold++)
        for (side = 0; side < KICK_SIDES; side++)
            if (anim == &sKicks[hold][side])
                return true;
    return false;
}

Anim *kick_anim_at(s32 index)
{
    return kick_anim_of(index / KICK_SIDES, index % KICK_SIDES);
}
