#include <float.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/engine.h"
#include "code0/code0.h"
#include "code0/A06F0.h"
#include "code0/8E670.h"
#include "code0/37090.h"
#include "code1/code1.h"
#include "code1/EB300.h"

#include "configfile.h"
#include "cutscene_skip.h"
#include "devtool.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "levels.h"
#include "player_state.h"
#include "port.h"
#include "port_random.h"
#include "profile.h"
#include "tickclock.h"
#include "demo.h"

#define FILE_MAGIC           0x444E5A44
#define FILE_VERSION         8
#define CHECKSUM_EVERY_TICKS 4
#define OWED_SECONDS_MAX     0.25
/* SDL's negative endpoint has one extra count, so a full push past the widest dead zone reads just over 1. */
#define MAX_RECORDED_INPUT (1.0f + 1.0f / (SHRT_MAX - SHRT_MAX * STICK_DEAD_ZONE_MAX / 100))
#define SEEN_MAX             64
#define SEEN_BYTES           8
#define SOUND_ASKS_MAX       1024
#define NOTE_TICKS           90
#define MENU_SEED            0x25252525
#define FNV_OFFSET_BASIS     2166136261u
#define FNV_PRIME            16777619u
#define INVALID_DEMO         "invalid or incomplete demo:"

enum { DEMO_OFF, DEMO_RECORDING, DEMO_PLAYING };
enum { DEMO_BETWEEN_TICKS, DEMO_IN_TICK };
enum { EVENT_VALUE, EVENT_MOUSE, EVENT_CHECKSUM, EVENT_FRAME, EVENT_SEEN, EVENT_END, EVENT_SOUND, EVENT_PAD_LOOK };
enum { CHECKSUM_SEED, CHECKSUM_PLAYERS, CHECKSUM_SPRITES, CHECKSUM_SECTORS, CHECKSUM_COUNT };

typedef struct {
    u32 magic, version;
    s32 map, players, bots, mode, coop, difficulty, settingsBytes;
} Header;

/* A demo file is a Header, the settings text, then Events, each written as its bytes in memory. Changing the
   size of a Header or an Event changes the file format and needs a new FILE_VERSION.
   The game acts on sound completion, which depends on the audio clock. Within each phase, queries
   are numbered from zero at each frame or tick boundary. An EVENT_SOUND records a change to the last
   answer for that phase and query number, initially zero. Queries past SOUND_ASKS_MAX use live answers.
   An EVENT_VALUE has device * MAXPLAYERS + player as its slot and the action as its index. An
   EVENT_CHECKSUM has the number of its checksum as its index. An EVENT_PAD_LOOK has the player as its
   slot, and its index is 1 while a controller turns that player's view. */
typedef struct {
    u32 tick;
    u8 kind, phase, slot, index;
    union {
        f32 value;
        s32 moved[2];
        u32 checksum;
        f64 seconds;
        u8 seen[SEEN_BYTES];
        struct {
            s32 ask, playing;
        } sound;
    };
} Event;

_Static_assert(sizeof(Event) == 16, "Demo events must be 16 bytes");
_Static_assert(ACT_COUNT <= 256, "Demo action indices must fit in one byte");

static const char *const sChecksumNames[CHECKSUM_COUNT] = { "random seed", "players", "sprites", "sectors" };

static s32 sMode, sArmed;
static bool sLive;
static bool sPlaybackTransition;
static const char *sPath;
static const char *const *sQueue;
static s32 sQueueCount, sQueueNext, sFailed;
static FILE *sFile;
static Header sHeader;
static char *sSettings;
static s32 sOwnDifficulty = -1;
static s32 sFirstMenuTick = -1;
static Event *sEvents;
static s32 sCount, sNext;
static u32 sTick;
static u8 sPhase;
static f32 sValues[2][MAXPLAYERS][ACT_COUNT];
static f32 sPress[2][MAXPLAYERS][ACT_COUNT];
/* At most INT_MAX events per file. Accumulate before narrowing at the mouse API. */
static s64 sMoved[2];
static bool sPadLook[MAXPLAYERS];
static u32 sExpected[CHECKSUM_COUNT];
static bool sChecked, sDrifted, sEnded, sStartedThisTick;
static f64 sOwedSeconds;
static u8 sSeen[SEEN_MAX][SEEN_BYTES];
static s32 sSeenCount, sSeenNext;
static u8 sSoundAnswers[2][SOUND_ASKS_MAX];
static s32 sSoundAsks, sNoteTicks;

static Event new_event(u8 kind)
{
    Event event;

    memset(&event, 0, sizeof(event));
    event.kind = kind;
    return event;
}

static void write_event(Event event)
{
    event.tick = sTick;
    event.phase = sPhase;
    /* Recording excludes playback, so any failure here must also suppress the end marker. */
    if (!sFailed && ((fwrite(&event, sizeof(event), 1, sFile) != 1) || ferror(sFile)))
        sFailed++;
}

static u32 hash_mix(u32 hash, s32 value)
{
    return (hash ^ (u32)value) * FNV_PRIME;
}

static u32 state_checksum(s32 check)
{
    u32 hash = FNV_OFFSET_BASIS;
    s32 i;

    switch (check)
    {
    case CHECKSUM_SEED:
        return hash_mix(hash_mix(hash, gRandomSeed), gPortSeed);
    case CHECKSUM_PLAYERS:
        for (i = 0; i < gPlayerCount; i++)
        {
            const Player *player = &gPlayer[i];

            hash = hash_mix(hash_mix(hash_mix(hash, player->xpos), player->ypos), player->zpos);
            hash = hash_mix(hash_mix(hash, player->ang), PLAYER_LOOK_PITCH(player));
        }
        return hash;
    case CHECKSUM_SPRITES:
        for (i = 0; i < MAXSPRITES; i++)
        {
            const SpriteType *sprite = &gpSprite[i];
            u32 each;

            if (sprite_is_free(sprite))
                continue;
            each = hash_mix(hash_mix(hash_mix(FNV_OFFSET_BASIS, sprite->x), sprite->y), sprite->z);
            hash += hash_mix(hash_mix(hash_mix(each, sprite->ang), sprite->picnum), sprite->statnum);
        }
        return hash;
    default:
        for (i = 0; i < gNumSectors; i++)
            hash = hash_mix(hash_mix(hash, gpSector[i].ceilingz), gpSector[i].floorz);
        return hash;
    }
}

static void play_events(void)
{
    sMoved[0] = sMoved[1] = 0;
    sSeenCount = sSeenNext = 0;
    memset(sPress, 0, sizeof(sPress));
    for (; (sNext < sCount) && (sEvents[sNext].tick == sTick) && (sEvents[sNext].phase == sPhase) &&
           (sEvents[sNext].kind != EVENT_FRAME);
         sNext++)
    {
        const Event *event = &sEvents[sNext];

        switch (event->kind)
        {
        case EVENT_VALUE:
        {
            s32 device = event->slot / MAXPLAYERS;
            s32 player = event->slot % MAXPLAYERS;

            sValues[device][player][event->index] = event->value;
            if (event->value >= INPUT_HELD_FROM)
                sPress[device][player][event->index] = event->value;
            break;
        }
        case EVENT_MOUSE:
            sMoved[0] += event->moved[0];
            sMoved[1] += event->moved[1];
            break;
        case EVENT_PAD_LOOK:
            sPadLook[event->slot] = event->index != 0;
            break;
        case EVENT_CHECKSUM:
            sExpected[event->index] = event->checksum;
            sChecked = true;
            break;
        case EVENT_SEEN:
            if (sSeenCount < SEEN_MAX)
                memcpy(sSeen[sSeenCount++], event->seen, SEEN_BYTES);
            break;
        case EVENT_SOUND:
            sSoundAnswers[sPhase][event->sound.ask] = event->sound.playing;
            break;
        case EVENT_END:
            sEnded = true;
            break;
        }
    }
}

static void compare_checksums(void)
{
    s32 check;

    for (check = 0; check < CHECKSUM_COUNT; check++)
    {
        if (sExpected[check] == state_checksum(check))
            continue;
        fprintf(stderr, "demo: %s out of step at tick %u: %s\n", sPath, sTick, sChecksumNames[check]);
        sDrifted = true;
    }
}

static const char *read_demo_file(const char *path)
{
    long size;

    sFile = fopen(path, "rb");
    if (sFile == NULL)
        return "could not open";
    if ((fread(&sHeader, sizeof(sHeader), 1, sFile) != 1) || (sHeader.magic != FILE_MAGIC))
        return INVALID_DEMO;
    if (sHeader.version != FILE_VERSION)
        return "incompatible demo version in";
    if ((sHeader.settingsBytes < 0) ||
        (sHeader.map < 0) || (sHeader.map >= levels_get_count()) ||
        (sHeader.players < 1) || (sHeader.players > MAXPLAYERS) ||
        (sHeader.bots < 0) || (sHeader.bots > MAXPLAYERS) ||
        (!sHeader.coop && (sHeader.bots > MAXPLAYERS - sHeader.players)) ||
        (sHeader.difficulty < DIFFICULTY_EASY) || (sHeader.difficulty >= DIFFICULTY_COUNT))
        return INVALID_DEMO;

    if (fseek(sFile, 0, SEEK_END) != 0)
        return INVALID_DEMO;
    size = ftell(sFile);
    if ((size < (long)sizeof(sHeader)) || (fseek(sFile, sizeof(sHeader), SEEK_SET) != 0))
        return INVALID_DEMO;
    size -= (long)sizeof(sHeader);
    size -= sHeader.settingsBytes;
    if ((size <= 0) || (size % (long)sizeof(Event) != 0))
        return "incomplete event data in";
    if (size / (long)sizeof(Event) > INT_MAX)
        return INVALID_DEMO;
    sCount = size / (long)sizeof(Event);
    sSettings = calloc((size_t)sHeader.settingsBytes + 1, 1);
    sEvents = malloc(size);
    if ((sSettings == NULL) || (sEvents == NULL) ||
        (fread(sSettings, 1, sHeader.settingsBytes, sFile) != (size_t)sHeader.settingsBytes) ||
        (fread(sEvents, sizeof(Event), sCount, sFile) != (size_t)sCount))
        return INVALID_DEMO;
    if (sEvents[sCount - 1].kind != EVENT_END)
        return "missing end event in";
    return NULL;
}

static bool valid_events(void)
{
    s32 i;

    for (i = 0; i < sCount; i++)
    {
        const Event *event = &sEvents[i];

        if ((event->phase > DEMO_IN_TICK) || ((i > 0) && (event->tick < sEvents[i - 1].tick)))
            return false;
        switch (event->kind)
        {
        case EVENT_VALUE:
            if ((event->slot >= 2 * MAXPLAYERS) || (event->index >= ACT_COUNT) ||
                !((event->value >= 0.0f) && (event->value <= MAX_RECORDED_INPUT)))
                return false;
            break;
        case EVENT_PAD_LOOK:
            if ((event->slot >= MAXPLAYERS) || (event->index > 1))
                return false;
            break;
        case EVENT_CHECKSUM:
            if ((event->index >= CHECKSUM_COUNT) || (event->phase != DEMO_IN_TICK))
                return false;
            break;
        case EVENT_FRAME:
            if ((event->phase != DEMO_BETWEEN_TICKS) || !((event->seconds >= 0.0) && (event->seconds <= DBL_MAX)))
                return false;
            break;
        case EVENT_SOUND:
            if ((event->sound.ask < 0) || (event->sound.ask >= SOUND_ASKS_MAX))
                return false;
            break;
        case EVENT_END:
            if (i != sCount - 1)
                return false;
            break;
        case EVENT_MOUSE:
        case EVENT_SEEN:
            break;
        default:
            return false;
        }
    }
    return true;
}

static void close_file(void)
{
    if (sFile != NULL)
        fclose(sFile);
    free(sEvents);
    free(sSettings);
    sFile = NULL;
    sEvents = NULL;
    sSettings = NULL;
}

static void arm_next_demo(bool starting)
{
    const char *problem;

    while ((sArmed == DEMO_OFF) && (sQueueNext < sQueueCount))
    {
        sPath = sQueue[sQueueNext++];
        problem = read_demo_file(sPath);
        if ((problem == NULL) && !valid_events())
            problem = INVALID_DEMO;
        if (problem != NULL)
        {
            fprintf(stderr, "demo: %s %s\n", problem, sPath);
            sFailed++;
            close_file();
            continue;
        }
        sArmed = DEMO_PLAYING;
        configfile_apply_demo(sSettings);
        if (starting)
            gStartMap = sHeader.map;
        else
            levels_request_load(sHeader.map);
    }
}

/* The first demo is armed before the game initializes its defaults. The campaign
   needs the recorded difficulty when starting the level, before the map loads. */
MapRoster demo_prepare_map(void)
{
    if (sArmed != DEMO_PLAYING)
        return gStartRoster;
    if (sOwnDifficulty < 0)
    {
        sOwnDifficulty = gConfig.difficulty;
        gConfig.difficulty = sHeader.difficulty;
    }
    return (MapRoster){ sHeader.players, sHeader.bots, sHeader.mode, sHeader.coop };
}

static void end_demo(void)
{
    if (sArmed != DEMO_OFF)
    {
        fprintf(stderr, "demo: interrupted %s before map start\n", sPath);
        sFailed++;
    }
    else if (sMode == DEMO_RECORDING)
    {
        write_event(new_event(EVENT_END));
        if (fclose(sFile) != 0)
            sFailed++;
        sFile = NULL;
        if (sFailed)
            fprintf(stderr, "demo: failed to record %s\n", sPath);
        else
        {
            fprintf(stderr, "demo: recorded %s, %u ticks\n", sPath, sTick);
            if (gInPauseMenu != 0)
                sNoteTicks = NOTE_TICKS;
            else if (gGameState == GAME_STATE_PLAY)
                showMessage(0, "DEMO RECORDED");
        }
    }
    if ((sMode == DEMO_PLAYING) || (sArmed == DEMO_PLAYING))
    {
        configfile_restore_user();
        if (sOwnDifficulty >= 0)
        {
            gConfig.difficulty = sOwnDifficulty;
            sOwnDifficulty = -1;
        }
        if (sMode == DEMO_PLAYING)
        {
            if (sEnded)
                fprintf(stderr, "demo: played %s, %u ticks, %s\n", sPath, sEvents[sCount - 1].tick,
                        sDrifted ? "out of step" : "in step");
            else
                fprintf(stderr, "demo: interrupted %s at tick %u\n", sPath, sTick);
            sFailed += !sEnded || sDrifted;
        }
    }
    close_file();
    sMode = sArmed = DEMO_OFF;
}

static void cancel_playback(void)
{
    /* An end event read by demo_before_tick still needs the tick's input and checksums. */
    if (sPhase == DEMO_IN_TICK)
        sEnded = false;
    if (sQueueNext < sQueueCount)
    {
        fprintf(stderr, "demo: interrupted queue with %d remaining\n", sQueueCount - sQueueNext);
        sFailed++;
        sQueueCount = sQueueNext;
    }
}

int demo_exit_status(void)
{
    if (sMode == DEMO_RECORDING)
        end_demo();
    /* Leave playback restoration to atexit. */
    cancel_playback();
    return (sFailed != 0) || (sArmed != DEMO_OFF) || ((sMode == DEMO_PLAYING) && (!sEnded || sDrifted));
}

static bool write_header(void)
{
    long end;

    if (fseek(sFile, sizeof(sHeader), SEEK_SET) != 0)
        return false;
    configfile_write_demo(sFile);
    end = ftell(sFile);
    if (ferror(sFile) || (end < (long)sizeof(sHeader)) || (end - (long)sizeof(sHeader) > INT_MAX) ||
        (fseek(sFile, 0, SEEK_SET) != 0))
        return false;
    sHeader.settingsBytes = end - (long)sizeof(sHeader);
    return (fwrite(&sHeader, sizeof(sHeader), 1, sFile) == 1) && (fseek(sFile, 0, SEEK_END) == 0);
}

static void start_demo(s32 map)
{
    sMode = sArmed;
    sArmed = DEMO_OFF;
    sTick = 0;
    sPhase = DEMO_IN_TICK;
    sNext = 0;
    sChecked = sDrifted = sEnded = false;
    sStartedThisTick = true;
    sOwedSeconds = 0.0;
    tickclock_reset();
    memset(sValues, 0, sizeof(sValues));
    memset(sPadLook, 0, sizeof(sPadLook));
    memset(sSoundAnswers, 0, sizeof(sSoundAnswers));
    sSoundAsks = 0;
    gRandomSeed = 0;
    gRngSeed = MENU_SEED;
    gPortSeed = 0;

    /* Avoiding a repeat can change the number of random draws in the next recording. */
    audio_reset_player_quotes();

    if (sMode == DEMO_PLAYING)
    {
        /* Each recording starts before any actor ticks, after the startup menus.
           The menu clock feeds the random seed even during play. */
        if (sFirstMenuTick < 0)
            sFirstMenuTick = gMenuTicks;
        else
        {
            gGameTicks = 0;
            gMenuTicks = sFirstMenuTick;
        }

        play_events();
        return;
    }
    sHeader = (Header){ FILE_MAGIC, FILE_VERSION, map, gStartRoster.players, gStartRoster.bots,
                        gStartRoster.mode, gStartRoster.coop, gConfig.difficulty };
    sFile = fopen(sPath, "wbx");
    if ((sFile == NULL) || !write_header())
    {
        fprintf(stderr, "demo: cannot record %s (choose a new writable file)\n", sPath);
        sFailed++;
        close_file();
        sMode = DEMO_OFF;
    }
}

static void play_next_demo(void)
{
    end_demo();
    arm_next_demo(false);
    if ((sArmed == DEMO_OFF) && devtool_is_headless())
        exit(devtool_exit_status());
}

void demo_init(void)
{
    const char *record = devtool_get_demo_record();

    sQueue = devtool_get_demo_plays(&sQueueCount);
    if ((record != NULL) && (gStartMap >= 0))
    {
        sPath = record;
        sArmed = DEMO_RECORDING;
    }
    else if (record != NULL)
    {
        fprintf(stderr, "demo: -record needs -map\n");
        sFailed++;
    }
    arm_next_demo(true);
    atexit(end_demo);
    if ((sFailed != 0) && (sArmed == DEMO_OFF) && devtool_is_headless())
        exit(1);
}

float demo_filter_input(int player, int action, bool ownDevice, float held)
{
    f32 *value = &sValues[ownDevice][player][action];
    Event event;

    if (sLive || (action == ACT_STOP_DEMO) || (action == ACT_TOGGLE_HUD))
        return held;
    if (sMode == DEMO_PLAYING)
    {
        if ((action != ACT_PAUSE) || (held < INPUT_HELD_FROM))
        {
            /* Skipping a scene can suppress a button in the very tick that read it.
               Keep that first press for one poll before returning the released level. */
            f32 press = sPress[ownDevice][player][action];

            sPress[ownDevice][player][action] = 0.0f;
            return (press >= INPUT_HELD_FROM) ? press : *value;
        }
        demo_stop();
    }
    if ((sMode == DEMO_RECORDING) && (*value != held))
    {
        event = new_event(EVENT_VALUE);
        event.slot = (ownDevice * MAXPLAYERS) + player;
        event.index = action;
        event.value = held;
        write_event(event);
        *value = held;
    }
    return held;
}

void demo_filter_mouse(int *dx, int *dy)
{
    Event event;

    if (sLive)
        return;
    if (sMode == DEMO_PLAYING)
    {
        /* Either direction must be safe to invert. */
        *dx = (int)MIN(MAX(sMoved[0], -INT_MAX), INT_MAX);
        *dy = (int)MIN(MAX(sMoved[1], -INT_MAX), INT_MAX);
        sMoved[0] = sMoved[1] = 0;
    }
    else if ((sMode == DEMO_RECORDING) && ((*dx != 0) || (*dy != 0)))
    {
        event = new_event(EVENT_MOUSE);
        event.moved[0] = *dx;
        event.moved[1] = *dy;
        write_event(event);
    }
}

bool demo_filter_pad_look(int player, bool looking)
{
    if (sLive)
        return looking;
    if (sMode == DEMO_PLAYING)
        return sPadLook[player];
    if ((sMode == DEMO_RECORDING) && (sPadLook[player] != looking))
    {
        Event event = new_event(EVENT_PAD_LOOK);

        event.slot = player;
        event.index = looking;
        write_event(event);
        sPadLook[player] = looking;
    }
    return looking;
}

int demo_filter_sound(int playing)
{
    Event event;
    u8 *known;

    if ((sMode == DEMO_OFF) || (sSoundAsks >= SOUND_ASKS_MAX))
        return playing;

    known = &sSoundAnswers[sPhase][sSoundAsks];
    if (sMode == DEMO_PLAYING)
        playing = *known;
    else if (*known != playing)
    {
        event = new_event(EVENT_SOUND);
        event.sound.ask = sSoundAsks;
        event.sound.playing = playing;
        write_event(event);
        *known = playing;
    }
    sSoundAsks++;
    return playing;
}

int demo_count_frames_due(double seconds)
{
    f64 owed = 0.0;
    s32 frames = 0;
    s32 i;

    if ((sMode != DEMO_OFF) && !sLive && input_action_down(ACT_STOP_DEMO))
        demo_stop();
    if ((sMode != DEMO_PLAYING) || (sNext >= sCount) || (sEvents[sNext].kind != EVENT_FRAME) || profile_on())
        return 1;

    /* Keep catch-up bounded, but allow enough time to pay for one long recorded frame. */
    sOwedSeconds = MIN(sOwedSeconds + seconds, MAX(OWED_SECONDS_MAX, sEvents[sNext].seconds));
    for (i = sNext; i < sCount; i++)
    {
        if (sEvents[i].kind != EVENT_FRAME)
            continue;
        owed += sEvents[i].seconds;
        if (owed > sOwedSeconds)
            break;
        frames++;
    }
    return frames;
}

double demo_next_frame_seconds(double seconds)
{
    Event event;

    if (sMode == DEMO_RECORDING)
    {
        event = new_event(EVENT_FRAME);
        event.seconds = seconds;
        write_event(event);
    }
    sSoundAsks = 0;
    if (sMode != DEMO_PLAYING)
        return seconds;
    if ((sNext >= sCount) || (sEvents[sNext].kind != EVENT_FRAME) || (sEvents[sNext].tick != sTick))
    {
        if (!sEnded)
            fprintf(stderr, "demo: unexpected event timing in %s at tick %u\n", sPath, sTick);
        play_next_demo();
        return seconds;
    }
    seconds = sEvents[sNext++].seconds;
    sOwedSeconds -= seconds;
    play_events();
    return seconds;
}

void demo_before_tick(void)
{
    sPhase = DEMO_IN_TICK;
    sSoundAsks = 0;
    sStartedThisTick = false;
    if (sMode == DEMO_PLAYING)
        play_events();
}

void demo_after_tick(void)
{
    Event event;
    s32 check;

    /* A level exit can finish the demo several ticks before the tally or map load runs. */
    sPlaybackTransition = (sPlaybackTransition || (sMode == DEMO_PLAYING)) &&
                          ((gLevelExitCountdown != LEVEL_EXIT_IDLE) || gMapLoadRequest || (gPendingProcDelay != 0));

    sNoteTicks = MAX(sNoteTicks - 1, 0);
    if ((sMode == DEMO_RECORDING) && ((gGameState != GAME_STATE_PLAY) || (gInPauseMenu != 0)))
        end_demo();
    if ((sMode == DEMO_RECORDING) && ((sTick % CHECKSUM_EVERY_TICKS) == 0))
        for (check = 0; check < CHECKSUM_COUNT; check++)
        {
            event = new_event(EVENT_CHECKSUM);
            event.index = check;
            event.checksum = state_checksum(check);
            write_event(event);
        }
    if ((sMode == DEMO_PLAYING) && sChecked && !sDrifted)
        compare_checksums();
    sChecked = false;

    sTick++;
    sPhase = DEMO_BETWEEN_TICKS;
    sSoundAsks = 0;
    if ((sMode == DEMO_RECORDING) && (sTick == 1))
        showMessage(0, "RECORDING DEMO");
    if ((sMode == DEMO_PLAYING) && sEnded)
        play_next_demo();
    else if (sMode == DEMO_PLAYING)
        play_events();
}

bool demo_has_started_this_tick(void)
{
    return sStartedThisTick;
}

void demo_load_map(int map)
{
    bool armed = (sArmed != DEMO_OFF) && ((sArmed == DEMO_RECORDING) || (map == sHeader.map));

    if ((sMode != DEMO_OFF) && cutscene_skip_is_reloading())
        return;
    if (sMode == DEMO_PLAYING)
        play_next_demo();
    else if (sMode == DEMO_RECORDING)
        end_demo();
    if (armed)
        start_demo(map);
}

void demo_stop(void)
{
    cancel_playback();
    if (sMode == DEMO_PLAYING)
        play_next_demo();
    else if ((sMode != DEMO_OFF) || (sArmed != DEMO_OFF))
        end_demo();
}

void demo_sync_seen(void *seen, int size)
{
    u8 *bytes = seen;
    s32 i;

    for (i = 0; i + SEEN_BYTES <= size; i += SEEN_BYTES)
    {
        if (sMode == DEMO_RECORDING)
        {
            Event event = new_event(EVENT_SEEN);

            memcpy(event.seen, &bytes[i], SEEN_BYTES);
            write_event(event);
        }
        else if ((sMode == DEMO_PLAYING) && (sSeenNext < sSeenCount))
            memcpy(&bytes[i], sSeen[sSeenNext++], SEEN_BYTES);
    }
}

const char *demo_note(void)
{
    return (sNoteTicks > 0) ? "DEMO RECORDED" : NULL;
}

bool demo_is_playing(void)
{
    return sMode == DEMO_PLAYING;
}

bool demo_protects_progress(void)
{
    return (sMode == DEMO_PLAYING) || (sArmed == DEMO_PLAYING) || sPlaybackTransition;
}

bool demo_holds_settings(void)
{
    return (sMode != DEMO_OFF) || (sArmed != DEMO_OFF);
}

void demo_set_live(bool live)
{
    sLive = live;
}
