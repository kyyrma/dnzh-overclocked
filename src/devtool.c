#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/95500.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/41940.h"
#include "code0/8E670.h"
#include "static/mapinfo.h"

#include "cheats.h"
#include "configfile.h"
#include "demo.h"
#include "export.h"
#include "replacements.h"
#include "smooth.h"
#include "textures.h"
#include "use.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "player_state.h"
#include "profile.h"
#include "devtool.h"

#define DEMO_PLAYS_MAX 64

enum { PLACE_X, PLACE_Y, PLACE_Z, PLACE_ANGLE, PLACE_PITCH, PLACE_FIELDS };

int gStartMap = -1;
MapRoster gStartRoster = { .players = 1 };

static s32 sArgCount;
static char **sArgs;
static bool sCheatsStarted;
static s32 sKeyboardPlayer = -1;
static s32 sPlayer;
static s32 sPlace[PLACE_FIELDS];
static bool sPlacePending;
static const char *sDemoPlays[DEMO_PLAYS_MAX];
static s32 sDemoPlayCount;
static const char *sDemoRecord;
static const char *sProfilePath;

static const char sHelp[] =
    "Usage: Overclocked [options]\n"
    "\n"
    "Setup and assets\n"
    "  -setup                        Run Setup.\n"
    "  -export <category> <number|range|all>\n"
    "                                Export original assets. Run -export alone to list available categories.\n"
    "\n"
    "Starting a game\n"
    "  -map <number>                 Start on the specified map. Mean Streets is 0.\n"
    "  -players <1-4>                Number of players in split screen.\n"
    "  -bots <0-3>                   Number of bots in a multiplayer match.\n"
    "  -mode <number>                2 DukeMatch, 3 Last Man Standing, 4 King of the Hill, 5 Team DukeMatch.\n"
    "  -coop                         Play the campaign cooperatively.\n"
    "  -player <0-3>                 Assign the keyboard to this player. The first player is 0.\n"
    "  -pos <x,y,z,angle,pitch>      Start at a position copied from Developer Tools (F2).\n"
    "\n"
    "Single-player cheats\n"
    "  -fly  -noclip  -disableai  -invulnerable  -allweapons  -allitems  -allkeys\n"
    "\n"
    "Demos\n"
    "  -record <file>                Record a demo from the start of -map.\n"
    "  -play <file>                  Play a demo. Repeat to play several in order.\n"
    "  -profile <name>               With -play, write frame timings to <name>.txt and <name>.csv.\n"
    "\n"
    "  -help                         Show this list.\n";

static void invalid_arg(const char *name)
{
    fprintf(stderr, "Invalid command line: %s\nRun with -help for the available options.\n", name);
    exit(1);
}

static void read_numbers(const char *name, const char *text, s32 *values, s32 count)
{
    s32 i;

    for (i = 0; i < count; i++)
    {
        char *end;
        s64 value = strtoll(text, &end, 10);

        if ((end == text) || (value < INT_MIN) || (value > INT_MAX) || (*end != ((i < count - 1) ? ',' : 0)))
            invalid_arg(name);
        values[i] = (s32)value;
        text = end + 1;
    }
}

static const char *read_path(const char *name, const char *text)
{
    if ((*text == 0) || (*text == '-'))
        invalid_arg(name);
    return text;
}

/* Startup and rendering errors can exit directly with a failure status. */
static void finish_profile(void)
{
    profile_finish();
}

bool devtool_show_help(int argc, char *argv[])
{
    s32 i;

    for (i = 1; i < argc; i++)
        if (strcmp(argv[i], "-help") == 0)
        {
            fputs(sHelp, stdout);
            return true;
        }
    return false;
}

void devtool_parse_args(int argc, char *argv[])
{
    static const struct {
        const char *name;
        s32 *value;
        s32 lowest, highest;
    } numbers[] = {
        { "-map", &gStartMap, 0, TOTAL_MAP_COUNT - 1 },
        { "-players", &gStartRoster.players, 1, MAXPLAYERS },
        { "-bots", &gStartRoster.bots, 0, MAXPLAYERS - 1 },
        { "-mode", &gStartRoster.mode, 2, 5 },
        { "-player", &sKeyboardPlayer, 0, MAXPLAYERS - 1 },
    };
    s32 i, n;

    sArgCount = argc;
    sArgs = argv;
    for (i = 1; i < argc; i++)
    {
        const char *name = argv[i];
        const char *value = (i + 1 < argc) ? argv[i + 1] : "";

        for (n = 0; (n < ARRAY_COUNT(numbers)) && (strcmp(name, numbers[n].name) != 0); n++)
            ;
        if (n < ARRAY_COUNT(numbers))
        {
            read_numbers(name, value, numbers[n].value, 1);
            if ((*numbers[n].value < numbers[n].lowest) || (*numbers[n].value > numbers[n].highest))
                invalid_arg(name);
        }
        else if (strcmp(name, "-pos") == 0)
        {
            read_numbers(name, value, sPlace, PLACE_FIELDS);
            sPlacePending = true;
        }
        else if (strcmp(name, "-record") == 0)
            sDemoRecord = read_path(name, value);
        else if (strcmp(name, "-profile") == 0)
            sProfilePath = read_path(name, value);
        else if (strcmp(name, "-play") == 0)
        {
            if (sDemoPlayCount == DEMO_PLAYS_MAX)
                invalid_arg(name);
            sDemoPlays[sDemoPlayCount++] = read_path(name, value);
        }
        else
        {
            if (strcmp(name, "-coop") == 0)
                gStartRoster.coop = true;
            continue;
        }
        i++;
    }

    sPlayer = MAX(sKeyboardPlayer, 0);
    if (!gStartRoster.coop && (gStartRoster.bots > MAXPLAYERS - gStartRoster.players))
        invalid_arg("too many players and bots");
    if ((sDemoRecord != NULL) && (sDemoPlayCount != 0))
        invalid_arg("-record and -play cannot be used together");
    if ((sPlace[PLACE_ANGLE] != (s16)sPlace[PLACE_ANGLE]) || (sPlace[PLACE_PITCH] != (s16)sPlace[PLACE_PITCH]))
        invalid_arg("-pos");
    if (sProfilePath != NULL)
    {
        if (sDemoPlayCount == 0)
            invalid_arg("-profile requires -play");
        atexit(finish_profile);
        profile_start(sProfilePath);
    }
}

int devtool_exit_status(void)
{
    int status = demo_exit_status();

    return !profile_finish() || status;
}

/* Profiling plays its demos in a hidden window without sound. */
bool devtool_is_headless(void)
{
    return sProfilePath != NULL;
}

void devtool_assign_keyboard(void)
{
    if (sKeyboardPlayer >= 0)
        configfile_assign_keyboard(sKeyboardPlayer);
}

const char *const *devtool_get_demo_plays(int *count)
{
    *count = sDemoPlayCount;
    return sDemoPlays;
}

const char *devtool_get_demo_record(void)
{
    return sDemoRecord;
}

void devtool_describe_place(char *text, size_t size)
{
    const Player *player = &gPlayer[sPlayer];

    text[0] = 0;
    if ((gGameState == GAME_STATE_PLAY) && (sPlayer < gPlayerCount) && (PLAYER_SPRITE(player) >= 0))
        snprintf(text, size, "-map %d -pos %d,%d,%d,%d,%d", gMapNum, player->xpos, player->ypos, player->zpos,
                 player->ang, PLAYER_LOOK_PITCH(player));
}

/* The same ray as Use. This describes the collision surface, which can be behind a decal or sign. */
int devtool_inspect(char *text, size_t size, bool *model)
{
    const Player *who = &gPlayer[sPlayer];
    s16 sector, wall, sprite;
    s32 x, y, z, tile, floorZ, ceilingZ;
    const char *surface;

    text[0] = 0;
    *model = false;
    if ((gGameState != GAME_STATE_PLAY) || (sPlayer >= gPlayerCount) || (who->cursectnum < 0) ||
        (PLAYER_SPRITE(who) < 0) || (PLAYER_CAMERA_SPRITE(who) != -1) || who->third_person)
        return -1;

    use_look(sPlayer, false, &sector, &wall, &sprite, &x, &y, &z);

    if ((sprite < 0) && (wall >= 0))
        sprite = use_find_sprite_at(x, y, z, false);
    if (sprite >= 0)
    {
        if (gpSprite[sprite].cstat & CSTAT_MODEL)
        {
            int picnum = gpSprite[sprite].picnum;

            bool character = getSkeleton(picnum) != NULL;
            const char *pack = replacements_model_pack(picnum, character);

            snprintf(text, size, "%s %d (SPRITE %d)%s%s", character ? "CHARACTER" : "PROP", picnum, sprite,
                     pack ? "\nPACK: " : "", pack ? pack : "");
            *model = true;
            return picnum;
        }
        surface = "SPRITE";
        tile = gpSprite[sprite].picnum;
    }
    else if (wall >= 0)
    {
        bool overlay = (gpWall[wall].cstat & (WALLSTAT_MASKED | WALLSTAT_ONE_WAY)) != 0;

        surface = overlay ? "WALL OVERLAY" : "WALL";
        tile = overlay ? gpWall[wall].overpicnum : gpWall[wall].picnum;
    }
    else if (sector >= 0)
    {
        getzsOfSlope(sector, x, y, &ceilingZ, &floorZ);
        bool floorHit = abs(z - floorZ) < abs(z - ceilingZ);

        surface = floorHit ? "FLOOR" : "CEILING";
        tile = floorHit ? gpSector[sector].floorpicnum : gpSector[sector].ceilingpicnum;
    }
    else
        return -1;

    const char *pack = textures_cached_pack(tile);

    snprintf(text, size, "%s  |  textures/" TILE_FILENAME "%s%s", surface, tile, pack ? "\nPACK: " : "",
             pack ? pack : "");
    return tile;
}

void devtool_export_original(int picnum, bool model, char *text, size_t size)
{
    ExportList list = model ? (getSkeleton(picnum) ? EXPORT_CHARACTERS : EXPORT_PROPS) : EXPORT_TEXTURES;

    export_item(list, picnum, text, size);
}

/* Wait for the map's opening scene to hand over the player. */
static void place_player(void)
{
    Player *who = &gPlayer[sPlayer];
    s16 sector;

    if ((sPlayer >= gPlayerCount) || (PLAYER_SPRITE(who) < 0) || !player_is_in_live_play(sPlayer))
        return;

    sPlacePending = false;
    sector = who->cursectnum;
    updateSectorZ(sPlace[PLACE_X], sPlace[PLACE_Y], sPlace[PLACE_Z], &sector);
    if (sector < 0)
    {
        fprintf(stderr, "-pos: outside the level\n");
        return;
    }
    who->xpos = sPlace[PLACE_X];
    who->ypos = sPlace[PLACE_Y];
    who->zpos = sPlace[PLACE_Z];
    who->ang = sPlace[PLACE_ANGLE] & ANGLE_MASK;
    PLAYER_LOOK_PITCH(who) = sPlace[PLACE_PITCH];
    who->cursectnum = sector;
    smooth_mark_teleported(PLAYER_SPRITE(who));
}

void devtool_load_map(void)
{
    sCheatsStarted = false;
}

void devtool_tick(void)
{
    s32 i;

    if (!sCheatsStarted && cheats_can_give())
    {
        for (i = 1; i < sArgCount; i++)
            cheats_apply_flag(sArgs[i]);
        sCheatsStarted = true;
    }
    if (sPlacePending)
        place_player();
}
