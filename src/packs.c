#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "audio/playback.h"
#include "casings.h"
#include "configfile.h"
#include "devtool.h"
#include "file.h"
#include "image.h"
#include "levels.h"
#include "packs.h"
#include "pickups.h"
#include "replacements.h"
#include "samples.h"
#include "screens.h"
#include "skybox.h"
#include "textures.h"

#define ROOT   "packs"
#define LIST   "packs.txt"
#define HEADER "# Replacement Packs, highest priority first"

typedef struct {
    char name[PACK_NAME_LENGTH];
    char root[sizeof(ROOT "//") + PACK_NAME_LENGTH];
    PackContent content;
    struct CasingKind *casings;
    bool enabled, deferredCasings;
} Pack;

/* Pack addresses stay fixed after discovery. Editing the installed list
   leaves the saved positions of missing packs intact. */
static Pack *sPacks, **sInstalled, **sTiles;
static int sCount, sConfigured, sInstalledCount, sTileCount;
static char (*sOff)[PACK_KEY_LENGTH];
static int sOffCount;
static bool sReadFailed, sSaveFailed;
static unsigned sDirtyPictures;
static bool sDiscovered;
static SDL_Thread *sPictureScan, *sChapterScan, *sTitleScan;

static bool valid_name(const char *name)
{
    size_t length = strlen(name);

    return (length > 0) && (length < PACK_NAME_LENGTH) && (name[0] != ' ') && (name[length - 1] != ' ') &&
           (strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_- ") == length);
}

static Pack *find_pack(const char *name)
{
    int i;

    for (i = 0; i < sCount; i++)
        if (SDL_strcasecmp(sPacks[i].name, name) == 0)
            return &sPacks[i];
    return NULL;
}

static Pack *add_pack(const char *name, bool enabled)
{
    Pack *grown = realloc(sPacks, (sCount + 1) * sizeof(Pack));

    if (grown == NULL)
    {
        sReadFailed = true;
        return NULL;
    }
    sPacks = grown;
    sPacks[sCount] = (Pack){ .content = { .id = -1 }, .enabled = enabled };
    strcpy(sPacks[sCount].name, name);
    return &sPacks[sCount++];
}

static int off_index(const char *key)
{
    int i;

    for (i = 0; i < sOffCount; i++)
        if (SDL_strcasecmp(key, sOff[i]) == 0)
            break;
    return i;
}

static bool add_off(const char *key)
{
    void *grown = realloc(sOff, (sOffCount + 1) * sizeof(*sOff));

    if (grown == NULL)
        return false;
    sOff = grown;
    strcpy(sOff[sOffCount++], key);
    return true;
}

static bool set_enabled(const char *key, bool enabled)
{
    int index = off_index(key);

    if (enabled && (index < sOffCount))
    {
        sOffCount--;
        memmove(&sOff[index], &sOff[index + 1], (sOffCount - index) * sizeof(*sOff));
    }
    if (!enabled && (index == sOffCount) && !add_off(key))
    {
        sReadFailed = true;
        sSaveFailed = true;
        return false;
    }
    return true;
}

static bool read_line(char *line)
{
    char *value;
    size_t length;

    line += strspn(line, " \t");
    if ((*line == '\0') || (*line == '#'))
        return true;
    length = strlen(line);
    while ((line[length - 1] == ' ') || (line[length - 1] == '\t'))
        line[--length] = '\0';
    value = line + strcspn(line, " \t");
    if (*value == '\0')
        return false;
    *value++ = '\0';
    value += strspn(value, " \t");
    if (strcmp(line, "off") == 0)
    {
        const char *group = strchr(value, '/');

        if ((strlen(value) >= PACK_KEY_LENGTH) || !file_is_local_path(value) || (group == NULL) ||
            (strchr(group + 1, '/') == NULL))
            return false;
        if ((off_index(value) == sOffCount) && !add_off(value))
            sReadFailed = true;
        return true;
    }
    if (((strcmp(line, "pack") != 0) && (strcmp(line, "disabled") != 0)) || !valid_name(value) ||
        (find_pack(value) != NULL))
        return false;
    return add_pack(value, strcmp(line, "pack") == 0) != NULL;
}

static void read_preferences(void)
{
    bool missing;
    size_t size;
    char *text = file_read_limited(LIST, &size, &missing, 1024 * 1024);
    char *line;

    if (missing)
        return;
    if ((text == NULL) || (memchr(text, 0, size) != NULL))
        sReadFailed = true;
    else
    {
        line = text;
        if ((size >= 3) && (memcmp(text, "\xef\xbb\xbf", 3) == 0))
            line += 3;
        for (line = strtok(line, "\r\n"); line != NULL; line = strtok(NULL, "\r\n"))
            if (!read_line(line))
                fprintf(stderr, LIST ": ignored invalid or duplicate entry starting with '%s'\n", line);
    }
    if (sReadFailed)
        fprintf(stderr, LIST ": could not read preferences, saving disabled\n");
    free(text);
}

static void refresh_models(void)
{
    int i;

    replacements_refresh();
    casings_clear_priority();
    for (i = 0; i < sInstalledCount; i++)
    {
        Pack *pack = sInstalled[i];

        if (!pack->enabled)
            continue;
        if (pack->deferredCasings)
        {
            casings_scan_pack(pack->root, &pack->casings);
            pack->deferredCasings = false;
        }
        casings_add_pack(pack->casings);
    }
}

static bool save_preferences(void)
{
    char temp[sizeof(LIST ".tmp.999")];
    FILE *file;
    int i, next = 0;

    sSaveFailed = true;
    if (sReadFailed)
        return false;
    file = file_open_preferences(LIST, temp, sizeof(temp));
    if (file != NULL)
    {
        fputs(HEADER "\n", file);
        for (i = 0; i < sCount; i++)
        {
            Pack *pack = &sPacks[i];

            if (pack->content.id >= 0)
                pack = sInstalled[next++];
            else if (i >= sConfigured)
                continue;
            fprintf(file, "%s %s\n", pack->enabled ? "pack" : "disabled", pack->name);
        }
        for (i = 0; i < sOffCount; i++)
            fprintf(file, "off %s\n", sOff[i]);
        if (file_commit_preferences(file, temp, LIST))
        {
            sSaveFailed = false;
            return true;
        }
    }
    fprintf(stderr, "Could not save " LIST "\n");
    return false;
}

static bool discover(const char *name, void *unused)
{
    Pack *pack;
    char path[1024];

    int length = snprintf(path, sizeof(path), ROOT "/%s", name);
    if (length < 0 || (size_t)length >= sizeof(path) || !file_is_folder(path))
        return false;
    if (!valid_name(name))
    {
        fprintf(stderr, ROOT "/%s: expected a short pack name using letters, digits, spaces, - or _\n", name);
        return false;
    }
    pack = find_pack(name);
    if (pack == NULL)
        pack = add_pack(name, false);
    if (pack == NULL)
        return true;
    if (pack->root[0] != '\0')
    {
        fprintf(stderr, ROOT "/%s: duplicate name, using %s\n", name, pack->name);
        return false;
    }
    strcpy(pack->name, name);
    snprintf(pack->root, sizeof(pack->root), ROOT "/%s/", name);
    return false;
}

static const struct {
    const char *key, *label;
} sPictures[] = {
    [PACK_TILES] = { "tiles", "TEXTURES" },
    [PACK_TITLE] = { "title", "TITLE SCREEN" },
    [PACK_MENU] = { "menu", "MENU ARTWORK" },
    [PACK_CHAPTERS] = { "chapters", "CHAPTER ART" },
    [PACK_PRESENT_DAY] = { "chapters/present_day", "PRESENT DAY" },
    [PACK_POST_APOCALYPSE] = { "chapters/post_apocalypse", "POST APOCALYPSE" },
    [PACK_WESTERN] = { "chapters/western", "WILD WEST" },
    [PACK_VICTORIAN] = { "chapters/victorian", "VICTORIAN" },
    [PACK_FINAL] = { "chapters/final", "PRESENT DAY 2" },
    [PACK_DUKEMATCH] = { "chapters/dukematch", "DUKEMATCH" },
    [PACK_LEVELS] = { "levels", "LEVEL PREVIEWS" },
    [PACK_SKYBOXES] = { "skyboxes", "SKYBOXES" },
};

bool packs_has_picture(const PackContent *content, int group)
{
    /* A pack containing just one family of pictures already has a master switch. */
    if (group == PACK_CHAPTERS)
        return (content->chapterCount > 1) && (content->hasModels || (content->pictureCount > content->chapterCount));
    if (group == PACK_SKYBOXES)
        return (content->skyboxCount > 1) && (content->hasModels || (content->pictureCount > content->skyboxCount));
    return content->pictures[group].path[0] != '\0';
}

const char *packs_picture_label(int group)
{
    if (packs_is_skybox(group))
        return levels_get_name(group - PACK_SKYBOX_FIRST);
    return sPictures[group].label;
}

static void picture_key(const Pack *pack, int group, char *key)
{
    if (packs_is_skybox(group))
        snprintf(key, PACK_KEY_LENGTH, "%s/textures/skyboxes/%d", pack->name, group - PACK_SKYBOX_FIRST);
    else
        snprintf(key, PACK_KEY_LENGTH, "%s/textures/%s", pack->name, sPictures[group].key);
}

/* The chapter worker writes separate preview slots when it runs alongside this scan. */
static int SDLCALL scan_pictures(void *chapters)
{
    int i;

    for (i = 0; i < sCount; i++)
    {
        Pack *pack = &sPacks[i];

        if (!pack->root[0])
            continue;
        skybox_scan_pack(pack->root, pack->content.pictures);
        screens_scan_pack(pack->root, pack->content.pictures, false);
        if (!chapters)
            screens_scan_pack(pack->root, pack->content.pictures, true);
    }
    file_release_listing();
    return 0;
}

static int SDLCALL scan_chapters(void *unused)
{
    for (int i = 0; i < sCount; i++)
    {
        Pack *pack = &sPacks[i];

        if (pack->root[0])
            screens_scan_pack(pack->root, pack->content.pictures, true);
    }
    file_release_listing();
    return 0;
}

static int SDLCALL scan_title(void *unused)
{
    s32 remainingPixels = 16 * 1024 * 1024 / IMAGE_RGBA32_BYTES;

    for (int i = 0; i < sCount && remainingPixels; i++)
        if (sPacks[i].root[0] && sPacks[i].enabled)
            remainingPixels = screens_prepare_title(sPacks[i].root, remainingPixels);
    file_release_listing();
    return 0;
}

void packs_discover(void)
{
    read_preferences();
    sConfigured = sCount;

    file_make_folder(ROOT);
    file_find_sorted(ROOT, discover, NULL);
    sInstalled = calloc(sCount, sizeof(*sInstalled));
    sTiles = calloc(sCount, sizeof(*sTiles));
    if ((sCount > 0) && ((sInstalled == NULL) || (sTiles == NULL)))
    {
        fprintf(stderr, "Out of memory listing Replacement Packs\n");
        sSaveFailed = true;
        sCount = 0;
    }
    sDiscovered = true;
}

void packs_start_pictures(void)
{
    if (!sDiscovered)
        packs_discover();
    if (sCount > 1 && SDL_GetCPUCount() >= 4)
        sChapterScan = SDL_CreateThread(scan_chapters, "chapters", NULL);
    if (sCount > 1)
        sPictureScan = SDL_CreateThread(scan_pictures, "pictures", sChapterScan);
    if (sPictureScan && (gStartMap < 0) && configUseReplacements && (SDL_GetCPUCount() >= 6))
        sTitleScan = SDL_CreateThread(scan_title, "title", NULL);
    if (!sPictureScan)
        scan_pictures(sChapterScan);
}

void packs_wait_pictures(void)
{
    if (sPictureScan)
        SDL_WaitThread(sPictureScan, NULL);
    if (sChapterScan)
        SDL_WaitThread(sChapterScan, NULL);
    if (sTitleScan)
        SDL_WaitThread(sTitleScan, NULL);
    sPictureScan = sChapterScan = sTitleScan = NULL;
}

void packs_scan_models(void)
{
    for (int i = 0; i < sCount; i++)
    {
        Pack *pack = &sPacks[i];
        PackContent *content = &pack->content;

        if (!pack->root[0])
            continue;
        /* Tile probes read gTileInfo, which the ROM loader has just filled. */
        textures_scan_pack(pack->root, &content->pictures[PACK_TILES]);
        content->first = replacements_count();
        replacements_scan_pack(pack->name, pack->root, pack->enabled);
        content->count = replacements_count() - content->first;
        /* Two models already make a group. Defer the whole casing check in that case. */
        if (pack->enabled)
            casings_scan_pack(pack->root, &pack->casings);
        else
            pack->deferredCasings = (content->count >= 2) || casings_scan_pack(pack->root, NULL);
    }
}

void packs_load(void)
{
    int i, group;
    bool normalize = false;

    for (i = 0; i < sCount; i++)
    {
        Pack *pack = &sPacks[i];
        PackContent *content = &pack->content;
        char key[PACK_KEY_LENGTH];
        bool casings = pack->casings || pack->deferredCasings;

        if (pack->root[0] == '\0')
        {
            fprintf(stderr, ROOT "/%s: missing, keeping preferences\n", pack->name);
            continue;
        }

        for (group = 0; group < PACK_PICTURES; group++)
            if (content->pictures[group].path[0])
            {
                content->pictureCount++;
                if (packs_is_chapter(group))
                    content->chapterCount++;
                if (packs_is_skybox(group))
                    content->skyboxCount++;
            }
        content->hasModels = content->count || casings;
        if (!content->hasModels && !content->pictureCount)
        {
            fprintf(stderr,
                    "%s: No usable replacements. Check earlier errors for this pack. If none appeared, "
                    "check for an extra folder around textures, models, skyboxes or interface.\n",
                    pack->root);
            continue;
        }

        content->mixed = (content->count + casings + content->pictureCount) > 1;
        for (group = 0; group < PACK_PICTURES; group++)
        {
            PackPicture *picture = &content->pictures[group];

            if (!packs_has_picture(content, group))
                continue;
            picture_key(pack, group, key);
            picture->enabled = packs_entry_enabled(key);
            if (!picture->enabled && !content->mixed)
            {
                pack->enabled = false;
                picture->enabled = true;
                set_enabled(key, true);
                normalize = true;
            }
        }
        content->id = sInstalledCount;
        sInstalled[sInstalledCount++] = pack;
        fprintf(stderr, "Replacement Pack %d: %s (%s)\n", content->id + 1, pack->name, pack->enabled ? "on" : "off");
    }
    screens_finish_scan();
    refresh_models();
    sDirtyPictures = 1u << PACK_TILES;
    packs_refresh_images();
    if (normalize)
        save_preferences();
}

/* The master switch leaves the pack list and previews alone. Drop placement
   data and any effects that can outlive the model that started them. */
void packs_apply_usage(void)
{
    pickups_reset();
    if (!configUseReplacements)
    {
        casings_load_map();
        playback_lock();
        samples_stop_all();
        playback_unlock();
    }
}

int packs_count(void)
{
    return sInstalledCount;
}

const char *packs_name(int index)
{
    return sInstalled[index]->name;
}

const PackContent *packs_content(int index)
{
    return &sInstalled[index]->content;
}

bool packs_enabled(int index)
{
    return sInstalled[index]->enabled;
}

/* Only the current map's skybox is cached. All 38 slots share one dirty bit. */
static unsigned picture_bit(int group)
{
    return 1u << (packs_is_skybox(group) ? PACK_SKYBOXES : group);
}

static void invalidate_pictures(const Pack *pack)
{
    int group;

    for (group = 0; group < PACK_PICTURES; group++)
        if (pack->content.pictures[group].enabled)
            sDirtyPictures |= picture_bit(group);
}

bool packs_toggle(int index)
{
    Pack *pack = sInstalled[index];

    pack->enabled = !pack->enabled;
    if (pack->content.count || pack->casings || pack->deferredCasings)
        refresh_models();
    invalidate_pictures(pack);
    return save_preferences();
}

bool packs_toggle_single(int index, int model)
{
    Pack *pack = sInstalled[index];

    /* A singleton has one visible switch. If the saved list has both the pack
       and its only model off, clear both in one write. */
    if (pack->enabled)
        return replacements_toggle(model);
    pack->enabled = true;
    refresh_models();
    if (!replacements_is_on(model))
        return replacements_toggle(model);
    return save_preferences();
}

bool packs_toggle_picture(int index, int group)
{
    Pack *pack = sInstalled[index];
    PackPicture *picture = &pack->content.pictures[group];
    char key[PACK_KEY_LENGTH];

    picture_key(pack, group, key);
    picture->enabled = !picture->enabled;
    sDirtyPictures |= picture_bit(group);
    return packs_set_entry(key, picture->enabled);
}

bool packs_move(int index, int delta)
{
    Pack *pack;

    if ((index < 0) || (index >= sInstalledCount) || (index + delta < 0) || (index + delta >= sInstalledCount))
        return false;
    pack = sInstalled[index];
    sInstalled[index] = sInstalled[index + delta];
    sInstalled[index + delta] = pack;
    if (pack->enabled && (pack->content.count || pack->casings))
        refresh_models();
    if (pack->enabled)
        invalidate_pictures(pack);
    return save_preferences();
}

bool packs_save_failed(void)
{
    return sSaveFailed;
}

/* Cached tiles hold indices into this list. Change it only at a frame boundary. */
bool packs_refresh_images(void)
{
    int i, count = 0;
    unsigned dirty = sDirtyPictures;
    bool changed = false;

    if (!dirty)
        return false;
    sDirtyPictures = 0;
    screens_reset_images(dirty);
    if (dirty & (1u << PACK_SKYBOXES))
        skybox_reset();
    if (!(dirty & (1u << PACK_TILES)))
        return false;
    for (i = 0; i < sInstalledCount; i++)
    {
        Pack *pack = sInstalled[i];

        if (!pack->enabled || !pack->content.pictures[PACK_TILES].enabled)
            continue;
        if ((count >= sTileCount) || (sTiles[count] != pack))
            changed = true;
        sTiles[count++] = pack;
    }
    changed |= count != sTileCount;
    sTileCount = count;
    return changed;
}

int packs_tile_count(void)
{
    return sTileCount;
}

const char *packs_tile_name(int index)
{
    return sTiles[index]->name;
}

const char *packs_tile_root(int index)
{
    return sTiles[index]->root;
}

const char *packs_screen_root(int index, int group)
{
    const Pack *pack = sInstalled[index];
    int parent = packs_picture_parent(group);

    if (parent >= 0 && packs_has_picture(&pack->content, parent) && !pack->content.pictures[parent].enabled)
        return NULL;
    return (pack->enabled && pack->content.pictures[group].enabled) ? pack->root : NULL;
}

bool packs_entry_enabled(const char *key)
{
    return off_index(key) == sOffCount;
}

bool packs_set_entry(const char *key, bool enabled)
{
    return set_enabled(key, enabled) && save_preferences();
}
