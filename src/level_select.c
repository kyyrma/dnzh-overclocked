#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code1/code1.h"

#include "campaign.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "hud.h"
#include "input.h"
#include "menu_game.h"
#include "menukit.h"
#include "mouse.h"
#include "level_select.h"

#define THUMBNAIL_HOVER_ALPHA 190

enum { HINT_LEVEL, HINT_START, HINT_ALTERNATE, HINT_BACK };

static MenuButton sHints[] = {
    { { ACT_MENU_LEFT, ACT_MENU_RIGHT }, "LEVEL", HINT_LEVEL },
    { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "START", HINT_START, .reserve = "PISTOL START" },
    { { ACT_MENU_ALT_SELECT, MENUKIT_NO_ACTION }, "CHANGE", HINT_ALTERNATE },
    { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "BACK", HINT_BACK },
};
static bool sOpen, sPointerShown;
static u16 sInjectedButtons;
static f32 sAcross = -1.0f, sDown = -1.0f;
static s32 sHovered = -1;

/* Mouse and wheel presses have no matching pad release. */
static void press(u16 button)
{
    menu_game_give_buttons(gMenuPadCount, button);
    sInjectedButtons |= button;
}

void level_select_release_buttons(void)
{
    if (!sInjectedButtons)
        return;
    menu_game_take_buttons(gMenuPadCount, sInjectedButtons);
    sInjectedButtons = 0;
}

static s32 thumbnail_at(MenuObject **thumbnails, s32 count, f32 x, f32 y)
{
    const ScreenImage *picture;
    f32 top;
    s32 i;

    for (i = 0; i < count; i++)
    {
        if (!(MENU_OBJECT_IMAGE_FLAGS(thumbnails[i]) & MENU_OBJECT_IMAGE_SHOWN))
            continue;
        picture = (const ScreenImage *)MENU_OBJECT_IMAGE(thumbnails[i]);
        top = MENU_OBJECT_Y(thumbnails[i]) - SPRITE_TOP_INSET;
        if ((x >= MENU_OBJECT_X(thumbnails[i])) && (x < MENU_OBJECT_X(thumbnails[i]) + picture->width) &&
            (y >= top) && (y < top + picture->height))
            return i;
    }
    return -1;
}

static void highlight_thumbnail(MenuObject **thumbnails, s32 count, s32 chosen, s32 hovered)
{
    if ((sHovered != hovered) && (sHovered >= 0) && (sHovered < count) && (sHovered != chosen) &&
        (MENU_OBJECT_IMAGE_ALPHA(thumbnails[sHovered]) == THUMBNAIL_HOVER_ALPHA))
        MENU_OBJECT_IMAGE_ALPHA(thumbnails[sHovered]) = THUMBNAIL_DIM_ALPHA;
    sHovered = hovered;
    if ((hovered >= 0) && (hovered != chosen))
        MENU_OBJECT_IMAGE_ALPHA(thumbnails[hovered]) = THUMBNAIL_HOVER_ALPHA;
}

static void click(s32 chosen, s32 hovered, s32 button)
{
    switch (button)
    {
    case HINT_LEVEL:
        press(R_JPAD);
        return;
    case HINT_START:
        press(A_BUTTON);
        return;
    case HINT_ALTERNATE:
        gCarryGear = !gCarryGear;
        return;
    case HINT_BACK:
        press(B_BUTTON);
        return;
    default:
        break;
    }
    if (hovered == chosen)
        press(A_BUTTON);
    else if (hovered >= 0)
        press((hovered < chosen) ? L_JPAD : R_JPAD);
}

void level_select_tick(MenuObject **thumbnails, s32 count, s32 chosen, bool offersGear)
{
    const MenuPointer *pointer = menukit_read_pointer();
    bool alternate = input_action_pressed(ACT_MENU_ALT_SELECT);
    bool wheelUp = input_action_pressed(ACT_MENU_SCROLL_UP);
    bool wheelDown = input_action_pressed(ACT_MENU_SCROLL_DOWN);
    s32 hovered = -1;
    f32 across, down;

    if (!sOpen && (gGameState == GAME_STATE_CAROUSEL))
        gCarryGear = true;
    sOpen = true;
    sHints[HINT_ALTERNATE].id = offersGear ? HINT_ALTERNATE : MENUKIT_NO_BUTTON;

    if (menu_game_read_buttons(gMenuPadCount) != 0)
        sPointerShown = false;
    if (mouse_position(&across, &down) && ((across != sAcross) || (down != sDown)))
    {
        sPointerShown = sAcross >= 0.0f;
        sAcross = across;
        sDown = down;
    }
    if (pointer->pressed || pointer->back)
        sPointerShown = true;
    if (sPointerShown)
        hovered = thumbnail_at(thumbnails, count, sAcross * gScreenWidth, sDown * gScreenHeight);
    highlight_thumbnail(thumbnails, count, chosen, hovered);

    if (offersGear && alternate)
        gCarryGear = !gCarryGear;
    else if (wheelUp)
        press(L_JPAD);
    else if (wheelDown)
        press(R_JPAD);
    else if (pointer->back)
        press(B_BUTTON);
    else if (pointer->pressed)
        click(chosen, hovered, pointer->button);
}

void level_select_draw(void)
{
    f32 scaleX = gViewportScaleX;
    f32 scaleY = gViewportScaleY;
    f32 transX = gViewportTransX;
    f32 transY = gViewportTransY;

    sOpen = sOpen && ((gGameState == GAME_STATE_CAROUSEL) || (gGameState == GAME_STATE_MATCH_CAROUSEL));
    if (!sOpen)
        return;

    gViewportScaleX = gViewportTransX = gScreenWidth / 2;
    gViewportScaleY = gViewportTransY = gScreenHeight / 2;
    menukit_set_pointer_visible(sPointerShown);
    menukit_begin(MENUKIT_NO_ROW, 1.0f, 0xFF);
    menukit_list_end();
    sHints[HINT_START].text = "START";
    if (sHints[HINT_ALTERNATE].id != MENUKIT_NO_BUTTON)
        sHints[HINT_START].text = gCarryGear ? "SAVED GEAR" : "PISTOL START";
    menukit_add_buttons(sHints, ARRAY_COUNT(sHints));
    menukit_end();
    gViewportScaleX = scaleX;
    gViewportScaleY = scaleY;
    gViewportTransX = transX;
    gViewportTransY = transY;
}
