#include <stdio.h>
#include <string.h>

#include "common.h"
#include "code0/audio.h"

#include "font.h"
#include "gamedefs.h"
#include "mathutil.h"
#include "menukit.h"
#include "viewerkit.h"

const MenuButton gViewerPage = { { ACT_MENU_HIGHER, ACT_MENU_LOWER }, "PAGE", VIEWER_PAGE };

static char sNumber[12], sHint[32];

void viewerkit_grid_typing(bool enabled)
{
    sNumber[0] = 0;
    if (enabled)
        input_typing_begin();
    else
        input_typing_end();
}

const char *viewerkit_grid_hint(void)
{
    if (input_using_pad())
        return NULL;
    return sNumber[0] ? sHint : "TYPE AN ID";
}

s32 viewerkit_step_grid(MenuInput *input, MenuPresses pressed, s32 shown, const char *const *labels, s32 count)
{
    const MenuPointer *pointer = input->pointer;
    const s32 page = 3 * MENUKIT_TILE_COLUMNS;
    s32 last = count - 1;
    s32 step = menukit_horizontal_step(pressed);
    char text[64];

    input_take_typed(text, sizeof(text));
    if (input->declined)
    {
        input->declined = !sNumber[0];
        input->confirmed = false;
        sNumber[0] = 0;
        return shown;
    }
    if (pointer->pressed && (pointer->tile >= 0))
    {
        input->confirmed = true;
        return pointer->tile;
    }
    if (step || menukit_vertical_step(pressed) || input->pageStep || (input->clicked == VIEWER_PAGE) ||
        input_action_down(ACT_MENU_SCROLL_UP) || input_action_down(ACT_MENU_SCROLL_DOWN))
    {
        sNumber[0] = 0;
        input->confirmed = false;
        if (input->pageStep || (input->clicked == VIEWER_PAGE))
            return CLAMP(shown + ((input->pageStep < 0) ? -page : page), 0, last);
        if (step)
            return menukit_wrap(shown, count, step);
        if ((pressed & MENU_PRESS_UP) && (shown >= MENUKIT_TILE_COLUMNS))
            return shown - MENUKIT_TILE_COLUMNS;
        if ((pressed & MENU_PRESS_DOWN) && ((shown / MENUKIT_TILE_COLUMNS) < (last / MENUKIT_TILE_COLUMNS)))
            return MIN(shown + MENUKIT_TILE_COLUMNS, last);
    }
    else if (text[0])
    {
        size_t length = strlen(sNumber);
        s32 i;

        for (i = 0; text[i]; i++)
        {
            if (text[i] == '\b')
            {
                input->confirmed = false;
                if (!length)
                {
                    input->declined = true;
                    return shown;
                }
                length--;
            }
            else if ((text[i] >= '0') && (text[i] <= '9') && (length < sizeof(sNumber) - 1))
            {
                if ((length == 1) && (sNumber[0] == '0'))
                    length = 0;
                sNumber[length++] = text[i];
            }
        }
        sNumber[length] = 0;
        if (!length)
            return shown;

        /* Both grids have gaps. Only an exact match may open the selected asset. */
        menukit_set_pointer_visible(false);
        for (i = 0; i < count; i++)
            if (!strcmp(sNumber, labels[i]))
                break;
        snprintf(sHint, sizeof(sHint), "ID %s%s", sNumber, i == count ? "  NOT FOUND" : "");
        if (i < count)
            shown = i;
    }
    if (input->confirmed && sNumber[0] && strcmp(sNumber, labels[shown]))
    {
        input->confirmed = false;
        playSfx(SOUND_MENU_REFUSE);
    }
    return shown;
}

void viewerkit_report_export(bool wrote, char *report)
{
    font_to_capitals(report);
    if (wrote)
        playSfx(SOUND_MENU_ACCEPT);
}
