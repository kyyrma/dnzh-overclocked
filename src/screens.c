#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "common.h"
#include "code0/main.h"
#include "code0/pragmas.h"
#include "code0/7FCE0.h"
#include "code0/data/E0640.h"
#include "code0/code0.h"

#include "configfile.h"
#include "devtool.h"
#include "draw2d.h"
#include "fast3d/gfx_api.h"
#include "file.h"
#include "gamenames.h"
#include "image.h"
#include "imagefile.h"
#include "packs.h"
#include "screens.h"
#include "static/mapinfo.h"

#define PATH_LENGTH 64

typedef struct {
    s32 block;
    s32 entry;
    const char *name;
    int group;
    enum { FIT_HEIGHT, CENTRED_SPRITE, WIDESCREEN } layout;
    enum { ON_DEMAND, GROUP_PREVIEW, TITLE_DETAIL } preload;
} Replaceable;

typedef struct {
    const ScreenImage *original;
    Picture picture;
    bool missing;
    bool fresh;
} Replacement;

static const Replaceable sReplaceable[] = {
    { 0, 0, "title_wall", PACK_TITLE, FIT_HEIGHT, GROUP_PREVIEW },
    { 1, 0, "title_wall_hole", PACK_TITLE, FIT_HEIGHT, TITLE_DETAIL },
    { 2, 0, "menu_plate", PACK_MENU, FIT_HEIGHT, GROUP_PREVIEW },
    { 3, 0, "menu_emblem", PACK_MENU, FIT_HEIGHT, TITLE_DETAIL },
    { 4, 0, "menu_duke", PACK_MENU },
    { 5, 0, "logo_zero", PACK_TITLE, CENTRED_SPRITE, TITLE_DETAIL },
    { 5, 1, "logo_hour", PACK_TITLE, CENTRED_SPRITE, TITLE_DETAIL },
    { 10, 0, "chapter_1", PACK_PRESENT_DAY },
    { 10, 0, "chapter_1_night", PACK_POST_APOCALYPSE },
    { 6, 0, "chapter_2", PACK_WESTERN },
    { 8, 0, "chapter_3", PACK_VICTORIAN },
    { 7, 0, "chapter_4", PACK_FINAL },
    { 9, 0, "chapter_5", PACK_DUKEMATCH },
    { 28, 0, "credits", PACK_MENU, WIDESCREEN },
};

enum { LEVEL_GRID, LEVEL_HD, LEVEL_DETAILS };

static const char *const sLevelFolders[LEVEL_DETAILS] = { "interface/levels", "interface/levels/hd" };

static Replacement sReplacements[ARRAY_COUNT(sReplaceable)];
static const char *sProbeRoots[ARRAY_COUNT(sReplaceable)];
static Replacement sLevels[LEVEL_DETAILS][TOTAL_MAP_COUNT];
static ScreenImage sTrainingPicture = { NULL, NULL, 0, 0, 120, 176 };

static void reset_picture(Replacement *replacement)
{
    free((void *)replacement->picture.pixels);
    *replacement = (Replacement){ .original = replacement->original };
}

void screens_reset_images(unsigned dirty)
{
    s32 i, detail;

    for (i = 0; i < ARRAY_COUNT(sReplacements); i++)
        if ((dirty & (1u << sReplaceable[i].group)) ||
            ((dirty & (1u << PACK_CHAPTERS)) && packs_is_chapter(sReplaceable[i].group)))
            reset_picture(&sReplacements[i]);
    if (!(dirty & (1u << PACK_LEVELS)))
        return;
    for (detail = 0; detail < LEVEL_DETAILS; detail++)
        for (i = 0; i < TOTAL_MAP_COUNT; i++)
            reset_picture(&sLevels[detail][i]);
}

static s32 level_of(const void *original)
{
    const ScreenImage *picture = original;
    s32 level;

    if (picture == &sTrainingPicture)
        return MAP_BASE;
    /* All carousel pictures have one height. Skip the search for ordinary glyphs. */
    if (picture->height != gLevelPictures[0].height)
        return -1;
    for (level = 0; level < MAP_THE_END; level++)
        if (picture == &gLevelPictures[level])
            return level;
    for (level = NON_DUKEMATCH_MAP_COUNT; level < TOTAL_MAP_COUNT; level++)
        if (picture == &D_800E064C[level - NON_DUKEMATCH_MAP_COUNT])
            return level;
    return -1;
}

static bool read_picture(const char *root, const char *name, Picture *picture, char *path)
{
    snprintf(path, PACK_PICTURE_PATH, "%s%s.webp", root, name);
    if (image_load_colour(path, picture))
        return true;
    snprintf(path, PACK_PICTURE_PATH, "%s%s.png", root, name);
    return image_load_colour(path, picture);
}

static bool probe_picture(const char *root, const char *name, PackPicture *preview, s32 block, s32 entry, s32 slot)
{
    Picture picture = { 0 };

    if (!read_picture(root, name, &picture, preview->path))
    {
        preview->path[0] = '\0';
        return false;
    }
    /* The first title and menu backgrounds are decoded here for validation.
       Keep at most one candidate each, up to 8 MiB apiece, on a title launch. */
    if (slot >= 0 && !sProbeRoots[slot] && gStartMap < 0 && configUseReplacements &&
        picture.width * picture.height <= 2 * 1024 * 1024)
    {
        sProbeRoots[slot] = root;
        sReplacements[slot].picture = picture;
        sReplacements[slot].fresh = true;
    }
    else
        free((void *)picture.pixels);
    preview->tileIndex = -1;
    preview->block = block;
    preview->entry = entry;
    return true;
}

s32 screens_level_block(s32 map, s32 *entry)
{
    if (map >= NON_DUKEMATCH_MAP_COUNT)
    {
        *entry = map - NON_DUKEMATCH_MAP_COUNT;
        return 15;
    }
    *entry = map;
    return (map == MAP_BASE || map == MAP_THE_END) ? -1 : 14;
}

void screens_scan_pack(const char *root, PackPicture *pictures, bool chapters)
{
    s32 i, detail;
    char name[PATH_LENGTH];

    for (i = 0; i < ARRAY_COUNT(sReplaceable); i++)
    {
        const Replaceable *screen = &sReplaceable[i];
        PackPicture *preview = &pictures[screen->group];

        if ((packs_is_chapter(screen->group) != chapters) || preview->path[0])
            continue;
        snprintf(name, sizeof(name), "interface/%s", screen->name);
        probe_picture(root, name, preview, screen->block, screen->entry, screen->preload == GROUP_PREVIEW ? i : -1);
    }
    if (chapters)
        return;
    for (i = 0; i < TOTAL_MAP_COUNT; i++)
    {
        s32 entry, block = screens_level_block(i, &entry);

        if (i == MAP_THE_END)
            continue;
        for (detail = LEVEL_HD; detail >= LEVEL_GRID; detail--)
        {
            snprintf(name, sizeof(name), "%s/%d", sLevelFolders[detail], i);
            if (probe_picture(root, name, &pictures[PACK_LEVELS], block, entry, -1))
            {
                pictures[PACK_LEVELS].map = i;
                return;
            }
        }
    }
}

/* Only the title worker writes these slots before registration. Leave the
   normal lookup in charge of misses, large images and lower-priority art. */
s32 screens_prepare_title(const char *root, s32 remainingPixels)
{
    for (s32 i = 0; i < ARRAY_COUNT(sReplaceable) && remainingPixels; i++)
    {
        const Replaceable *screen = &sReplaceable[i];
        Picture picture = { 0 };
        char path[PACK_PICTURE_PATH];
        size_t bytes;
        bool missing;
        u8 *data;

        if (screen->preload != TITLE_DETAIL || sProbeRoots[i])
            continue;
        /* Prefer WebP even if the file exceeds the preload budget. Let
           read_picture handle format fallback if this probe fails. */
        snprintf(path, sizeof(path), "%sinterface/%s.webp", root, screen->name);
        if (!file_is_asset(path))
        {
            snprintf(path, sizeof(path), "%sinterface/%s.png", root, screen->name);
            if (!file_is_asset(path))
                continue;
        }
        data = file_read_limited(path, &bytes, &missing, 2 * 1024 * 1024);
        if (!data)
            continue;
        if (bytes)
            picture.pixels = imagefile_decode_limited(data, bytes, remainingPixels, &picture.width, &picture.height);
        free(data);
        if (!picture.pixels)
            continue;
        if (!gfx_picture_fits(picture.width, picture.height))
        {
            free((void *)picture.pixels);
            continue;
        }
        remainingPixels -= picture.width * picture.height;
        sProbeRoots[i] = root;
        sReplacements[i].picture = picture;
        sReplacements[i].fresh = true;
    }
    return remainingPixels;
}

/* Pack roots have stable addresses. A higher-priority pack may replace only part of a group. */
void screens_finish_scan(void)
{
    for (s32 i = 0; i < ARRAY_COUNT(sReplaceable); i++)
    {
        const char *root = NULL;

        if (!sProbeRoots[i])
            continue;
        for (s32 pack = 0; pack < packs_count() && !root; pack++)
            root = packs_screen_root(pack, sReplaceable[i].group);
        if (root != sProbeRoots[i])
            reset_picture(&sReplacements[i]);
        sProbeRoots[i] = NULL;
    }
}

static bool load_picture(int group, const char *relative, Picture *picture)
{
    char path[PACK_PICTURE_PATH];
    s32 pack;

    for (pack = 0; pack < packs_count(); pack++)
    {
        const char *root = packs_screen_root(pack, group);

        if (root && read_picture(root, relative, picture, path))
            return true;
    }
    return false;
}

static Replacement *load_level(s32 detail, s32 level)
{
    Replacement *replacement = &sLevels[detail][level];
    char path[PATH_LENGTH];

    if ((replacement->picture.pixels == NULL) && !replacement->missing)
    {
        snprintf(path, sizeof(path), "%s/%d", sLevelFolders[detail], level);
        replacement->missing = !load_picture(PACK_LEVELS, path, &replacement->picture);
        replacement->fresh = true;
    }
    return replacement->missing ? NULL : replacement;
}

static bool load_replacement(Replacement *replacement)
{
    char path[PATH_LENGTH];

    if ((replacement->picture.pixels == NULL) && !replacement->missing)
    {
        const Replaceable *screen = &sReplaceable[replacement - sReplacements];

        snprintf(path, sizeof(path), "interface/%s", screen->name);
        replacement->missing = !load_picture(screen->group, path, &replacement->picture);
        replacement->fresh = true;
    }
    return !replacement->missing;
}

static void draw_replacement(Replacement *replacement, f32 left, f32 top, f32 width, f32 height)
{
    if (replacement->fresh)
        image_forget_texture(replacement->picture.pixels);
    replacement->fresh = false;
    image_draw_colour(&replacement->picture, left, top, left + width, top + height);
    gDPSetTextureLUT(gpDisplayList++, G_TT_RGBA16);
}

static bool draw_level(const ScreenImage *original, s32 level, f32 x, f32 y)
{
    Replacement *replacement = NULL;

    if (configUseReplacements)
    {
        if (configModernHud)
            replacement = load_level(LEVEL_HD, level);
        if (replacement == NULL)
            replacement = load_level(LEVEL_GRID, level);
    }
    if ((replacement == NULL) && (level == MAP_BASE))
    {
        static Replacement base;

        if ((base.picture.pixels == NULL) && !base.missing)
        {
            base.missing = !image_load_colour("data/menu/base.webp", &base.picture);
            base.fresh = true;
        }
        if (!base.missing)
            replacement = &base;
    }
    if (replacement == NULL)
        return original == &sTrainingPicture;
    if (replacement == &sLevels[LEVEL_HD][level])
        gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
    draw_replacement(replacement, x, y - SPRITE_TOP_INSET, original->width, original->height);
    gDPSetTextureFilter(gpDisplayList++, G_TF_POINT);
    return true;
}

static bool shows_on_this_level(const Replaceable *replaceable)
{
    /* Both periods share one ROM picture. An empty slot must reveal that original. */
    bool postApocalypse = (gMapNum >= MAP_NUCLEAR_WINTER) && (gMapNum < MAP_DRY_TOWN);

    if (replaceable->group == PACK_PRESENT_DAY)
        return !postApocalypse;
    if (replaceable->group == PACK_POST_APOCALYPSE)
        return postApocalypse;
    return true;
}

static Replacement *find_replacement(const void *original)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sReplaceable); i++)
    {
        if ((sReplacements[i].original == original) && shows_on_this_level(&sReplaceable[i]) &&
            load_replacement(&sReplacements[i]))
            return &sReplacements[i];
    }
    return NULL;
}

void screens_note_loaded(const void *original, s32 block, s32 entry)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sReplaceable); i++)
    {
        if ((sReplaceable[i].block == block) && (sReplaceable[i].entry == entry))
            sReplacements[i].original = (const ScreenImage *)original;
        else if (sReplacements[i].original == original)
            sReplacements[i].original = NULL;
    }
}

bool screens_draw(const void *original, f32 x, f32 y)
{
    Replacement *replacement;
    f32 width, height, grow, aspect;
    Anchor before;
    s32 level;

    if (!configUseReplacements && (original != &sTrainingPicture))
        return false;
    level = level_of(original);
    if (level >= 0)
        return draw_level(original, level, x, y);
    replacement = find_replacement(original);
    if (replacement == NULL)
        return false;

    switch (sReplaceable[replacement - sReplacements].layout)
    {
    case CENTRED_SPRITE:
        before = draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
        draw_replacement(replacement, x, y - SPRITE_TOP_INSET, replacement->original->width,
                         replacement->original->height);
        draw2d_restore(before);
        return true;
    case WIDESCREEN:
        /* The credits pack stores a 16:9 composition in the ROM's non-square pixel grid. */
        aspect = 16.0f / 9.0f;
        break;
    default:
        aspect = (f32)replacement->picture.width / replacement->picture.height;
        break;
    }

    grow = 1.0f + (2.0f * MAX(fabsf(x) / gScreenWidth, fabsf(y) / gScreenHeight));
    height = gScreenHeight * grow;
    width = gScreenWidth * grow * aspect / gfx_current_dimensions.aspect_ratio;
    draw_replacement(replacement, ((gScreenWidth - width) / 2) + x, ((gScreenHeight - height) / 2) + y, width, height);
    return true;
}

f32 screens_get_picture_top(const void *original, f32 y)
{
    const ScreenImage *picture = original;

    if ((y == 0) && (picture->height > gScreenHeight))
        return ((gScreenHeight - picture->height) / 2) + SPRITE_TOP_INSET;
    return y;
}

const void *screens_get_level_picture(s32 level)
{
    if (level >= NON_DUKEMATCH_MAP_COUNT)
        return &D_800E064C[level - NON_DUKEMATCH_MAP_COUNT];
    return (level == MAP_BASE) ? (const void *)&sTrainingPicture : (const void *)&gLevelPictures[level];
}
