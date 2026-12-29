#include "snapshot_sections.h"

#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/37090.h"
#include "code0/41940.h"
#include "code0/graphics.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "pixelarc.h"
#include "player_state.h"
#include "port_random.h"
#include "pose.h"
#include "rigidbody.h"
#include "replacements.h"
#include "samples.h"
#include "use.h"
#include "voiceline.h"
#include "toilet.h"

/* The stream uses drawing units (map x/4, y/4, z/64), with z growing downward. */
#define STREAM_PER_TICK    8
#define STREAM_GRAVITY     RIGIDBODY_GIB_GRAVITY
#define STREAM_BEHIND      14.0f
#define STREAM_LOW_SHARE   0.6f /* of the eye height, below the eye */
#define STREAM_PACE        9.0f /* across the floor per tick */
#define STREAM_TICKS_MIN   6.0f
#define STREAM_TICKS_MAX   16.0f
#define STREAM_SPREAD      0.04f
#define HOLD_TICKS         150 /* cut short once the sound is over */
#define POUR_START         4 /* once the hands are down */
#define HANDS_UP_TICKS     6 /* before the release */
#define LOOK_PITCH         lroundf(0.3f * 90.0f * ANGLE_PER_DEGREE)
#define LOOK_EASE_DIVISOR  4

typedef struct {
    f32 from[3];
    f32 speed[3];
    s16 lifeTicks;
    s16 toilet;
    u32 trickle;
    PropVoice playing;
    bool aimed;
    bool trickling;
    bool finished;
} Stream;

static Stream sStreams[MAXPLAYERS];
static u32 sLastTrickle;

static f32 wobble(void)
{
    return ((port_random_byte() / (PORT_RANDOM_BYTE_MAX / 2.0f)) - 1.0f) * STREAM_SPREAD;
}

static bool find_bowl(s16 sprite, f32 bowl[3])
{
    Matrix4f placed;
    f32 at[3];

    if ((use_prop(sprite)->type != PROP_TOILET) ||
        !model_find_marker(replacements_get_prop(gpSprite[sprite].picnum), MARKER_BOWL, at))
        return false;
    pose_get_sprite_matrix(sprite, sprite_scale(&gpSprite[sprite]), placed);
    grMtxXFMF(placed, at[0], at[1], at[2], &bowl[0], &bowl[1], &bowl[2]);
    return true;
}

static bool aim(s16 player, Stream *stream)
{
    const PlayerView *view = &gPlayerCamera[player];
    f32 bowl[3], away[2], length, ticks;
    s32 axis;

    if (!find_bowl(stream->toilet, bowl))
        return false;
    away[0] = (view->x / XY_PER_UNIT) - bowl[0];
    away[1] = (view->y / XY_PER_UNIT) - bowl[1];
    length = sqrtf((away[0] * away[0]) + (away[1] * away[1]));
    if (length <= 0.0f)
        return false;

    stream->from[0] = (view->x / XY_PER_UNIT) + ((away[0] / length) * STREAM_BEHIND);
    stream->from[1] = (view->y / XY_PER_UNIT) + ((away[1] / length) * STREAM_BEHIND);
    stream->from[2] = (view->z + (PLAYER_EYE_HEIGHT(&gPlayer[player]) * STREAM_LOW_SHARE)) / HEIGHT_PER_UNIT;
    ticks = CLAMP((length + STREAM_BEHIND) / STREAM_PACE, STREAM_TICKS_MIN, STREAM_TICKS_MAX);
    for (axis = 0; axis < 3; axis++)
        stream->speed[axis] = (bowl[axis] - stream->from[axis]) / ticks;
    stream->speed[2] -= 0.5f * STREAM_GRAVITY * ticks;
    stream->lifeTicks = (s16)ceilf(ticks);
    return true;
}

static void pour(const Stream *stream)
{
    s32 axis, i;

    for (i = 0; i < STREAM_PER_TICK; i++)
    {
        f32 tickFraction = (f32)i / STREAM_PER_TICK;
        f32 shot[3], pos[3];

        for (axis = 0; axis < 3; axis++)
        {
            shot[axis] = stream->speed[axis] * (1.0f + wobble());
            pos[axis] = stream->from[axis] + (shot[axis] * (1.0f - tickFraction));
        }
        pixelarc_spawn_moving(pos, shot, STREAM_GRAVITY, stream->lifeTicks, PIXELARC_YELLOW, tickFraction);
    }
}

static void reset(Stream *stream)
{
    if (stream->trickling)
        samples_stop_prop(stream->playing);
    memset(stream, 0, sizeof(*stream));
    stream->toilet = -1;
}

void toilet_use(s16 player, s16 sprite)
{
    static const u16 recordings[] = { 667, 668, 669 };
    Player *who = &gPlayer[player];
    Stream *stream = &sStreams[player];

    if (player_is_on_ladder(who) || player_is_in_vent(who) || !player_is_on_floor(who) || PLAYER_TOILET_TICKS(who))
        return;
    who->third_person = false;
    PLAYER_CAMERA_DISTANCE(who) = 0;
    reset(stream);
    stream->toilet = sprite;
    stream->trickle = voiceline_pick(&sLastTrickle, recordings, ARRAY_COUNT(recordings));
    PLAYER_TOILET_TICKS(who) = HOLD_TICKS;
    healPlayer(player, 10);
}

bool toilet_is_in_use(s16 player)
{
    if (PLAYER_TOILET_TICKS(&gPlayer[player]) <= 0)
        return false;
    return !configMoreInteractions || (PLAYER_TOILET_TICKS(&gPlayer[player]) > HANDS_UP_TICKS);
}

bool toilet_holds_view(s16 player)
{
    return configMoreInteractions && (PLAYER_TOILET_TICKS(&gPlayer[player]) > 0);
}

void toilet_player_tick(s16 player)
{
    Player *who = &gPlayer[player];
    s32 pitch = PLAYER_LOOK_PITCH(who);
    s32 off = LOOK_PITCH - pitch;

    if (!toilet_holds_view(player))
        return;
    if (off != 0)
        PLAYER_LOOK_PITCH(who) = (s16)(pitch + ((off > 0) ? MAX(off / LOOK_EASE_DIVISOR, 1) : MIN(off / LOOK_EASE_DIVISOR, -1)));
}

void toilet_load_map(void)
{
    s32 player;

    sLastTrickle = 0;
    memset(sStreams, 0, sizeof(sStreams));
    for (player = 0; player < MAXPLAYERS; player++)
        sStreams[player].toilet = -1;
}

void toilet_tick(void)
{
    s16 player;

    for (player = 0; player < gPlayerCount; player++)
    {
        Stream *stream = &sStreams[player];
        s16 *ticks = &PLAYER_TOILET_TICKS(&gPlayer[player]);
        s32 held = HOLD_TICKS - *ticks;

        if (!configMoreInteractions || (*ticks <= 0))
        {
            if (stream->aimed || stream->trickling || stream->finished)
                reset(stream);
            continue;
        }
        if ((held >= POUR_START) && !stream->aimed)
            stream->aimed = aim(player, stream);
        if (!stream->aimed || stream->finished)
            continue;

        if (!stream->trickling && (held >= POUR_START + stream->lifeTicks))
        {
            stream->playing = samples_play_prop(stream->trickle, stream->toilet);
            stream->trickling = true;
        }
        else if (stream->trickling && !samples_prop_playing(stream->playing))
        {
            stream->trickling = false;
            stream->finished = true;
            *ticks = MIN(*ticks, stream->lifeTicks + HANDS_UP_TICKS);
            continue;
        }
        pour(stream);
    }
}
