#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "code1/code1.h"
#include "code0/A06F0.h"
#include "code0/debug.h"
#include "code0/9410.h"
#include "code0/8E670.h"
#include "code0/37090.h"
#include "static/mapinfo.h"

#include "audio/playback.h"
#include "audio/soundtrack.h"
#include "campaign.h"
#include "computer.h"
#include "configfile.h"
#include "damage.h"
#include "cutscene_skip.h"
#include "demo.h"
#include "devtool.h"
#include "display.h"
#include "file.h"
#include "gamenames.h"
#include "input.h"
#include "levels.h"
#include "objectives.h"
#include "options.h"
#include "overclocked.h"
#include "player_state.h"
#include "png.h"
#include "port.h"
#include "samples.h"
#include "smooth.h"
#include "snapshot.h"
#include "wheel.h"
#include "window.h"
#include "savegame.h"

#define SAVE_EXT         ".sav"
#define PICTURE_EXT      ".png"
#define TEMP_EXT         ".tmp"
#define FILE_MAGIC       0x56535A44
#define PATH_LENGTH      96
#define QUICK_KEPT       3
#define AUTO_KEPT        3
#define THUMB_WIDTH      128
#define THUMB_HEIGHT     96
#define THUMB_CHANNELS   3
#define FIRST_DUPLICATE  2
/* The longest stem (quick-YYYYMMDD-HHMMSS) leaves a dash and nine digits. */
#define MAX_COPY         999999999
#define CAPACITY_MIN     16
#define STAMP_LENGTH     16
#define FAILED_MESSAGE   "SAVE FAILED"
#define REFUSED_MESSAGE  "CAN'T SAVE NOW"
#define BROKEN_MESSAGE   "LOAD FAILED"
#define LOADED_MESSAGE   "GAME LOADED"
#define NO_QUICK_MESSAGE "NO QUICKSAVE FOUND"

#define CHECKPOINT_SETTLE_TICKS TICKS_PER_SECOND
#define MINE_ESCAPE_TICKS       (60 * TICKS_PER_SECOND)

static const char *const sPrefix[SAVE_KIND_COUNT] = { "save", "quick", "auto" };
static const char *const sTitle[SAVE_KIND_COUNT] = { NULL, "QUICKSAVE", "AUTOSAVE" };
static const s32 sKept[SAVE_KIND_COUNT] = { 0, QUICK_KEPT, AUTO_KEPT };
static const char *const sSavedMessage[SAVE_KIND_COUNT] = { "GAME SAVED", "QUICKSAVED", "AUTOSAVED" };

static SaveEntry *sEntries;
static s32 sCount, sCapacity;
static struct {
    bool wanted;
    SaveKind kind;
    char name[SAVEGAME_NAME_LENGTH];
    char replaced[SAVEGAME_FILE_LENGTH];
} sSave;
static Snapshot *sLoad;
static char sThumbnailPending[SAVEGAME_FILE_LENGTH];
static bool sStartSavePending, sCapturing;
static struct {
    s32 reached;
    s32 safeTicks;
    s16 health, armor;
    bool pending;
} sCheckpoint;
static Picture sPicture;
static char sPictureFile[SAVEGAME_FILE_LENGTH];
static u8 sThumb[THUMB_WIDTH * THUMB_HEIGHT * THUMB_CHANNELS];

static void path_of(char *path, const char *file, const char *ext)
{
    snprintf(path, PATH_LENGTH, "%s/%s%s", SAVEGAME_FOLDER, file, ext);
}

static bool in_play(void)
{
    return game_is_solo_live() && (PLAYER_SPRITE(&gPlayer[0]) >= 0);
}

static bool can_save(void)
{
    return in_play() && (gInPauseMenu == 0) && player_can_act(&gPlayer[0]) && player_has_health(0) &&
           (gLevelExitCountdown == LEVEL_EXIT_IDLE) && !gMapLoadRequest;
}

/* The first save in a second has no suffix. Later ones add -2, -3 and so on. */
static s32 copy_number(const SaveEntry *entry)
{
    size_t stem = strlen(sPrefix[entry->header.kind]) + STAMP_LENGTH;
    const char *suffix;
    unsigned long number;

    if ((strlen(entry->file) <= stem) || (entry->file[stem] != '-'))
        return 1;
    suffix = entry->file + stem + 1;
    if (suffix[strspn(suffix, "0123456789")] != 0)
        return 1;
    number = strtoul(suffix, NULL, 10);
    return ((number >= FIRST_DUPLICATE) && (number <= MAX_COPY)) ? (s32)number : 1;
}

static int newest_first(const void *a, const void *b)
{
    const SaveEntry *first = (const SaveEntry *)a;
    const SaveEntry *second = (const SaveEntry *)b;

    if (first->header.stamp != second->header.stamp)
        return (first->header.stamp < second->header.stamp) ? 1 : -1;
    return copy_number(second) - copy_number(first);
}

static FILE *open_save(const char *file, SaveHeader *header)
{
    char path[PATH_LENGTH];
    FILE *in;

    path_of(path, file, SAVE_EXT);
    in = fopen(path, "rb");
    if ((in != NULL) && ((fread(header, sizeof(*header), 1, in) != 1) || (header->magic != FILE_MAGIC) ||
                         (header->kind < 0) || (header->kind >= SAVE_KIND_COUNT) ||
                         (header->difficulty < DIFFICULTY_EASY) || (header->difficulty >= DIFFICULTY_COUNT)))
    {
        fclose(in);
        return NULL;
    }
    return in;
}

static bool name_taken(const char *name)
{
    s32 i;

    for (i = 0; i < sCount; i++)
        if ((sEntries[i].header.kind == SAVE_MANUAL) && (strcmp(sEntries[i].header.name, name) == 0))
            return true;
    return false;
}

static void forget_picture(const char *file)
{
    if (strcmp(sPictureFile, file) == 0)
        sPictureFile[0] = 0;
}

static void erase_save(const char *file)
{
    char path[PATH_LENGTH];

    path_of(path, file, SAVE_EXT);
    remove(path);
    path_of(path, file, PICTURE_EXT);
    remove(path);
    forget_picture(file);
}

static void rotate_saves(SaveKind kind)
{
    bool erased = false;
    s32 held = 0;
    s32 i;

    for (i = 0; (sKept[kind] > 0) && (i < sCount); i++)
    {
        if (sEntries[i].loadable && (sEntries[i].header.kind == kind) && (++held > sKept[kind]))
        {
            erase_save(sEntries[i].file);
            erased = true;
        }
    }
    if (erased)
        savegame_refresh();
}

static void shrink_frame(const u8 *frame, s32 across, s32 height, u8 *thumb)
{
    s32 x, y, channel;

    for (y = 0; y < THUMB_HEIGHT; y++)
    {
        s32 top = (y * height) / THUMB_HEIGHT;
        s32 rows = MAX((((y + 1) * height) / THUMB_HEIGHT) - top, 1);

        for (x = 0; x < THUMB_WIDTH; x++)
        {
            s32 left = (x * across) / THUMB_WIDTH;
            s32 columns = MAX((((x + 1) * across) / THUMB_WIDTH) - left, 1);
            u32 sum[THUMB_CHANNELS] = { 0 };
            s32 row, column;

            for (row = top; row < top + rows; row++)
                for (column = left; column < left + columns; column++)
                    for (channel = 0; channel < THUMB_CHANNELS; channel++)
                        sum[channel] += frame[(((row * across) + column) * THUMB_CHANNELS) + channel];
            for (channel = 0; channel < THUMB_CHANNELS; channel++)
                thumb[(((y * THUMB_WIDTH) + x) * THUMB_CHANNELS) + channel] = (u8)(sum[channel] / (rows * columns));
        }
    }
}

/* Read this draw's back buffer before presenting it. Process those pixels
   immediately after the swap, before the next input poll or menu action. */
static struct {
    u8 *frame;
    s32 across, height;
    char path[PATH_LENGTH];
} sPreview;

void savegame_finish_preview(void)
{
    if (!sPreview.frame)
        return;
    shrink_frame(sPreview.frame, sPreview.across, sPreview.height, sThumb);
    free(sPreview.frame);
    sPreview.frame = NULL;
    png_write(sPreview.path, THUMB_WIDTH, THUMB_HEIGHT, sThumb, THUMB_CHANNELS, true);
}

static void capture_thumbnail(const char *file)
{
    s32 width, height, across;

    window_drawable_size(&width, &height);
    across = MIN(width, (height * THUMB_WIDTH) / THUMB_HEIGHT);
    if ((across <= 0) || (height <= 0))
        return;
    sPreview.frame = display_read_pixels((width - across) / 2, 0, across, height);
    if (!sPreview.frame)
        return;
    sPreview.across = across;
    sPreview.height = height;
    path_of(sPreview.path, file, PICTURE_EXT);
    forget_picture(file);
}

static bool save_exists(const char *file)
{
    char path[PATH_LENGTH];
    struct stat status;

    path_of(path, file, SAVE_EXT);
    return stat(path, &status) == 0;
}

static void write_save(SaveKind kind, const char *name, const char *replaced)
{
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    SaveHeader header = { FILE_MAGIC, kind, gMapNum, gConfig.difficulty, (s64)now };
    char file[SAVEGAME_FILE_LENGTH];
    char stamp[STAMP_LENGTH];
    char path[PATH_LENGTH];
    char temp[PATH_LENGTH];
    FILE *out;
    bool ok;
    s32 copy = 1;

    if ((local == NULL) || !strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local))
    {
        showMessage(0, FAILED_MESSAGE);
        return;
    }
    if (sTitle[kind] != NULL)
        snprintf(header.name, sizeof(header.name), "%s: %s", sTitle[kind], levels_get_name(gMapNum));
    else
        snprintf(header.name, sizeof(header.name), "%s", name);

    /* The list is newest first. If the clock went backwards, keep the current time in the filename
       but continue the latest sequence so rotation cannot delete the save we just made. */
    if ((sCount > 0) && (sEntries[0].header.stamp >= header.stamp))
    {
        header.stamp = sEntries[0].header.stamp;
        copy = copy_number(&sEntries[0]) + 1;
    }
    for (;; copy++)
    {
        if (copy > MAX_COPY)
        {
            showMessage(0, FAILED_MESSAGE);
            return;
        }
        if (copy == 1)
            snprintf(file, sizeof(file), "%s-%s", sPrefix[kind], stamp);
        else
            snprintf(file, sizeof(file), "%s-%s-%d", sPrefix[kind], stamp, copy);
        if (!save_exists(file))
            break;
    }
    path_of(path, file, SAVE_EXT);
    path_of(temp, file, TEMP_EXT);
    file_make_folder(SAVEGAME_FOLDER);
    out = file_open(temp, "wbx");
    if (out == NULL)
    {
        showMessage(0, FAILED_MESSAGE);
        return;
    }

    ok = (fwrite(&header, sizeof(header), 1, out) == 1) && snapshot_write(out);
    ok = file_close_synced(out) && ok;
    if (!ok || (rename(temp, path) != 0))
    {
        remove(temp);
        showMessage(0, FAILED_MESSAGE);
        return;
    }

    snprintf(sThumbnailPending, sizeof(sThumbnailPending), "%s", file);
    if ((replaced[0] != 0) && (strcmp(replaced, file) != 0))
        erase_save(replaced);
    if ((sKept[kind] > 0) && (sCount >= sKept[kind]))
    {
        savegame_refresh();
        rotate_saves(kind);
    }
    showMessage(0, sSavedMessage[kind]);
}

/* A deferred overwrite and its picture belong to the world that requested them. */
static void cancel_pending_save(void)
{
    sSave.wanted = false;
    sThumbnailPending[0] = 0;
    sCapturing = false;
}

static Snapshot *read_save(const SaveEntry *entry)
{
    SaveHeader header;
    FILE *in = open_save(entry->file, &header);
    Snapshot *snapshot;

    if (in == NULL)
        return NULL;
    /* The file may have been replaced since the menu or automatic search listed it. */
    header.name[SAVEGAME_NAME_LENGTH - 1] = 0;
    snapshot = (memcmp(&header, &entry->header, sizeof(header)) == 0) ? snapshot_read(in) : NULL;
    if (fclose(in) != 0)
    {
        free(snapshot);
        return NULL;
    }
    return snapshot;
}

static void restore_save(void)
{
    demo_stop();
    /* Keep the original damage table before the first load from the title screen. */
    damage_apply();
    playback_lock();
    /* Drop the old voices before restoring bank handles and their timers. */
    samples_stop_all();
    snapshot_restore(sLoad);
    configfile_apply_game_preferences();
    soundtrack_load(gMapNum);
    audio_apply_volume();
    playback_unlock();
    samples_apply_interactions();
    free(sLoad);
    sLoad = NULL;
    cancel_pending_save();
    sStartSavePending = false;
    sCheckpoint.pending = false;
    sCheckpoint.reached = objectives_checkpoint_count();
    gfx_texture_cache_clear();
    smooth_forget();
    overclocked_load_players();
    options_apply_views();
    overclocked_reset_unsaved();
    damage_apply();
    playback_set_silent(cutscene_skip_is_fast_forwarding());
    campaign_merge_unlocks();
    input_suppress_held();
    showMessage(0, LOADED_MESSAGE);
}

static void request_save(SaveKind kind, const char *name, const char *replaced)
{
    sSave.wanted = true;
    sSave.kind = kind;
    snprintf(sSave.name, sizeof(sSave.name), "%s", name);
    snprintf(sSave.replaced, sizeof(sSave.replaced), "%s", replaced);
}

static const char *autosave_to_replace(void)
{
    s32 i;

    for (i = 0; i < sCount; i++)
        if (sEntries[i].loadable && (sEntries[i].header.kind == SAVE_AUTO))
            return (sEntries[i].header.map == gMapNum) ? sEntries[i].file : "";
    return "";
}

/* Continue needs a complete image before it can decline the normal restart after death. */
static bool load_latest(bool quick)
{
    s32 i;

    free(sLoad);
    sLoad = NULL;
    savegame_refresh();
    for (i = 0; i < sCount; i++)
    {
        const SaveEntry *entry = &sEntries[i];

        if (!entry->loadable || (entry->header.kind == SAVE_MANUAL) || (quick && (entry->header.kind != SAVE_QUICK)))
            continue;
        if (!quick && ((entry->header.map != gMapNum) || (entry->header.difficulty != gConfig.difficulty)))
            break;
        sLoad = read_save(entry);
        if (sLoad != NULL)
            return true;
    }
    return false;
}

void savegame_refresh(void)
{
    DIR *folder = opendir(SAVEGAME_FOLDER);
    struct dirent *found;

    sCount = 0;
    while ((folder != NULL) && ((found = readdir(folder)) != NULL))
    {
        const char *ext = strrchr(found->d_name, '.');
        size_t length = (ext != NULL) ? (size_t)(ext - found->d_name) : 0;
        SaveHeader header;
        SaveEntry *entry;
        char file[SAVEGAME_FILE_LENGTH];
        s32 capacity;
        FILE *in;

        if ((ext == NULL) || (strcmp(ext, SAVE_EXT) != 0) || (length == 0) || (length >= SAVEGAME_FILE_LENGTH))
            continue;
        if (sCount == sCapacity)
        {
            capacity = MAX(sCapacity * 2, CAPACITY_MIN);
            entry = (SaveEntry *)realloc(sEntries, capacity * sizeof(SaveEntry));
            if (entry == NULL)
                break;
            sEntries = entry;
            sCapacity = capacity;
        }

        snprintf(file, sizeof(file), "%.*s", (int)length, found->d_name);
        in = open_save(file, &header);
        if (in == NULL)
            continue;

        entry = &sEntries[sCount++];
        snprintf(entry->file, sizeof(entry->file), "%s", file);
        entry->header = header;
        entry->header.name[SAVEGAME_NAME_LENGTH - 1] = 0;
        entry->loadable = snapshot_matches(in);
        fclose(in);
    }
    if (folder != NULL)
        closedir(folder);
    if (sCount > 1)
        qsort(sEntries, sCount, sizeof(SaveEntry), newest_first);
}

int savegame_count(void)
{
    return sCount;
}

const SaveEntry *savegame_get_entry(int index)
{
    return &sEntries[index];
}

void savegame_default_name(char *name)
{
    char suffix[sizeof(" 2147483647")];
    s32 copy;

    snprintf(name, SAVEGAME_NAME_LENGTH, "%s", levels_get_name(gMapNum));
    for (copy = FIRST_DUPLICATE; name_taken(name); copy++)
    {
        snprintf(suffix, sizeof(suffix), " %d", copy);
        snprintf(name, SAVEGAME_NAME_LENGTH, "%.*s%s", (int)(SAVEGAME_NAME_LENGTH - 1 - strlen(suffix)),
                 levels_get_name(gMapNum), suffix);
    }
}

void savegame_save(const char *name, const SaveEntry *replaced)
{
    if (!demo_protects_progress())
        request_save(SAVE_MANUAL, name, (replaced != NULL) ? replaced->file : "");
}

void savegame_load(const SaveEntry *entry)
{
    if (demo_protects_progress())
        return;

    free(sLoad);
    sLoad = read_save(entry);
    if (sLoad == NULL)
        showMessage(0, BROKEN_MESSAGE);
}

void savegame_delete(const SaveEntry *entry)
{
    if (demo_protects_progress())
        return;
    erase_save(entry->file);
    savegame_refresh();
}

const Picture *savegame_get_picture(const SaveEntry *entry, bool *changed)
{
    char path[PATH_LENGTH];

    *changed = (strcmp(sPictureFile, entry->file) != 0);
    if (*changed)
    {
        free((void *)sPicture.pixels);
        sPicture.pixels = NULL;
        snprintf(sPictureFile, sizeof(sPictureFile), "%s", entry->file);
        path_of(path, entry->file, PICTURE_EXT);
        image_load_colour(path, &sPicture);
    }
    return (sPicture.pixels != NULL) ? &sPicture : NULL;
}

bool savegame_is_playing(void)
{
    return in_play() && !player_is_dead(&gPlayer[0]);
}

void savegame_load_map(void)
{
    free(sLoad);
    sLoad = NULL;
    cancel_pending_save();
    sCheckpoint.reached = 0;
    sCheckpoint.pending = false;
    sStartSavePending = SNAPSHOT_SUPPORTED && !devtool_is_headless() && !demo_protects_progress();
}

/* During the escape a late save can leave too little time to finish. The mine's
   clock runs from level start, so allow both stops while there is time left. */
static bool escaping(void)
{
    switch (gMapNum)
    {
    case MAP_UNDER_SIEGE:
        return gMissionTimerStart != -1;
    case MAP_GOING_DOWN_THE_RACK:
        return gObjectiveState[2] == OBJECTIVE_DONE;
    case MAP_PROBING_THE_DEPTHS:
        return LEVEL_STATS_TIME(&gLevelStats) >= campaign_time_limit_ticks() - MINE_ESCAPE_TICKS;
    default:
        return false;
    }
}

static bool on_safe_ground(void)
{
    const Player *who = &gPlayer[0];

    return can_save() && player_is_on_foot(who) && player_is_on_floor(who) &&
           (PLAYER_RIDE_SPRITE(who) < 0) && !cutscene_skip_is_fast_forwarding();
}

void savegame_checkpoint_tick(bool controlled)
{
    const Actor *actor;
    s32 reached;

    if (!SNAPSHOT_SUPPORTED || devtool_is_headless() || !game_is_solo_live() || demo_protects_progress())
        return;

    /* Track progress even when disabled. Turning the option on should only save future milestones. */
    reached = objectives_checkpoint_count();
    if (reached > sCheckpoint.reached)
    {
        sCheckpoint.reached = reached;
        sCheckpoint.pending = true;
        sCheckpoint.safeTicks = 0;
    }
    if (!sCheckpoint.pending)
        return;
    if (!configMidLevelAutosaves || sStartSavePending || demo_holds_settings() || escaping())
    {
        sCheckpoint.pending = false;
        return;
    }

    if (!controlled || !on_safe_ground())
    {
        sCheckpoint.safeTicks = 0;
        return;
    }
    actor = player_actor(0);
    if (sCheckpoint.safeTicks &&
        ((ACTOR_HEALTH(actor) < sCheckpoint.health) || (ACTOR_ARMOR(actor) < sCheckpoint.armor)))
        sCheckpoint.safeTicks = 0;
    else
        sCheckpoint.safeTicks++;
    sCheckpoint.health = ACTOR_HEALTH(actor);
    sCheckpoint.armor = ACTOR_ARMOR(actor);
}

static bool checkpoint_ready(void)
{
    const Actor *actor;

    if (!sCheckpoint.pending || (sCheckpoint.safeTicks < CHECKPOINT_SETTLE_TICKS) || !configMidLevelAutosaves ||
        sSave.wanted || !on_safe_ground() || demo_holds_settings() || escaping() || wheel_is_open(0) ||
        computer_is_open(0) || (getScreenFlashAlpha(SCREEN_FLASH_WHOLE) > 0))
        return false;

    /* Movement and damage can still change after the player tick and before this frame's save. */
    actor = player_actor(0);
    return (ACTOR_HEALTH(actor) >= sCheckpoint.health) && (ACTOR_ARMOR(actor) >= sCheckpoint.armor);
}

void savegame_frame(void)
{
    bool save = input_action_pressed(ACT_QUICK_SAVE);
    bool load = input_action_pressed(ACT_QUICK_LOAD);

    /* Consume recorded button edges without applying them to the player's saves. */
    if (!SNAPSHOT_SUPPORTED || demo_protects_progress())
        return;

    if (sLoad != NULL)
        restore_save();
    else if (save && can_save())
        request_save(SAVE_QUICK, "", "");
    else if (save && in_play())
        showMessage(0, REFUSED_MESSAGE);
    else if (load && in_play() && !load_latest(true))
        showMessage(0, NO_QUICK_MESSAGE);

    /* Quickload restores on the next frame, before any pending save. */
    if (sLoad != NULL)
    {
        sCapturing = false;
        return;
    }
    if ((gGameState == GAME_STATE_PLAY) && !game_is_solo_live())
        sStartSavePending = false;
    if ((sStartSavePending && !sSave.wanted && can_save() && cutscene_skip_is_level_settled()) || checkpoint_ready())
    {
        savegame_refresh();
        write_save(SAVE_AUTO, "", sStartSavePending ? autosave_to_replace() : "");
        sStartSavePending = false;
        sCheckpoint.pending = false;
    }

    sCapturing =
        (sSave.wanted || (sThumbnailPending[0] != 0)) && can_save() && (getScreenFlashAlpha(SCREEN_FLASH_WHOLE) <= 0);
}

bool savegame_is_capturing(void)
{
    return sCapturing;
}

void savegame_after_draw(void)
{
    if (!sCapturing)
        return;

    if (can_save() && sSave.wanted)
    {
        savegame_refresh();
        write_save(sSave.kind, sSave.name, sSave.replaced);
        sSave.wanted = false;
    }
    if (can_save() && save_exists(sThumbnailPending))
        capture_thumbnail(sThumbnailPending);
    sThumbnailPending[0] = 0;
    sCapturing = false;
}

bool savegame_continue(void)
{
    return SNAPSHOT_SUPPORTED && !demo_protects_progress() && load_latest(false);
}
