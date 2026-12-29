#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/8E670.h"
#include "code0/A06F0.h"
#include "code1/EB300.h"
#include "code1/code1.h"
#include "static/mapinfo.h"

#include "demo.h"
#include "difficulty.h"
#include "file.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "savegame.h"
#include "campaign.h"

#define PATH           SAVEGAME_FOLDER "/campaign.txt"
#define BACKUP_PATH    SAVEGAME_FOLDER "/campaign.bak"
#define DAMAGED_PATH   SAVEGAME_FOLDER "/campaign.damaged"
#define TEMP_PATH      SAVEGAME_FOLDER "/campaign.tmp"
#define FORMAT         1
#define RATING_MAX     100
#define NO_COURSE_TIME UINT32_MAX
#define FAILED_MESSAGE "PROGRESS NOT SAVED"

typedef struct {
    uint16_t found, total;
} CampaignCount;

typedef struct {
    bool cleared;
    uint32_t time;
    CampaignCount kills, babes, secrets;
    uint8_t rating;
} CampaignBest;

typedef struct {
    u32 reached, found, skins, cheats, cheatWeapons, cheatsMenu, parts, courseBest, trained;
    CampaignBest best[MAP_THE_END][DIFFICULTY_COUNT];
    LevelRecord gear[MAP_THE_END];
} Campaign;

static const char *const sDifficulties[DIFFICULTY_COUNT] = { "easy", "normal", "hard", "damn_im_good" };

static const struct {
    const char *name;
    size_t offset;
    bool mask;
} sNumbers[] = {
    { "reached", offsetof(Campaign, reached) },
    { "skins", offsetof(Campaign, skins), true },
    { "cheats", offsetof(Campaign, cheats), true },
    { "cheat_weapons", offsetof(Campaign, cheatWeapons), true },
    { "cheats_menu", offsetof(Campaign, cheatsMenu) },
    { "parts", offsetof(Campaign, parts), true },
    { "course_best", offsetof(Campaign, courseBest) },
    { "trained", offsetof(Campaign, trained) },
};

static const s32 sSecretLevels[] = { MAP_WETWORLD, MAP_GOING_DOWN_THE_RACK };

typedef enum { CAMPAIGN_MISSING, CAMPAIGN_UNREADABLE, CAMPAIGN_UNSUPPORTED, CAMPAIGN_DAMAGED, CAMPAIGN_OK } ReadResult;

static Campaign sCampaign, sRead;
static bool sCanSave;
bool gCarryGear = true;

static void clear(Campaign *campaign)
{
    memset(campaign, 0, sizeof(*campaign));
    campaign->courseBest = NO_COURSE_TIME;
}

static u32 *field_in(Campaign *campaign, s32 index)
{
    return (u32 *)((u8 *)campaign + sNumbers[index].offset);
}

static u8 *secret_flag(s32 map)
{
    return (map == MAP_WETWORLD) ? &PROGRESS_WETWORLD(&gProgress) : &PROGRESS_GOING_DOWN(&gProgress);
}

static char *read_word(char **cursor)
{
    char *start = *cursor + strspn(*cursor, " \t\r");
    char *end = start + strcspn(start, " \t\r");

    *cursor = (*end != 0) ? end + 1 : end;
    *end = 0;
    return start;
}

static bool read_number(char **cursor, u32 *value)
{
    char *text = read_word(cursor);
    char *end;
    unsigned long long number;

    number = strtoull(text, &end, 0);
    if ((*text < '0') || (*text > '9') || (*end != 0) || (number > UINT32_MAX))
        return false;
    *value = (u32)number;
    return true;
}

static bool read_short(char **cursor, u16 *value)
{
    u32 read;

    if (!read_number(cursor, &read) || (read > UINT16_MAX))
        return false;
    *value = (u16)read;
    return true;
}

static bool read_shorts(char **cursor, u16 *values, size_t count)
{
    size_t i;

    for (i = 0; i < count; i++)
        if (!read_short(cursor, &values[i]))
            return false;
    return true;
}

static bool read_level(char **cursor, u32 *map)
{
    return read_number(cursor, map) && (*map < MAP_THE_END);
}

static bool read_count(char **cursor, CampaignCount *count)
{
    return read_short(cursor, &count->found) && read_short(cursor, &count->total) && (count->found <= count->total);
}

static bool read_best(char *cursor, Campaign *into)
{
    CampaignBest best = { true };
    const char *named;
    char *key;
    u32 map, difficulty, rating = 0;
    bool time = false, kills = false, babes = false, secrets = false, rated = false;
    bool ok = read_level(&cursor, &map);

    named = read_word(&cursor);
    for (difficulty = 0; (difficulty < DIFFICULTY_COUNT) && (strcmp(named, sDifficulties[difficulty]) != 0);
         difficulty++)
        ;
    ok = ok && (difficulty < DIFFICULTY_COUNT);
    while (ok && (*(key = read_word(&cursor)) != 0))
    {
        if (strcmp(key, "time") == 0)
            ok = time = read_number(&cursor, &best.time);
        else if (strcmp(key, "kills") == 0)
            ok = kills = (difficulty == DIFFICULTY_DAMN) ? (strcmp(read_word(&cursor), "N/A") == 0)
                                                         : read_count(&cursor, &best.kills);
        else if (strcmp(key, "babes") == 0)
            ok = babes = read_count(&cursor, &best.babes);
        else if (strcmp(key, "secrets") == 0)
            ok = secrets = read_count(&cursor, &best.secrets);
        else if (strcmp(key, "rating") == 0)
            ok = rated = read_number(&cursor, &rating) && (rating <= RATING_MAX);
        else
            read_word(&cursor);
    }
    if (!ok || !time || !kills || !babes || !secrets || !rated)
        return false;
    best.rating = (u8)rating;
    into->best[map][difficulty] = best;
    return true;
}

static bool read_gear(char *cursor, Campaign *into)
{
    LevelRecord gear = { 0 };
    char *key;
    u32 map;
    bool health = false, weapon = false, weapons = false, items = false;
    bool ok = read_level(&cursor, &map);

    while (ok && (*(key = read_word(&cursor)) != 0))
    {
        if (strcmp(key, "health") == 0)
            ok = health = read_short(&cursor, &LEVEL_RECORD_HEALTH(&gear));
        else if (strcmp(key, "weapon") == 0)
            ok = weapon = read_short(&cursor, &LEVEL_RECORD_WEAPON(&gear)) &&
                          (LEVEL_RECORD_WEAPON(&gear) < ARRAY_COUNT(LEVEL_RECORD_WEAPONS(&gear)));
        else if (strcmp(key, "weapons") == 0)
        {
            size_t i;

            for (i = 0; i < ARRAY_COUNT(LEVEL_RECORD_WEAPONS(&gear)); i++)
                if (!read_shorts(&cursor, LEVEL_RECORD_WEAPONS(&gear)[i], ARRAY_COUNT(LEVEL_RECORD_WEAPONS(&gear)[i])))
                    return false;
            weapons = true;
        }
        else if (strcmp(key, "items") == 0)
            ok = items = read_shorts(&cursor, LEVEL_RECORD_ITEMS(&gear), ARRAY_COUNT(LEVEL_RECORD_ITEMS(&gear)));
        else
            read_word(&cursor);
    }
    if (!ok || !health)
        return false;
    if (LEVEL_RECORD_HEALTH(&gear) == 0)
        return true;
    if (!weapon || !weapons || !items)
        return false;
    into->gear[map] = gear;
    return true;
}

static bool read_line(const char *name, char *cursor, Campaign *into)
{
    u32 value;
    s32 i;

    if (strcmp(name, "best") == 0)
        return read_best(cursor, into);
    if (strcmp(name, "gear") == 0)
        return read_gear(cursor, into);
    if (strcmp(name, "found") == 0)
    {
        do
        {
            if (!read_level(&cursor, &value))
                return false;
            into->found |= 1u << value;
        } while (cursor[strspn(cursor, " \t\r")] != 0);
        return true;
    }
    for (i = 0; i < ARRAY_COUNT(sNumbers); i++)
        if (strcmp(name, sNumbers[i].name) == 0)
            return read_number(&cursor, field_in(into, i)) && (*read_word(&cursor) == 0);
    return true;
}

static ReadResult parse(char *text, Campaign *into)
{
    char *line = text;
    char *next;
    u32 format;
    s32 i;
    bool opened = false;

    clear(into);
    for (; line != NULL; line = next)
    {
        char *cursor = line;
        const char *name;

        next = strchr(line, '\n');
        if (next != NULL)
            *next++ = 0;
        name = read_word(&cursor);
        if (*name == 0)
            continue;
        if (!opened)
        {
            if (strcmp(name, "campaign") != 0)
                return CAMPAIGN_DAMAGED;
            if (!read_number(&cursor, &format) || (format != FORMAT))
                return CAMPAIGN_UNSUPPORTED;
            opened = true;
        }
        else if (strcmp(name, "end") == 0)
        {
            if (into->reached > MAP_THE_END)
                return CAMPAIGN_DAMAGED;
            /* A normal exit skips the secret. Only a secret exit can leave it as the last open level. */
            for (i = 0; i < ARRAY_COUNT(sSecretLevels); i++)
                if ((into->reached == (u32)sSecretLevels[i]) && !(into->found & (1u << sSecretLevels[i])))
                    return CAMPAIGN_DAMAGED;
            return CAMPAIGN_OK;
        }
        else if (!read_line(name, cursor, into))
            return CAMPAIGN_DAMAGED;
    }
    return CAMPAIGN_DAMAGED;
}

static ReadResult read_file(const char *path)
{
    size_t size;
    bool missing;
    char *text = (char *)file_read_optional(path, &size, &missing);
    ReadResult result;

    if (text == NULL)
        return missing ? CAMPAIGN_MISSING : CAMPAIGN_UNREADABLE;
    result = parse(text, &sRead);
    free(text);
    return result;
}

static bool replaceable(ReadResult result)
{
    return (result != CAMPAIGN_UNREADABLE) && (result != CAMPAIGN_UNSUPPORTED);
}

static void write_best(FILE *out, s32 map, s32 difficulty)
{
    const CampaignBest *best = &sCampaign.best[map][difficulty];

    fprintf(out, "best %d %s time %u kills ", map, sDifficulties[difficulty], best->time);
    if (difficulty == DIFFICULTY_DAMN)
        fputs("N/A", out);
    else
        fprintf(out, "%u %u", best->kills.found, best->kills.total);
    fprintf(out, " babes %u %u secrets %u %u rating %u\n", best->babes.found, best->babes.total, best->secrets.found,
            best->secrets.total, best->rating);
}

static void write_numbers(FILE *out, const u16 *values, size_t count)
{
    size_t i;

    for (i = 0; i < count; i++)
        fprintf(out, " %u", values[i]);
}

static void write_gear(FILE *out, s32 map)
{
    const LevelRecord *gear = &sCampaign.gear[map];
    size_t i;

    fprintf(out, "gear %d health %u weapon %u", map, LEVEL_RECORD_HEALTH(gear), LEVEL_RECORD_WEAPON(gear));
    fprintf(out, " weapons");
    for (i = 0; i < ARRAY_COUNT(LEVEL_RECORD_WEAPONS(gear)); i++)
        write_numbers(out, LEVEL_RECORD_WEAPONS(gear)[i], ARRAY_COUNT(LEVEL_RECORD_WEAPONS(gear)[i]));
    fprintf(out, " items");
    write_numbers(out, LEVEL_RECORD_ITEMS(gear), ARRAY_COUNT(LEVEL_RECORD_ITEMS(gear)));
    fprintf(out, "\n");
}

static bool write_file(const char *path)
{
    FILE *out = file_open(path, "w");
    s32 i, map, difficulty;

    if (out == NULL)
        return false;

    fprintf(out, "campaign %d\n", FORMAT);
    for (i = 0; i < ARRAY_COUNT(sNumbers); i++)
    {
        u32 value = *field_in(&sCampaign, i);

        if ((sNumbers[i].offset != offsetof(Campaign, courseBest)) || (value != NO_COURSE_TIME))
            fprintf(out, sNumbers[i].mask ? "%s 0x%08x\n" : "%s %u\n", sNumbers[i].name, value);
    }
    if (sCampaign.found != 0)
    {
        fprintf(out, "found");
        for (map = 0; map < MAP_THE_END; map++)
            if (sCampaign.found & (1u << map))
                fprintf(out, " %d", map);
        fprintf(out, "\n");
    }
    for (map = 0; map < MAP_THE_END; map++)
        for (difficulty = 0; difficulty < DIFFICULTY_COUNT; difficulty++)
            if (sCampaign.best[map][difficulty].cleared)
                write_best(out, map, difficulty);
    for (map = 0; map < MAP_THE_END; map++)
        if (LEVEL_RECORD_HEALTH(&sCampaign.gear[map]) != 0)
            write_gear(out, map);
    fprintf(out, "end\n");
    return file_close_synced(out);
}

/* Recheck both destinations before replacement. Never rotate damage over the recovery copy. */
static bool publish(void)
{
    ReadResult primary = read_file(PATH);

    if (primary == CAMPAIGN_OK)
    {
        if (!replaceable(read_file(BACKUP_PATH)) || !file_replace(PATH, BACKUP_PATH))
            return false;
    }
    else if (primary == CAMPAIGN_DAMAGED)
    {
        if (!file_replace(PATH, DAMAGED_PATH))
            return false;
    }
    else if (primary != CAMPAIGN_MISSING)
        return false;

    return file_replace(TEMP_PATH, PATH);
}

static bool save(void)
{
    if (!sCanSave || !file_make_folder(SAVEGAME_FOLDER))
        return false;
    if (!write_file(TEMP_PATH))
    {
        remove(TEMP_PATH);
        return false;
    }
    return publish();
}

void campaign_merge_unlocks(void)
{
    gUnlockedSkin |= (s32)sCampaign.skins;
    gUnlockedCheat |= (s32)sCampaign.cheats;
    gUnlockedCheatWeapons |= (u16)sCampaign.cheatWeapons;
    if (sCampaign.cheatsMenu != 0)
        CONFIG_CHEATS_UNLOCKED(&gConfig) = 1;
    gCourseBestSeconds = MIN(gCourseBestSeconds, sCampaign.courseBest);
}

static void keep_count(CampaignCount *best, u16 found, u16 total)
{
    found = MIN(found, total);
    if (found < best->found)
        return;
    best->found = found;
    best->total = total;
}

static void keep_best(CampaignBest *best)
{
    u32 time = (u32)LEVEL_STATS_TIME(&gLevelStats);

    if (!best->cleared || (time < best->time))
        best->time = time;
    best->cleared = true;
    if (gConfig.difficulty != DIFFICULTY_DAMN)
        keep_count(&best->kills, gLevelStats.enemies_killed, gLevelStats.enemies_total);
    keep_count(&best->babes, gLevelStats.babes_saved, gLevelStats.babes_total);
    keep_count(&best->secrets, gLevelStats.secrets_found, gLevelStats.secrets_total);
    best->rating = (u8)MAX(best->rating, MIN(LEVEL_STATS_RATING(&gLevelStats), RATING_MAX));
}

static void show_best(LevelRecord *record, const CampaignBest *best)
{
    LEVEL_RECORD_TIME(record) = (s32)best->time;
    LEVEL_RECORD_RATING(record) = best->rating;
    record->enemies_killed = best->kills.found;
    record->enemies_total = best->kills.total;
    record->babes_saved = best->babes.found;
    record->babes_total = best->babes.total;
    record->secrets_found = best->secrets.found;
    record->secrets_total = best->secrets.total;
}

void campaign_load(void)
{
    ReadResult result = read_file(PATH);

    /* Progress begun without access to the original must not overwrite it later. */
    sCanSave = replaceable(result);
    if (result != CAMPAIGN_OK)
    {
        result = read_file(BACKUP_PATH);
        sCanSave = sCanSave && replaceable(result);
    }
    if (result == CAMPAIGN_OK)
        sCampaign = sRead;
    else
        clear(&sCampaign);
    campaign_merge_unlocks();
}

static void restore_levels(void)
{
    s32 i;

    PROGRESS_REACHED(&gProgress) = (u8)MIN(sCampaign.reached, MAP_THE_END);
    for (i = 0; i < ARRAY_COUNT(sSecretLevels); i++)
        *secret_flag(sSecretLevels[i]) = (sCampaign.found & (1u << sSecretLevels[i])) != 0;
}

void campaign_restore(void)
{
    s32 difficulty = gConfig.difficulty;
    s32 map;

    /* The demo header specifies a map and difficulty, but no previous level's gear. */
    if (demo_holds_settings())
        return;

    restore_levels();
    for (map = 0; map < MAP_THE_END; map++)
    {
        if (LEVEL_RECORD_HEALTH(&sCampaign.gear[map]) != 0)
            PROGRESS_LEVELS(&gProgress)[map] = sCampaign.gear[map];
        show_best(&PROGRESS_LEVELS(&gProgress)[map], &sCampaign.best[map][difficulty]);
    }
    gProgress.unlocked_skin = (s32)sCampaign.skins;
    gProgress.unlocked_cheat = (s32)sCampaign.cheats;
    gProgress.unlocked_cheat_weapons = (u16)sCampaign.cheatWeapons;
    gProgress.time_machine_part = (s32)sCampaign.parts;
    gTimeMachinePart = (s32)sCampaign.parts;
    campaign_merge_unlocks();
}

void campaign_record_cleared_level(void)
{
    s32 map = gMapNum;
    s32 i;

    if (demo_protects_progress())
        return;

    sCampaign.reached = MAX(sCampaign.reached, PROGRESS_REACHED(&gProgress));
    for (i = 0; i < ARRAY_COUNT(sSecretLevels); i++)
        if (*secret_flag(sSecretLevels[i]) != 0)
            sCampaign.found |= 1u << sSecretLevels[i];
    sCampaign.skins |= (u32)gUnlockedSkin;
    sCampaign.cheats |= (u32)gUnlockedCheat;
    sCampaign.cheatWeapons |= gUnlockedCheatWeapons;
    sCampaign.cheatsMenu |= CONFIG_CHEATS_UNLOCKED(&gConfig) != 0;
    sCampaign.parts |= (u32)gTimeMachinePart;
    sCampaign.courseBest = MIN(sCampaign.courseBest, gCourseBestSeconds);
    sCampaign.trained |= map == MAP_BASE;

    if ((map < MAP_THE_END) && (gPlayerCount == 1))
    {
        keep_best(&sCampaign.best[map][gConfig.difficulty]);
        if (gReplayingLevel == 0)
            sCampaign.gear[map] = PROGRESS_LEVELS(&gProgress)[map];
    }
    if (!save())
        showMessage(0, FAILED_MESSAGE);
}

bool campaign_is_complete(void)
{
    s32 i;

    if (sCampaign.reached < MAP_THE_END)
        return false;
    for (i = 0; i < ARRAY_COUNT(sSecretLevels); i++)
        if (!(sCampaign.found & (1u << sSecretLevels[i])))
            return false;
    return true;
}

bool campaign_unlock(void)
{
    u32 reached = sCampaign.reached, found = sCampaign.found;
    s32 i;

    if (demo_protects_progress() || demo_holds_settings())
        return false;
    if (campaign_is_complete())
        return true;

    /* Passing the final map marks every level cleared without inventing personal bests or gear. */
    sCampaign.reached = MAP_THE_END;
    for (i = 0; i < ARRAY_COUNT(sSecretLevels); i++)
        sCampaign.found |= 1u << sSecretLevels[i];
    if (!save())
    {
        sCampaign.reached = reached;
        sCampaign.found = found;
        return false;
    }

    restore_levels();
    /* The carousel only allocated thumbnails for the levels available when it opened. */
    if (gGameState == GAME_STATE_CAROUSEL)
        queueProc(openLevelSelect);
    return true;
}

int campaign_time_limit_ticks(void)
{
    static const s32 minesSeconds[] = { 720, 600, 480 };
    static const s32 siegeSeconds[] = { 120, 90, 60 };

    if (gMapNum == MAP_PROBING_THE_DEPTHS)
        return minesSeconds[difficulty_base()] * TICKS_PER_SECOND;
    if (gMapNum == MAP_UNDER_SIEGE)
        return siegeSeconds[difficulty_base()] * TICKS_PER_SECOND;
    return 0;
}

void campaign_begin_at(int map)
{
    /* The game's reset flag belongs to this run and follows it through saves and restarts. */
    gRestartLevel = !gCarryGear && (campaign_gear_source(map) >= 0);
}

int campaign_gear_source(int map)
{
    s32 source;

    if ((map <= MAP_MEAN_STREETS) || (map >= MAP_THE_END) || (map == MAP_NUCLEAR_WINTER) ||
        (map == MAP_DRY_TOWN) || (map == MAP_JAIL_BREAK) || (map == MAP_THE_WHITECHAPEL_KILLINGS) ||
        (map == MAP_THE_BROTHERS_NUKEM))
        return -1;

    /* A discovered secret may still be unfinished. Use the regular exit's gear in that case. */
    source = map - 1;
    if (((source == MAP_WETWORLD) || (source == MAP_GOING_DOWN_THE_RACK)) &&
        (!*secret_flag(source) || !LEVEL_RECORD_HEALTH(&PROGRESS_LEVELS(&gProgress)[source])))
        source--;
    return LEVEL_RECORD_HEALTH(&PROGRESS_LEVELS(&gProgress)[source]) ? source : -1;
}

bool campaign_has_progress(void)
{
    return (sCampaign.reached > 0) || (sCampaign.trained != 0);
}

bool campaign_course_best_text(char *text, size_t size)
{
    if (gCourseBestSeconds == NO_COURSE_TIME)
        return false;
    snprintf(text, size, "%u : %02u", gCourseBestSeconds / 60, gCourseBestSeconds % 60);
    return true;
}
