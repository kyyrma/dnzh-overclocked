#include "snapshot_sections.h"
#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/engine.h"
#include "code0/code0.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "player_state.h"
#include "samples.h"
#include "subtitles.h"
#include "textures.h"
#include "use.h"
#include "voiceline.h"
#include "duketalk.h"

#define GIB_DUKETALK_COOLDOWN_TICKS (20 * TICKS_PER_SECOND)
#define DUKETALK_COOLDOWN_TICKS      (2 * TICKS_PER_SECOND)

static const u16 sGibLines[] = {
    SOUND_DUKE_WHOA_MAMA,       SOUND_DUKE_WHO_WANTS_SOME,       SOUND_DUKE_COME_GET_SOME,
    SOUND_DUKE_COOL,            SOUND_DUKE_RIP_EM_A_NEW_ONE,     SOUND_DUKE_BLOW_IT_OUT,
    SOUND_DUKE_SEE_YOU_IN_HELL, SOUND_DUKE_WHATS_THE_DIFFERENCE, SOUND_DUKE_WHAT_A_MESS,
    SOUND_DUKE_HAIL_TO_THE_KING, SOUND_DUKE_GET_MEDIEVAL,
};

static const u16 sFriendlyFireLines[] = {
    SOUND_DUKE_CHECK_MY_FIRE, SOUND_DUKE_WHAT_A_WASTE, SOUND_DUKE_DAMN, SOUND_DUKE_HONOR_GUARD,
};

static u32 sLastLine;
static s32 sGibDukeTalkCooldown;
static s32 sDukeTalkCooldown;

static const PropChoices *sprite_duketalk(s16 sprite)
{
    const SpriteType *spr;
    const PropChoices *lines;

    if (!configMoreInteractions || (sprite < 0) || (sprite >= MAXSPRITES))
        return NULL;
    spr = &gpSprite[sprite];
    if (sprite_is_free(spr) || (spr->cstat & CSTAT_INVISIBLE))
        return NULL;
    if (!(spr->cstat & CSTAT_MODEL))
        return textures_duketalk(spr->picnum);
    lines = &use_prop(sprite)->sounds[PROP_DUKETALK];
    return lines->count ? lines : NULL;
}

static const PropChoices *wall_duketalk(s16 wall)
{
    const PropChoices *lines;

    if (!configMoreInteractions || (wall < 0) || (wall >= gNumWalls))
        return NULL;
    lines = textures_duketalk(gpWall[wall].overpicnum);
    return lines ? lines : textures_duketalk(gpWall[wall].picnum);
}

bool duketalk_is_waiting(void)
{
    return sDukeTalkCooldown || subtitles_busy();
}

static void play_duketalk(s16 player, const PropChoices *lines)
{
    const PropSound *sound;

    if (!lines || duketalk_is_waiting())
        return;
    sound = use_pick_sound(lines, sLastLine);
    if (!sound)
        return;
    sLastLine = sound->id;
    sDukeTalkCooldown = DUKETALK_COOLDOWN_TICKS;
    if (sound->wave == NULL)
        samples_limit_prop_sound(playPlayerSfx(player, (u16)sound->id));
    else
    {
        s32 ticks = samples_ticks(sound->wave);

        sDukeTalkCooldown = MAX(sDukeTalkCooldown, ticks);
        samples_play_duketalk(sound->wave);
        if (*sound->subtitle)
            subtitles_show_local(sound->subtitle, ticks);
    }
}

bool duketalk_is_prop(s16 sprite)
{
    return (use_prop(sprite)->type == PROP_UNTYPED) && sprite_duketalk(sprite);
}

void duketalk_use(s16 player, s16 sprite, bool empty)
{
    if (!use_prop_was_used(sprite))
        play_duketalk(player, empty ? &use_prop(sprite)->sounds[PROP_DUKETALK_EMPTY] : sprite_duketalk(sprite));
}

bool duketalk_is_wall(s16 wall)
{
    return wall_duketalk(wall) != NULL;
}

void duketalk_use_wall(s16 player, s16 wall)
{
    play_duketalk(player, wall_duketalk(wall));
}

void duketalk_load_map(void)
{
    sLastLine = 0;
    sGibDukeTalkCooldown = 0;
    sDukeTalkCooldown = 0;
}

void duketalk_tick(void)
{
    if (sGibDukeTalkCooldown > 0)
        sGibDukeTalkCooldown--;
    if (sDukeTalkCooldown > 0)
        sDukeTalkCooldown--;
}

void duketalk_on_gib(s16 by)
{
    s16 player = ((by >= 0) && (by < MAXSPRITES)) ? sprite_player(by) : -1;

    if (!configGibbing || (player < 0) || (sGibDukeTalkCooldown > 0))
        return;
    playPlayerLine(player, voiceline_pick(&sLastLine, sGibLines, ARRAY_COUNT(sGibLines)));
    sGibDukeTalkCooldown = GIB_DUKETALK_COOLDOWN_TICKS;
}

u16 duketalk_friendly_fire_line(void)
{
    if (!configGibbing)
        return SOUND_DUKE_CHECK_MY_FIRE;
    return voiceline_pick(&sLastLine, sFriendlyFireLines, ARRAY_COUNT(sFriendlyFireLines));
}
