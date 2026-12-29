#include <stdio.h>
#include <stdlib.h>

#include "common.h"
#include "code0/audio.h"
#include "code0/main.h"
#include "static/tileinfo.h"

#include "export.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "image.h"
#include "menukit.h"
#include "placed.h"
#include "viewerkit.h"
#include "tileviewer.h"

#define NAME_LENGTH  12
#define SIZE_LENGTH  64
/* All pictures on the current grid page must survive until the frame is drawn. */
#define CACHE_MAX    48

typedef enum {
    PAGE_GRID,
    PAGE_TEXTURE,
} Page;

enum { BUTTON_CONFIRM, BUTTON_STEP, BUTTON_EXPORT, BUTTON_BACK };

typedef struct {
    s32 tileIndex;
    u32 lastDrawn;
    Picture picture;
} Cached;

static u8 sCursor;
static MenuItem sRows[] = { MENU_TITLE_ITEM("TEXTURE VIEWER") };
Menu gMenuTextureViewer = { ARRAY_COUNT(sRows), sRows, 0, 0, &sCursor };

static const MenuButton sSelect = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "SELECT", BUTTON_CONFIRM };
static const MenuButton sStep = { { ACT_MENU_LEFT, ACT_MENU_RIGHT }, "CHANGE", BUTTON_STEP };
static const MenuButton sExportButton = { { ACT_MENU_EXPORT, MENUKIT_NO_ACTION }, "HOLD TO EXPORT", BUTTON_EXPORT };
static const MenuButton sBack = { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "BACK", BUTTON_BACK };

static s16 sTileIndices[ARRAY_COUNT(gTileInfo)];
static char sLabels[ARRAY_COUNT(gTileInfo)][NAME_LENGTH];
static const char *sNames[ARRAY_COUNT(gTileInfo)];
static s32 sCount, sShown;
static Page sPage;
static Cached sCache[CACHE_MAX];
static u32 sDraws;
static char sSize[SIZE_LENGTH];
static char sLevels[PLACED_LEVELS_LENGTH];
static struct {
    char report[EXPORT_REPORT_LENGTH];
    s32 shown;
    MenuHold hold;
} sExport = { .shown = -1 };

static void list_textures(void)
{
    s32 tileIndex;

    sCount = 0;
    for (tileIndex = 0; tileIndex < ARRAY_COUNT(gTileInfo); tileIndex++)
    {
        if (image_tile_texels(tileIndex) == 0)
            continue;
        snprintf(sLabels[sCount], NAME_LENGTH, "%d", gTileInfo[tileIndex].tile);
        sNames[sCount] = sLabels[sCount];
        sTileIndices[sCount++] = tileIndex;
    }
    sShown = MIN(sShown, MAX(sCount - 1, 0));
}

static const Picture *picture_of(s32 shown)
{
    s32 tileIndex = sTileIndices[shown];
    s32 count = gTileInfo[tileIndex].dimx * gTileInfo[tileIndex].dimy;
    Cached *oldest = &sCache[0];
    u8 *pixels;
    s32 i;

    for (i = 0; i < CACHE_MAX; i++)
    {
        if ((sCache[i].picture.pixels != NULL) && (sCache[i].tileIndex == tileIndex))
        {
            sCache[i].lastDrawn = sDraws;
            return &sCache[i].picture;
        }
        if (sCache[i].lastDrawn < oldest->lastDrawn)
            oldest = &sCache[i];
    }

    pixels = (u8 *)malloc((size_t)count * IMAGE_RGBA32_BYTES);
    if ((pixels == NULL) || !image_read_tile(tileIndex, pixels))
    {
        free(pixels);
        return NULL;
    }
    free((void *)oldest->picture.pixels);
    oldest->tileIndex = tileIndex;
    oldest->lastDrawn = sDraws;
    oldest->picture.pixels = pixels;
    oldest->picture.width = gTileInfo[tileIndex].dimx;
    oldest->picture.height = gTileInfo[tileIndex].dimy;
    image_forget_texture(pixels);
    return &oldest->picture;
}

static bool can_export(void)
{
    return (sPage == PAGE_TEXTURE) && (sCount > 0);
}

static void describe_texture(void)
{
    s32 tileIndex = sTileIndices[sShown];
    const TileInfo *info = &gTileInfo[tileIndex];
    bool partial = image_tile_texels(tileIndex) < (u32)info->dimx * info->dimy;

    placed_describe_levels(info->tile, true, sLevels, sizeof(sLevels));
    snprintf(sSize, sizeof(sSize), "%d X %d%s%s", info->dimx, info->dimy, partial ? " (PARTIAL IN ROM)" : "",
             (info->flags & TILE_SHARES_PALETTE) ? " (REFERENCE ONLY)" : "");
}

static void select_texture(s32 shown)
{
    if (shown == sShown)
        return;
    playSfx(SOUND_MENU_MOVE);
    sShown = shown;
    if (sPage == PAGE_TEXTURE)
        describe_texture();
}

static void turn_page(Page page)
{
    playSfx((page > sPage) ? SOUND_MENU_ACCEPT : SOUND_MENU_REFUSE);
    sPage = page;
    if (page == PAGE_TEXTURE)
        describe_texture();
    viewerkit_grid_typing(page == PAGE_GRID);
    menukit_reset_scroll();
}

void tileviewer_open(const Menu *menu)
{
    sPage = PAGE_GRID;
    viewerkit_grid_typing(true);
    sExport.shown = -1;
    sExport.hold = (MenuHold){ 0 };
    list_textures();
}

bool tileviewer_is_menu(const Menu *menu)
{
    return menu == &gMenuTextureViewer;
}

void tileviewer_draw(const char *title, f32 flip, u8 glow)
{
    MenuButton buttons[MENUKIT_BUTTONS_MAX];
    const char *lines[2] = { sSize, sLevels };
    s32 count = 0;

    sDraws++;
    if ((sPage == PAGE_GRID) && (sCount > 0))
    {
        buttons[count++] = sSelect;
        buttons[count++] = gViewerPage;
    }
    if (can_export())
    {
        buttons[count++] = sStep;
        buttons[count] = sExportButton;
        buttons[count++].filled = menukit_get_held(&sExport.hold);
    }
    buttons[count++] = sBack;

    menukit_begin(MENUKIT_TITLE_ROWS, flip, glow);
    menukit_add_header((sPage == PAGE_TEXTURE) ? sNames[sShown] : title);
    if (sPage == PAGE_TEXTURE)
        menukit_show_picture(picture_of(sShown), lines, ARRAY_COUNT(lines));
    menukit_list_begin();
    if (sPage == PAGE_GRID)
        menukit_add_gallery(picture_of, sNames, sCount, sShown);
    if (sCount == 0)
        menukit_add_item("NOTHING TO SHOW", true);
    menukit_list_end();
    menukit_add_buttons(buttons, count);
    if (sPage == PAGE_GRID)
        menukit_set_status(viewerkit_grid_hint());
    if (can_export() && (sExport.shown == sShown))
        menukit_set_status(sExport.report);
    menukit_end();
}

bool tileviewer_handle_input(MenuPresses pressed)
{
    MenuInput input = menukit_read_input(pressed);
    s32 step;

    input.declined |= input.clicked == BUTTON_BACK;
    input.confirmed |= input.clicked == BUTTON_CONFIRM;
    if (menukit_hold(&sExport.hold, input.pointer, ACT_MENU_EXPORT, BUTTON_EXPORT, can_export()))
    {
        s32 tile = gTileInfo[sTileIndices[sShown]].tile;
        bool wrote = export_item(EXPORT_TEXTURES, tile, sExport.report, sizeof(sExport.report));

        sExport.shown = sShown;
        viewerkit_report_export(wrote, sExport.report);
    }
    if (sPage == PAGE_GRID)
    {
        if (sCount > 0)
            select_texture(viewerkit_step_grid(&input, pressed, sShown, sNames, sCount));
        if (input.declined)
            return true;
        if (input.confirmed && (sCount > 0))
            turn_page(PAGE_TEXTURE);
    }
    else if (input.declined)
        turn_page(PAGE_GRID);
    else if (sCount > 0)
    {
        step = (input.clicked == BUTTON_STEP) ? 1 : menukit_horizontal_step(pressed);
        if (step)
            select_texture(menukit_wrap(sShown, sCount, step));
    }
    return false;
}
