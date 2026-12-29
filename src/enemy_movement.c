#include "anim.h"
#include "difficulty.h"
#include "player_state.h"
#include "enemy_movement.h"

/* The directional move instruction also turns stationary actors and drives special attacks.
   Only speed up the repeating ground cycles selected by the US actor scripts. */
enum {
    RUN = 1,
    RUN_PAIR = 9,
    RUN_ONE_HANDED = 15,
    WALK = 20,
    RUN_LONG = 136,
    CYBORG_RUN = 123,
    ZOMBIE_WALK = 10,
    ZOMBIE_CRAWL = 35,
    ZOMBIE_LIMP = 37,
    BROODLING_RUN = 11,
    CHIMERA_RUN = 23,
};

static bool strides(const Actor *actor, s32 family)
{
    s32 anim = ACTOR_ANIMATION_ID(actor);

    /* func_8005A240 groups pigs and grunts as 0 and enforcers as 1. */
    if ((family == 0) || (family == 1))
    {
        return (anim == RUN) || (anim == RUN_PAIR) || (anim == RUN_ONE_HANDED) || (anim == WALK) ||
               (anim == RUN_LONG) || (anim == CYBORG_RUN);
    }
    switch (ACTOR_TYPE(actor))
    {
    case BODY_ZOMBIE:
        return (anim == ZOMBIE_WALK) || (anim == ZOMBIE_CRAWL) || (anim == ZOMBIE_LIMP);
    case BODY_BROODLING:
        return anim == BROODLING_RUN;
    case BODY_CHIMERA:
        return anim == CHIMERA_RUN;
    default:
        return false;
    }
}

s32 enemy_step_speed(s16 sprite, s32 family, s32 speed)
{
    const SpriteType *spr = &gpSprite[sprite];
    const Actor *actor = sprite_actor(sprite);
    s32 percent = difficulty_movement_percent();

    /* Leave actors targeting other NPCs or props, forced paths and airborne steps alone. */
    if ((percent == 100) || (ACTOR_HEALTH(actor) <= 0) || (actor->flag & (0x1800 | 0x80000)) ||
        (SPRITE_ZVEL(spr) != 0) || player_is_in_cutscene(&gPlayer[0]) || !strides(actor, family))
        return speed;

    sprite_pose(sprite)->strideAdvance = percent - 100;
    return (speed * percent) / 100;
}

/* Actor scripts, including attacks made on the run, read the upper frame. Keep the extra
   distance in hundredths of a frame for drawing only. Blend from the last visible pose. */
void enemy_end_stride(Pose *pose)
{
    if (pose->stride == 0)
        return;
    POSE_LOWER_FRAME(pose) = (POSE_LOWER_FRAME(pose) + pose->stride / 100) % anim_frames(POSE_LOWER_ANIM(pose));
    if (POSE_UPPER_ANIM(pose) == POSE_LOWER_ANIM(pose))
        POSE_UPPER_FRAME(pose) = POSE_LOWER_FRAME(pose);
    pose->stride = 0;
}

void enemy_advance_stride(Pose *pose)
{
    if (!anim_plays_once(POSE_LOWER_ANIM(pose)))
        pose->stride = (pose->stride + pose->strideAdvance) % (100 * anim_frames(POSE_LOWER_ANIM(pose)));
    pose->strideAdvance = 0;
}
