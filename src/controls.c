#include <stdio.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "code1/EB300.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "menukit.h"
#include "controls.h"

#define TITLE_ROWS        (MENUKIT_TITLE_ROWS + 1)
#define CONFLICT_LENGTH   96
#define BLINK_TICKS       20
#define BLINK_SHOWN_TICKS 13

typedef enum {
    ASK_NOTHING,
    ASK_SHARED,
    ASK_RESET,
} Ask;

enum { BUTTON_CHANGE, BUTTON_CLEAR, BUTTON_BACK, BUTTON_CANCEL, BUTTON_REPLACE, BUTTON_SHARE, BUTTON_RESET };

static const char *sColumns[BINDING_SLOTS] = { "KEY 1", "KEY 2", "PAD" };
static const MenuButton sButtons[] = {
    { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "CHANGE", BUTTON_CHANGE },
    { { ACT_MENU_CLEAR, MENUKIT_NO_ACTION }, "CLEAR", BUTTON_CLEAR },
    { { ACT_MENU_ALT_SELECT, MENUKIT_NO_ACTION }, "RESET ALL", BUTTON_RESET },
    { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "BACK", BUTTON_BACK },
};

static const MenuButton sCancel = { { MENUKIT_NO_ACTION, MENUKIT_NO_ACTION }, "ESC CANCEL", BUTTON_CANCEL };
static const MenuButton sSharedButtons[] = {
    { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "REPLACE", BUTTON_REPLACE },
    { { ACT_MENU_ALT_SELECT, MENUKIT_NO_ACTION }, "USE FOR BOTH", BUTTON_SHARE },
    { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "CANCEL", BUTTON_CANCEL },
};
static const MenuButton sResetButtons[] = {
    { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "RESET", BUTTON_RESET },
    { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "CANCEL", BUTTON_CANCEL },
};

static s32 sRow, sCell;
static s32 sActions[ACT_COUNT];
static s32 sActionCount;
static bool sListening;
static Ask sAsk;
static bool sCanReplace;
static InputCode sAskedCode;
static char sConflict[CONFLICT_LENGTH];

static void draw_footer(void)
{
    if (sListening)
    {
        InputCode preview = input_capture_preview();

        if (preview)
            menukit_add_line((preview & INPUT_HOLD) ? "RELEASE TO ASSIGN AS HOLD"
                                                    : "RELEASE TO ASSIGN OR KEEP HOLDING");
        else
            menukit_add_line((sCell == BINDING_PAD_SLOT) ? "PRESS ANY BUTTON" : "PRESS ANY KEY");
        menukit_add_buttons(&sCancel, 1);
    }
    else if (sAsk == ASK_SHARED)
    {
        s32 first = sCanReplace ? 0 : 1;

        menukit_add_line((gMenuTicks % BLINK_TICKS >= BLINK_SHOWN_TICKS) ? "" : sConflict);
        menukit_add_buttons(sSharedButtons + first, ARRAY_COUNT(sSharedButtons) - first);
    }
    else if (sAsk == ASK_RESET)
    {
        menukit_add_line("RESET ALL BINDINGS TO DEFAULTS?");
        menukit_add_buttons(sResetButtons, ARRAY_COUNT(sResetButtons));
    }
    else
    {
        menukit_add_line("");
        menukit_add_buttons(sButtons, ARRAY_COUNT(sButtons));
    }
}

static void capture_binding(const MenuPointer *pointer)
{
    InputCode code = input_capture_binding(sCell);
    bool cancel = pointer->pressed && (pointer->button == BUTTON_CANCEL);
    s32 other;

    if (cancel)
        input_capture_end();
    else if (code == 0)
        return;

    sListening = false;
    input_suppress_held();
    if (cancel || (code == KEY_ESC))
        return;

    other = input_bind(sActions[sRow], sCell, code);
    if (other >= 0)
    {
        sAsk = ASK_SHARED;
        sCanReplace = input_action_editable(other);
        sAskedCode = code;
        snprintf(sConflict, sizeof(sConflict), "%s USED BY %s", input_code_label(code), gInputActionLabel[other]);
        return;
    }
    playSfx(SOUND_MENU_ACCEPT);
}

static void answer(bool yes, bool share)
{
    if (yes && (sAsk == ASK_SHARED) && share)
        configBinding[sActions[sRow]][sCell] = sAskedCode;
    else if (yes && (sAsk == ASK_SHARED))
        input_bind_alone(sActions[sRow], sCell, sAskedCode);
    if (yes && (sAsk == ASK_RESET))
        memcpy(configBinding, gInputDefaultBinding, sizeof(configBinding));

    playSfx(yes ? SOUND_MENU_ACCEPT : SOUND_MENU_REFUSE);
    sAsk = ASK_NOTHING;
}

static void select_cell(s32 row, s32 cell)
{
    if ((row == sRow) && (cell == sCell))
        return;

    sRow = row;
    sCell = cell;
    sAsk = ASK_NOTHING;
    playSfx(SOUND_MENU_MOVE);
}

static void activate(void)
{
    playSfx(SOUND_MENU_ACCEPT);
    sListening = true;
    input_capture_begin();
}

void controls_open(const Menu *menu)
{
    s32 action;

    sCell = input_using_pad() ? BINDING_PAD_SLOT : BINDING_KEY_SLOT;
    /* Hide unavailable actions without changing the action numbers stored in demos. */
    sActionCount = 0;
    for (action = 0; action < ACT_REBINDABLE_END; action++)
    {
        if (action == ACT_FIRST_MENU)
            sActions[sActionCount++] = ACT_TOGGLE_HUD;
        if (input_action_editable(action))
            sActions[sActionCount++] = action;
    }
}

void controls_close(void)
{
    if (sListening)
        input_capture_end();
    sListening = false;
    sAsk = ASK_NOTHING;
}

bool controls_is_menu(const Menu *menu)
{
    return menu == &gMenuControllerConfig;
}

void controls_draw(const char *title, f32 flip, u8 glow)
{
    const char *cells[BINDING_SLOTS];
    s32 row, slot;

    menukit_begin(sRow + TITLE_ROWS, flip, glow);
    menukit_use_compact_text();
    menukit_add_header(BINDINGS_TITLE);
    menukit_add_keys(NULL, sColumns, -1, false);
    menukit_list_begin();
    for (row = 0; row < sActionCount; row++)
    {
        s32 action = sActions[row];
        bool chosen = (row == sRow);

        for (slot = 0; slot < BINDING_SLOTS; slot++)
        {
            bool waiting = chosen && sListening && (slot == sCell);
            InputCode code = waiting ? input_capture_preview() : configBinding[action][slot];

            cells[slot] = (waiting && !code) ? "PRESS" : input_code_label(code);
        }
        menukit_add_keys(gInputActionLabel[action], cells, chosen ? sCell : -1, chosen && sListening);
    }
    menukit_list_end();
    draw_footer();
    menukit_end();
}

bool controls_handle_input(MenuPresses pressed)
{
    MenuInput input = menukit_read_input(pressed);
    const MenuPointer *pointer = input.pointer;
    bool reset = input_action_pressed(ACT_MENU_ALT_SELECT);
    bool agreed, share;
    s32 hovered, step;

    if (sListening || (sAsk != ASK_NOTHING))
        menukit_focus_cursor();
    if (sListening)
    {
        capture_binding(pointer);
        return false;
    }

    if (sAsk != ASK_NOTHING)
    {
        share = (sAsk == ASK_SHARED) && (reset || (input.clicked == BUTTON_SHARE));
        if (sAsk == ASK_RESET)
            agreed = input.confirmed || (input.clicked == BUTTON_RESET);
        else
            agreed = share || (sCanReplace && (input.confirmed || (input.clicked == BUTTON_REPLACE)));
        if (agreed || input.declined || (input.clicked == BUTTON_CANCEL))
            answer(agreed, share);
        return false;
    }

    if (input.declined || (input.clicked == BUTTON_BACK))
        return true;

    if (reset || (input.clicked == BUTTON_RESET))
    {
        playSfx(SOUND_MENU_ACCEPT);
        sAsk = ASK_RESET;
        return false;
    }

    hovered = pointer->row - TITLE_ROWS;
    if ((hovered >= 0) && (hovered < sActionCount))
    {
        select_cell(hovered, (pointer->cell >= 0) ? pointer->cell : sCell);
        if (pointer->pressed)
            activate();
        return false;
    }

    if ((pressed || input.cleared) && input_using_pad())
        sCell = BINDING_PAD_SLOT;
    if ((step = menukit_vertical_step(pressed)) != 0)
        select_cell(menukit_wrap(sRow, sActionCount, step), sCell);
    else if (((step = menukit_horizontal_step(pressed)) != 0) && !input_using_pad())
        select_cell(sRow, menukit_wrap(sCell, BINDING_SLOTS, step));
    else if (input.confirmed || (input.clicked == BUTTON_CHANGE))
        activate();
    else if (input.cleared || (input.clicked == BUTTON_CLEAR))
    {
        configBinding[sActions[sRow]][sCell] = 0;
        playSfx(SOUND_MENU_REFUSE);
    }
    return false;
}
