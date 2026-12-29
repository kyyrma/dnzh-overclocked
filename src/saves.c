#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "code1/EB300.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "levels.h"
#include "mathutil.h"
#include "menukit.h"
#include "savegame.h"
#include "saves.h"

#define DETAIL_LINES 5
#define STAMP_LENGTH 12
#define UNLOADABLE   "INCOMPATIBLE"
#define NAME_MARKS   " -.'"

typedef enum {
    ASK_NOTHING,
    ASK_LOAD,
    ASK_OVERWRITE,
    ASK_DELETE,
} Ask;

enum { BUTTON_LOAD, BUTTON_SAVE, BUTTON_DELETE, BUTTON_BACK, BUTTON_CLEAR, BUTTON_CANCEL, BUTTON_YES, BUTTON_NO };

static u8 sCursor;
static MenuItem sLoadRows[] = { MENU_TITLE_ITEM("LOAD GAME") };
static MenuItem sSaveRows[] = { MENU_TITLE_ITEM("SAVE GAME") };
Menu gMenuLoadGame = { ARRAY_COUNT(sLoadRows), sLoadRows, 0, 0, &sCursor };
Menu gMenuSaveGame = { ARRAY_COUNT(sSaveRows), sSaveRows, 0, 0, &sCursor };

static const char *const sQuestions[] = {
    "",
    "LOAD GAME? UNSAVED PROGRESS WILL BE LOST.",
    "OVERWRITE THIS SAVE?",
    "DELETE THIS SAVE?",
};
static const char *const sDifficulties[] = { DIFFICULTY_NAMES };

static const MenuButton sAskButtons[] = {
    { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "YES", BUTTON_YES },
    { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "NO", BUTTON_NO },
};

static bool sSaving, sEditing, sRefused;
static s32 sRow;
static Ask sAsk;
static char sName[SAVEGAME_NAME_LENGTH];
static char sDate[STAMP_LENGTH];
static char sTime[STAMP_LENGTH];

static bool is_listed(const SaveEntry *entry)
{
    return !sSaving || (entry->header.kind == SAVE_MANUAL);
}

static s32 first_entry_row(void)
{
    return sSaving ? 1 : 0;
}

static s32 row_count(void)
{
    s32 count = first_entry_row();
    s32 i;

    for (i = 0; i < savegame_count(); i++)
        count += is_listed(savegame_get_entry(i));
    return count;
}

static const SaveEntry *entry_at(s32 row)
{
    s32 left = row - first_entry_row();
    s32 i;

    for (i = 0; (left >= 0) && (i < savegame_count()); i++)
        if (is_listed(savegame_get_entry(i)) && (left-- == 0))
            return savegame_get_entry(i);
    return NULL;
}

static const char *difficulty_of(s32 difficulty)
{
    return sDifficulties[CLAMP(difficulty, 0, ARRAY_COUNT(sDifficulties) - 1)];
}

static void draw_details(const SaveEntry *entry)
{
    const char *lines[DETAIL_LINES];
    const Picture *picture = NULL;
    bool changed = false;
    s32 count = 0;

    if (entry != NULL)
    {
        time_t stamp = (time_t)entry->header.stamp;
        const struct tm *local = localtime(&stamp);

        picture = savegame_get_picture(entry, &changed);
        lines[count++] = levels_get_name(entry->header.map);
        lines[count++] = difficulty_of(entry->header.difficulty);
        if (local != NULL)
        {
            strftime(sDate, sizeof(sDate), "%Y-%m-%d", local);
            strftime(sTime, sizeof(sTime), "%H:%M", local);
            lines[count++] = sDate;
            lines[count++] = sTime;
        }
        if (!entry->loadable)
            lines[count++] = UNLOADABLE;
    }
    else if (sSaving)
    {
        lines[count++] = levels_get_name(gMapNum);
        lines[count++] = difficulty_of(gConfig.difficulty);
    }

    menukit_show_side(picture, changed, lines, count);
}

static void draw_footer(const SaveEntry *entry)
{
    bool canConfirm = sSaving ? (!sEditing || (sName[0] != 0)) : (entry && entry->loadable);
    MenuButton buttons[] = {
        { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, sSaving ? "SAVE" : "LOAD", sSaving ? BUTTON_SAVE : BUTTON_LOAD },
        { { ACT_MENU_CLEAR, MENUKIT_NO_ACTION },
          sEditing ? "CLEAR" : "DELETE",
          sEditing ? BUTTON_CLEAR : BUTTON_DELETE,
          .reserve = "DELETE" },
        { { ACT_MENU_BACK, MENUKIT_NO_ACTION },
          sEditing ? "CANCEL" : "BACK",
          sEditing ? BUTTON_CANCEL : BUTTON_BACK,
          .reserve = sSaving ? "CANCEL" : NULL },
    };

    if (sAsk != ASK_NOTHING)
    {
        menukit_set_status(sQuestions[sAsk]);
        menukit_add_buttons(sAskButtons, ARRAY_COUNT(sAskButtons));
    }
    else if (!sSaving && (entry == NULL))
        menukit_add_buttons(&buttons[2], 1);
    else
    {
        if (!canConfirm)
            buttons[0].id = MENUKIT_NO_BUTTON;
        if (!sEditing && (entry == NULL))
            buttons[1].id = MENUKIT_NO_BUTTON;
        if (sEditing)
            menukit_set_status("ENTER SAVE NAME");
        else if (sRefused)
            menukit_set_status("THIS SAVE IS " UNLOADABLE);
        menukit_add_buttons(buttons, ARRAY_COUNT(buttons));
    }
}

static void select_row(s32 row)
{
    if (row == sRow)
        return;

    sRefused = false;
    sRow = row;
    playSfx(SOUND_MENU_MOVE);
}

static void save_as(const char *name, const SaveEntry *replaced)
{
    savegame_save(name, replaced);
    playSfx(SOUND_MENU_ACCEPT);
    _menuBack();
}

static void activate(void)
{
    const SaveEntry *entry = entry_at(sRow);

    if (sRow >= row_count())
        return;

    sRefused = (entry != NULL) && !sSaving && !entry->loadable;
    playSfx(sRefused ? SOUND_MENU_REFUSE : SOUND_MENU_ACCEPT);
    if (sRefused)
        return;

    if (entry == NULL)
    {
        savegame_default_name(sName);
        sEditing = true;
        input_capture_begin();
        input_typing_begin();
    }
    else if (sSaving)
        sAsk = ASK_OVERWRITE;
    else if (savegame_is_playing())
        sAsk = ASK_LOAD;
    else
        savegame_load(entry);
}

static void answer(bool yes)
{
    const SaveEntry *entry = entry_at(sRow);
    Ask asked = sAsk;

    sAsk = ASK_NOTHING;
    if (!yes || (entry == NULL))
    {
        playSfx(SOUND_MENU_REFUSE);
        return;
    }

    if (asked == ASK_LOAD)
        savegame_load(entry);
    else if (asked == ASK_OVERWRITE)
    {
        save_as(entry->header.name, entry);
        return;
    }
    else
    {
        savegame_delete(entry);
        sRow = CLAMP_MIN(CLAMP_MAX(sRow, row_count() - 1), 0);
    }
    playSfx(SOUND_MENU_ACCEPT);
}

static void type_name(const char *text)
{
    size_t length = strlen(sName);

    for (; (*text != 0) && (length < SAVEGAME_NAME_LENGTH - 1); text++)
    {
        char letter = (char)toupper((u8)*text);

        if (!isalnum((u8)letter) && (strchr(NAME_MARKS, letter) == NULL))
            continue;
        sName[length] = letter;
        sName[length + 1] = 0;
        if (!menukit_item_fits(sName))
        {
            sName[length] = 0;
            return;
        }
        length++;
    }
}

static void stop_editing(void)
{
    sEditing = false;
    input_typing_end();
}

static void edit(const MenuPointer *pointer)
{
    char typed[SAVEGAME_NAME_LENGTH];
    InputCode code = input_capture_poll();
    bool hasText = input_take_typed(typed, sizeof(typed));
    size_t length = strlen(sName);
    s32 clicked = input_is_bound(ACT_MENU_CLICK, code) ? pointer->button : MENUKIT_NO_BUTTON;

    if ((code == 0) && !hasText)
        return;

    input_suppress_held();
    if (hasText)
        type_name(typed);
    else if ((code == KEY_BACKSPACE) && (length > 0))
        sName[length - 1] = 0;
    else if (input_is_bound(ACT_MENU_CLEAR, code) || (clicked == BUTTON_CLEAR))
        sName[0] = 0;
    else if ((input_is_bound(ACT_MENU_CONFIRM, code) || (clicked == BUTTON_SAVE)) && (length > 0))
    {
        stop_editing();
        save_as(sName, NULL);
        return;
    }
    else if ((input_is_bound(ACT_MENU_BACK, code) && (code != KEY_BACKSPACE)) || (clicked == BUTTON_CANCEL))
    {
        stop_editing();
        playSfx(SOUND_MENU_REFUSE);
        return;
    }
    input_capture_begin();
}

void saves_open(const Menu *menu)
{
    sSaving = (menu == &gMenuSaveGame);
    sEditing = false;
    sRefused = false;
    sAsk = ASK_NOTHING;
    sRow = 0;
    savegame_refresh();
}

void saves_close(void)
{
    if (sEditing)
    {
        input_capture_end();
        stop_editing();
    }
    sAsk = ASK_NOTHING;
}

bool saves_is_menu(const Menu *menu)
{
    return (menu == &gMenuLoadGame) || (menu == &gMenuSaveGame);
}

void saves_draw(const char *title, f32 flip, u8 glow)
{
    const SaveEntry *selected = entry_at(sRow);
    bool hasRows = sSaving || (savegame_count() > 0);
    s32 i;

    menukit_begin(hasRows ? sRow + MENUKIT_TITLE_ROWS : MENUKIT_NO_ROW, flip, glow);
    menukit_add_header(title);
    draw_details(selected);
    menukit_list_begin();
    if (sSaving && sEditing)
        menukit_add_field(sName);
    else if (sSaving)
        menukit_add_item("NEW SAVE", false);
    for (i = 0; i < savegame_count(); i++)
    {
        const SaveEntry *entry = savegame_get_entry(i);

        if (is_listed(entry))
            menukit_add_item(entry->header.name, !entry->loadable);
    }
    if (!hasRows)
        menukit_add_item("NO SAVED GAMES", true);
    menukit_list_end();
    draw_footer(selected);
    menukit_end();
}

bool saves_handle_input(MenuPresses pressed)
{
    MenuInput input = menukit_read_input(pressed);
    s32 hovered = input.pointer->row - MENUKIT_TITLE_ROWS;
    s32 rows = row_count();
    bool confirmed, declined, agreed;
    s32 step;

    if (sEditing || (sAsk != ASK_NOTHING))
        menukit_focus_cursor();
    if (sEditing)
    {
        edit(input.pointer);
        return false;
    }

    if (sAsk != ASK_NOTHING)
    {
        agreed = input.confirmed || (input.clicked == BUTTON_YES);
        if (agreed || input.declined || (input.clicked == BUTTON_NO))
            answer(agreed);
        return false;
    }

    confirmed = input.confirmed || (input.clicked == BUTTON_LOAD) || (input.clicked == BUTTON_SAVE);
    declined = input.declined || (input.clicked == BUTTON_BACK);
    if (declined)
        return true;
    if (rows == 0)
        return false;

    if ((hovered >= 0) && (hovered < rows))
    {
        select_row(hovered);
        if (input.pointer->pressed)
            activate();
    }
    else if ((step = menukit_vertical_step(pressed)) != 0)
        select_row(menukit_wrap(sRow, rows, step));
    else if (confirmed)
        activate();
    else if ((input.cleared || (input.clicked == BUTTON_DELETE)) && (entry_at(sRow) != NULL))
    {
        sRefused = false;
        sAsk = ASK_DELETE;
    }
    return false;
}
