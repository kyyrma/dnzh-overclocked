#include <math.h>

#include "common.h"
#include "code0/code0.h"
#include "code0/A06F0.h"
#include "code0/audio.h"
#include "code0/cache1d.h"
#include "code0/main.h"
#include "code1/code1.h"
#include "code1/EB300.h"

#include "bots.h"
#include "configfile.h"
#include "controls.h"
#include "demo.h"
#include "devtool.h"
#include "difficulty.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "image.h"
#include "input.h"
#include "mathutil.h"
#include "debugmenu.h"
#include "menukit.h"
#include "options.h"
#include "packmenu.h"
#include "player_state.h"
#include "port.h"
#include "savegame.h"
#include "saves.h"
#include "snapshot.h"
#include "soundplayer.h"
#include "tileviewer.h"
#include "viewer.h"
#include "menu_game.h"

#define DIFFICULTY_VOICE_EASY   915
#define DIFFICULTY_VOICE_NORMAL 951
#define DIFFICULTY_VOICE_HARD   943
#define DIFFICULTY_VOICE_DAMN   910
#define DIFFICULTY_FIRST_ROW    1
#define GLOW_SPEED_SHIFT        13
#define GLOW_AMPLITUDE          3
#define GLOW_SCALE_SHIFT        11
#define GLOW_BASE               49

/* align 1 centres the label on x, and x -1 is the middle of the screen */
#define MENU_ROW(label, proc, submenu) { 1, -1, 0, 0, label, proc, submenu }
#define MENU_HEADING_ROW(label)        { 1, -1, MENU_HEADING, 0, label }

typedef struct {
    bool (*isMenu)(const Menu *menu);
    void (*open)(const Menu *menu);
    void (*draw)(const char *title, f32 flip, u8 glow);
    bool (*handleInput)(MenuPresses pressed);
} MenuScreen;

enum { FOOTER_MOVE, FOOTER_CHANGE, FOOTER_SELECT, FOOTER_DEFAULT, FOOTER_BACK, FOOTER_RESUME };

#if SNAPSHOT_SUPPORTED
static void continue_after_death(void)
{
    if (!savegame_continue())
        continueGame();
}
#endif

static void open_multiplayer(void);
static void open_single_player(void);

static const MenuScreen sScreens[] = {
    { controls_is_menu, controls_open, controls_draw, controls_handle_input },
    { saves_is_menu, saves_open, saves_draw, saves_handle_input },
    { packmenu_is_menu, packmenu_open, packmenu_draw, packmenu_handle_input },
    { viewer_is_menu, viewer_open, viewer_draw, viewer_handle_input },
    { tileviewer_is_menu, tileviewer_open, tileviewer_draw, tileviewer_handle_input },
    { soundplayer_is_menu, soundplayer_open, soundplayer_draw, soundplayer_handle_input },
};

static const MenuButton sFooterMove = { { ACT_MENU_UP, ACT_MENU_DOWN }, "MOVE", FOOTER_MOVE };
static const MenuButton sFooterAdjust = { { ACT_MENU_LEFT, ACT_MENU_RIGHT }, "ADJUST", FOOTER_CHANGE };
static const MenuButton sFooterChange = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "CHANGE", FOOTER_CHANGE };
static const MenuButton sFooterSelect = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "SELECT", FOOTER_SELECT };
static const MenuButton sFooterBack = { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "BACK", FOOTER_BACK };
static const MenuButton sFooterResume = { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "RESUME", FOOTER_RESUME };
static const MenuButton sFooterDefault = { { ACT_MENU_CLEAR, MENUKIT_NO_ACTION }, "DEFAULT", FOOTER_DEFAULT };

static MenuItem sOptionsRows[] = {
    MENU_HEADING_ROW("OPTIONS"),
    MENU_ROW("GRAPHICS", _menuEnter, &gMenuGraphics),
    MENU_ROW("AUDIO", _menuEnter, &gMenuAudio),
    MENU_ROW("GAMEPLAY", _menuEnter, &gMenuGameplay),
    MENU_ROW("INTERFACE", _menuEnter, &gMenuInterface),
    MENU_ROW("CONTROLS", _menuEnter, &gMenuControls),
};

static Menu sMainOptions = { ARRAY_COUNT(sOptionsRows), sOptionsRows, 12, 32, &gConfig.menuIndex.options_2P };
Menu gMenuPauseOptions = { ARRAY_COUNT(sOptionsRows), sOptionsRows, 16, 25, &gConfig.menuIndex.options_1P };

static u8 sExtrasCursor = 1;
static MenuItem sExtrasRows[] = {
    MENU_HEADING_ROW("EXTRAS"),
    MENU_ROW("MODEL VIEWER", _menuEnter, &gMenuModelViewer),
    MENU_ROW("TEXTURE VIEWER", _menuEnter, &gMenuTextureViewer),
    MENU_ROW("SOUND PLAYER", _menuEnter, &gMenuSoundPlayer),
    MENU_ROW("CHEATS", _menuEnter, &gMenuCheats),
};
static Menu sExtras = { ARRAY_COUNT(sExtrasRows), sExtrasRows, 0, 0, &sExtrasCursor };

static MenuItem sRestartRows[] = {
    MENU_HEADING_ROW("RESTART LEVEL?"),
    MENU_ROW("NO", _menuBack, NULL),
    MENU_ROW("YES", replaySavedGame, NULL),
};

static Menu sRestart = { ARRAY_COUNT(sRestartRows), sRestartRows, 0, 0, &MENU_INDEX_RESTART(&gConfig) };

static MenuItem sPauseSoloRows[] = {
    MENU_ROW("CONTINUE", _menuBack, NULL),
#if SNAPSHOT_SUPPORTED
    MENU_ROW("SAVE GAME", _menuEnter, &gMenuSaveGame),
    MENU_ROW("LOAD GAME", _menuEnter, &gMenuLoadGame),
#endif
    MENU_ROW("OPTIONS", _menuEnter, &gMenuPauseOptions),
    MENU_ROW("RESTART LEVEL", _menuEnter, &sRestart),
    MENU_ROW("QUIT TO MENU", _menuEnter, &gMenuQuitGame),
};

static MenuItem sPauseCoopRows[] = {
    MENU_ROW("CONTINUE", _menuBack, NULL),
    MENU_ROW("OPTIONS", _menuEnter, &gMenuPauseOptions),
    MENU_ROW("PLAYER OPTIONS", _menuEnter, &gMenuPlayerOptions),
    MENU_ROW("RESTART LEVEL", _menuEnter, &sRestart),
    MENU_ROW("QUIT TO MENU", _menuEnter, &gMenuQuitGame),
};

static MenuItem sDeathSoloRows[] = {
#if SNAPSHOT_SUPPORTED
    MENU_ROW("CONTINUE", continue_after_death, NULL),
    MENU_ROW("LOAD GAME", _menuEnter, &gMenuLoadGame),
#endif
    MENU_ROW("RESTART LEVEL", continueGame, NULL),
    MENU_ROW("QUIT GAME", quitGame, NULL),
};

static MenuItem sDeathCoopRows[] = {
    MENU_ROW("RESTART LEVEL", continueGame, NULL),
    MENU_ROW("QUIT GAME", quitGame, NULL),
};

static MenuItem sTallyRows[] = {
    MENU_ROW("CONTINUE", continueWithoutSaving, NULL),
};

static MenuItem sMainRows[] = {
    MENU_HEADING_ROW(_mainMenuGameName),
    MENU_ROW("SINGLE PLAYER", open_single_player, &gMenuDifficulty),
    MENU_ROW("MULTIPLAYER", open_multiplayer, &gMenuMultiplayer),
#if SNAPSHOT_SUPPORTED
    MENU_ROW("LOAD GAME", _menuEnter, &gMenuLoadGame),
#endif
    MENU_ROW("OPTIONS", _menuEnter, &sMainOptions),
    MENU_ROW("EXTRAS", _menuEnter, &sExtras),
    MENU_ROW("QUIT", port_quit, NULL),
};

Menu gMenuMain = { ARRAY_COUNT(sMainRows), sMainRows, 0, 0, &gConfig.menuIndex.main };

Menu gMenuPauseSolo = { ARRAY_COUNT(sPauseSoloRows), sPauseSoloRows, 0, 0, &MENU_INDEX_PAUSE(&gConfig) };

Menu gMenuPauseCoop = { ARRAY_COUNT(sPauseCoopRows), sPauseCoopRows, 0, 0, &MENU_INDEX_PAUSE(&gConfig) };

Menu gMenuDeathSolo = { ARRAY_COUNT(sDeathSoloRows), sDeathSoloRows, 0, 0, &MENU_INDEX_DEATH(&gConfig) };

Menu gMenuDeathCoop = { ARRAY_COUNT(sDeathCoopRows), sDeathCoopRows, 0, 0, &MENU_INDEX_DEATH(&gConfig) };

Menu gMenuTally = { ARRAY_COUNT(sTallyRows), sTallyRows, 0, 0, &MENU_INDEX_TALLY(&gConfig) };

static const struct {
    u16 button;
    MenuPresses press;
} sGameButtons[] = {
    { U_JPAD, MENU_PRESS_UP },          { D_JPAD, MENU_PRESS_DOWN },      { L_JPAD, MENU_PRESS_LEFT },
    { R_JPAD, MENU_PRESS_RIGHT },       { A_BUTTON, MENU_PRESS_CONFIRM }, { B_BUTTON, MENU_PRESS_BACK },
    { START_BUTTON, MENU_PRESS_PAUSE },
};

static Menu *sShownMenu;
static s32 sFooterRow;

static void open_multiplayer(void)
{
    options_reset_match();
    _menuEnter();
}

static void open_single_player(void)
{
    options_start_solo_campaign();
    gConfig.menuIndex.select_difficulty = DIFFICULTY_NORMAL + DIFFICULTY_FIRST_ROW;
    _menuEnter();
}

static void open_level_select(void)
{
    gReplayingLevel = 0;
    emptyCache();
    openLevelSelect();
}

static const MenuScreen *screen_of(const Menu *menu)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sScreens); i++)
        if (sScreens[i].isMenu(menu))
            return &sScreens[i];
    return NULL;
}

static u8 cursor_glow(void)
{
    return (u8)(((sins(gMenuTicks << GLOW_SPEED_SHIFT) * GLOW_AMPLITUDE) >> GLOW_SCALE_SHIFT) - GLOW_BASE);
}

static const Picture *crosshair_picture(s16 tile, f32 lines)
{
    const Picture *modern = image_get_crosshair(tile, lines);

    return (modern != NULL) ? modern : image_get_tile(tile);
}

static bool can_resume(void)
{
    return (gInPauseMenu != 0) && ((gCurrentMenu == &gMenuPauseSolo) || (gCurrentMenu == &gMenuPauseCoop) ||
                                  (gCurrentMenu == &gMenuPauseMultiplayer));
}

static bool is_single_action(const Menu *menu)
{
    const MenuItem *item = MENU_ROWS(menu);

    return (MENU_COUNT(menu) == 1) && (MENU_ITEM_FLAGS(item) == 0) && (MENU_ITEM_CHOICES(item) == NULL);
}

static bool is_slider(const MenuItem *item)
{
    return (MENU_ITEM_CHOICES(item) == &gSliderChoices) || ((MENU_ITEM_BEHAVIOUR(item) & MENU_SLIDES) != 0);
}

static bool can_cycle(const MenuItem *item)
{
    return (MENU_ITEM_CHOICES(item) != NULL) && !is_slider(item);
}

static void add_footer(bool settings, bool hasDefaults)
{
    MenuButton buttons[MENUKIT_BUTTONS_MAX];
    MenuItem *item = &MENU_ROWS(gCurrentMenu)[gMenuRow];
    s32 count = 0;
    u16 fallback;

    if (is_single_action(gCurrentMenu))
    {
        buttons[count] = sFooterSelect;
        buttons[count++].text = (const char *)MENU_ITEM_LABEL(item);
    }
    else
    {
        bool choice = MENU_ITEM_CHOICES(item) != NULL;
        bool cycle = can_cycle(item);

        buttons[count++] = sFooterMove;
        buttons[count] = cycle ? sFooterChange : (choice ? sFooterAdjust : sFooterSelect);
        if (cycle && (MENU_COUNT(MENU_ITEM_CHOICES(item)) == 2))
            buttons[count].text = "TOGGLE";
        if (settings)
            buttons[count].alternate = (choice && !cycle) ? &sFooterSelect : &sFooterAdjust;
        count++;
        if (hasDefaults)
        {
            buttons[count] = sFooterDefault;
            if (!choice || !options_get_default(MENU_ITEM_VALUE(item), &fallback))
                buttons[count].id = MENUKIT_NO_BUTTON;
            count++;
        }
    }
    if (gMenuDepth != 0)
        buttons[count++] = sFooterBack;
    else if (can_resume())
        buttons[count++] = sFooterResume;

    menukit_list_end();
    sFooterRow = menukit_add_buttons(buttons, count);
}

static MenuPresses waiting_presses(void)
{
    MenuPresses waiting = 0;
    s32 pad;

    if (gInPauseMenu != 0)
        return input_menu_waiting(gMenuPad);
    for (pad = 0; pad < gMenuPadCount; pad++)
        waiting |= input_menu_waiting(pad);
    return waiting;
}

static bool take_presses(MenuPresses presses)
{
    s32 pad;

    if (!(waiting_presses() & presses))
        return false;

    if (gInPauseMenu != 0)
        input_menu_take(gMenuPad, presses);
    else
        for (pad = 0; pad < gMenuPadCount; pad++)
            input_menu_take(pad, presses);
    return true;
}

static void move_cursor(s32 step)
{
    playSfx(SOUND_MENU_MOVE);
    do
    {
        if ((step < 0) && (gMenuRow == 0))
            gMenuRow = MENU_COUNT(gCurrentMenu) - 1;
        else if ((step > 0) && (gMenuRow == (MENU_COUNT(gCurrentMenu) - 1)))
            gMenuRow = 0;
        else
            gMenuRow += step;
    } while (MENU_ITEM_FLAGS(&MENU_ROWS(gCurrentMenu)[gMenuRow]) != 0);
}

static void set_value(MenuItem *item, s32 value)
{
    if ((MENU_ITEM_FLAGS(item) != 0) || (*MENU_ITEM_VALUE(item) == value))
        return;

    playSfx(SOUND_MENU_MOVE);
    *MENU_ITEM_VALUE(item) = value;
    options_apply_change(MENU_ITEM_VALUE(item));
}

static bool reset_value(MenuItem *item)
{
    u16 fallback;

    if ((MENU_ITEM_CHOICES(item) == NULL) || (MENU_ITEM_FLAGS(item) != 0) ||
        !options_get_default(MENU_ITEM_VALUE(item), &fallback))
        return false;
    if (((MENU_ITEM_BEHAVIOUR(item) & MENU_SLIDES) != 0) && options_reset_slider(MENU_ITEM_VALUE(item)))
        return true;
    if (*MENU_ITEM_VALUE(item) == fallback)
        playSfx(SOUND_MENU_REFUSE);
    set_value(item, fallback);
    return true;
}

static void step_value(MenuItem *item, s32 step)
{
    s32 count = MENU_COUNT(MENU_ITEM_CHOICES(item));
    s32 value = *MENU_ITEM_VALUE(item);

    set_value(item, is_slider(item) ? CLAMP(value + step, 0, count - 1) : menukit_wrap(value, count, step));
}

static void confirm(MenuItem *item)
{
    static const s16 voices[] = {
        [DIFFICULTY_EASY] = DIFFICULTY_VOICE_EASY,
        [DIFFICULTY_NORMAL] = DIFFICULTY_VOICE_NORMAL,
        [DIFFICULTY_HARD] = DIFFICULTY_VOICE_HARD,
        [DIFFICULTY_DAMN] = DIFFICULTY_VOICE_DAMN,
    };

    if (MENU_ITEM_PROC(item) == NULL)
    {
        if (can_cycle(item))
            step_value(item, 1);
        return;
    }

    if ((gInPauseMenu == 0) && (gCurrentMenu == &gMenuDifficulty))
    {
        gConfig.difficulty = gMenuRow - DIFFICULTY_FIRST_ROW;
        configCampaignDifficulty = gConfig.difficulty;
        gDifficultyVoice = playSfx(voices[gConfig.difficulty]);
    }
    else
        playSfx(SOUND_MENU_ACCEPT);
    gMenuTransition = 1;
}

static void back_out(void)
{
    if (gMenuDepth != 0)
    {
        playSfx(SOUND_MENU_REFUSE);
        gMenuTransition = -1;
    }
    else if (can_resume())
    {
        playSfx(SOUND_MENU_REFUSE);
        setMenuRow(0);
        gMenuTransition = 1;
    }
}

static MenuItem *row_item(s32 row)
{
    if ((row < 0) || (row >= MENU_COUNT(gCurrentMenu)))
        return NULL;
    return &MENU_ROWS(gCurrentMenu)[row];
}

static bool handle_pointer(void)
{
    const MenuPointer *pointer = menukit_read_pointer();
    MenuItem *item;

    if (pointer->back)
    {
        MenuItem *hovered = row_item(pointer->row);

        if ((hovered != NULL) && reset_value(hovered))
            gMenuRow = pointer->row;
        else
            back_out();
        return true;
    }
    if (pointer->pressed && (pointer->row == sFooterRow))
    {
        item = &MENU_ROWS(gCurrentMenu)[gMenuRow];
        if (pointer->button == FOOTER_MOVE)
            move_cursor(1);
        else if (pointer->button == FOOTER_DEFAULT)
            reset_value(item);
        else if ((pointer->button == FOOTER_BACK) || (pointer->button == FOOTER_RESUME))
            back_out();
        else if ((pointer->button == FOOTER_CHANGE) && (MENU_ITEM_CHOICES(item) != NULL))
            step_value(item, 1);
        else if (pointer->button == FOOTER_SELECT)
            confirm(item);
        return true;
    }

    item = row_item(pointer->row);
    if ((item == NULL) || (MENU_ITEM_FLAGS(item) != 0))
        return false;

    if (pointer->row != gMenuRow)
    {
        playSfx(SOUND_MENU_MOVE);
        gMenuRow = pointer->row;
    }
    if ((MENU_ITEM_CHOICES(item) != NULL) && is_slider(item))
    {
        if (pointer->onSlider)
            set_value(item, (s32)((pointer->fraction * (MENU_COUNT(MENU_ITEM_CHOICES(item)) - 1)) + 0.5f));
    }
    else if (pointer->pressed && (MENU_ITEM_CHOICES(item) != NULL))
        step_value(item, 1);
    else if (pointer->pressed)
        confirm(item);
    return pointer->pressed;
}

/* outside play Start confirms, as it does on the game's own screens */
static MenuPresses presses_of(u16 buttons)
{
    MenuPresses presses = 0;
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sGameButtons); i++)
        if (buttons & sGameButtons[i].button)
            presses |= sGameButtons[i].press;
    if ((gGameState != GAME_STATE_PLAY) && (presses & MENU_PRESS_PAUSE))
        presses = (presses & ~MENU_PRESS_PAUSE) | MENU_PRESS_CONFIRM;
    return presses;
}

void menu_game_show(Menu *menu)
{
    const MenuScreen *screen = screen_of(menu);

    menu_game_hide();
    sShownMenu = menu;
    options_open();
    menukit_reset_scroll();
    if ((screen != NULL) && (screen->open != NULL))
        screen->open(menu);
}

void menu_game_hide(void)
{
    if (controls_is_menu(sShownMenu))
        controls_close();
    else if (saves_is_menu(sShownMenu))
        saves_close();
    else if (viewer_is_menu(sShownMenu) || tileviewer_is_menu(sShownMenu))
        input_typing_end();
    sShownMenu = NULL;
}

bool menu_game_is_settings_open(void)
{
    return options_is_page(sShownMenu) || (sShownMenu == &sMainOptions) || (sShownMenu == &gMenuPauseOptions) ||
           packmenu_is_menu(sShownMenu) || controls_is_menu(sShownMenu);
}

void menu_game_draw(void)
{
    Menu *menu = sShownMenu;
    MenuItem *item;
    Menu *choices;
    const char *label;
    DifficultyFact facts[DIFFICULTY_FACTS_MAX];
    const MenuScreen *screen;
    u8 glow = cursor_glow();
    bool disabled, settings = false, hasDefaults = false;
    s32 i, value;
    u16 fallback;

    if (menu == NULL)
        return;

    menukit_set_cursor_picture(crosshair_picture(TILE_CROSSHAIR_CROSS, MENUKIT_CURSOR_SIZE));
    screen = screen_of(menu);
    if (screen != NULL)
    {
        screen->draw(MENU_ITEM_LABEL(MENU_ROWS(menu)), cosf(gMenuTurn), glow);
        return;
    }

    menukit_begin(is_single_action(menu) ? MENUKIT_NO_ROW : gMenuRow, cosf(gMenuTurn), glow);
    if ((menu == &gMenuMain) || can_resume())
        menukit_draw_version();
    menukit_set_status(demo_note());
    for (i = 0, item = MENU_ROWS(menu); i < MENU_COUNT(menu); i++, item++)
        if (MENU_ITEM_CHOICES(item) != NULL)
        {
            settings = true;
            hasDefaults = hasDefaults || options_get_default(MENU_ITEM_VALUE(item), &fallback);
        }

    for (i = 0, item = MENU_ROWS(menu); (i < MENU_COUNT(menu)) && !is_single_action(menu); i++, item++)
    {
        label = MENU_ITEM_LABEL(item);
        disabled = (MENU_ITEM_FLAGS(item) & MENU_GREYED) != 0;

        if (MENU_ITEM_FLAGS(item) & MENU_HEADING)
        {
            menukit_add_header(label);
            menukit_list_begin();
        }
        else if (MENU_ITEM_FLAGS(item) & MENU_SECTION)
            menukit_add_section(label);
        else if (settings && (MENU_ITEM_CHOICES(item) == NULL) && (MENU_ITEM_SUBMENU(item) != NULL))
            menukit_add_choice(label, "MORE...", disabled);
        else if (MENU_ITEM_CHOICES(item) == NULL)
            menukit_add_action(label, disabled);
        else
        {
            choices = MENU_ITEM_CHOICES(item);
            value = *MENU_ITEM_VALUE(item);
            if (is_slider(item))
                menukit_add_slider(label, (f32)value / (MENU_COUNT(choices) - 1),
                                   options_format_amount(MENU_ITEM_VALUE(item), value), disabled);
            else if (choices == &gOffOnChoices)
                menukit_add_toggle(label, value != 0, disabled);
            else if ((choices == &gCrosshairChoices) && (gCrosshairTiles[value] > 0))
                menukit_add_picture(label, crosshair_picture(gCrosshairTiles[value], MENUKIT_PICTURE_SIZE), disabled);
            else
                menukit_add_choice(label, MENU_ITEM_LABEL(&MENU_ROWS(choices)[value]), disabled);
        }
    }
    if (menu == &gMenuDifficulty)
    {
        s32 difficulty = CLAMP(gMenuRow - DIFFICULTY_FIRST_ROW, 0, DIFFICULTY_COUNT - 1);
        s32 count = difficulty_describe(difficulty, facts);

        menukit_add_line("");
        for (i = 0; i < count; i++)
            menukit_add_fact(facts[i].name, facts[i].value);
    }
    add_footer(settings, hasDefaults);
    menukit_end();
}

void menu_game_handle_input(void)
{
    MenuItem *item;
    const MenuScreen *screen;

    if (debugmenu_is_open())
        return;

    options_tick();
    screen = screen_of(gCurrentMenu);
    if (screen != NULL)
    {
        if (screen->handleInput(waiting_presses()))
            back_out();
        take_presses(MENU_PRESS_ALL);
        return;
    }

    if (handle_pointer())
        return;
    item = &MENU_ROWS(gCurrentMenu)[gMenuRow];
    if (input_action_pressed(ACT_MENU_CLEAR) && !menukit_reveal_cursor())
        reset_value(item);
    if (waiting_presses() & ~MENU_PRESS_PAUSE)
        menukit_set_pointer_visible(false);

    if (take_presses(MENU_PRESS_UP))
        move_cursor(-1);
    else if (take_presses(MENU_PRESS_DOWN))
        move_cursor(1);
    else if (take_presses(MENU_PRESS_CONFIRM | MENU_PRESS_PAUSE))
    {
        if (!menukit_reveal_cursor())
            confirm(item);
    }
    else if (take_presses(MENU_PRESS_BACK))
        back_out();
    else if (MENU_ITEM_CHOICES(item) != NULL)
    {
        s32 step = menukit_horizontal_step(waiting_presses());

        if (take_presses(MENU_PRESS_LEFT | MENU_PRESS_RIGHT) && !menukit_reveal_cursor())
            step_value(item, step);
    }
}

void menu_game_open_main(void)
{
    MENU_COUNT(&sExtras) = ARRAY_COUNT(sExtrasRows) - ((CONFIG_CHEATS_UNLOCKED(&gConfig) != 0) ? 0 : 1);
}

void menu_game_start_map(s16 mapnum)
{
    MapRoster start = demo_prepare_map();

    resetNewGame();
    gLoadMapNum = mapnum;
    MENU_STATE_PLAYERS(&gMenuState) = start.players;
    if (!start.coop && ((start.players + start.bots) > 1))
    {
        MENU_STATE_MULTIPLAYER(&gMenuState) = 1;
        MENU_STATE_PLAYERS(&gMenuState) = start.players + start.bots;
        MENU_STATE_GAME_TYPE(&gMenuState) = start.mode;
        gCharacterSelectPending = 1;
        bots_request(start.bots);
    }
    queueProc(startMap);
}

void menu_game_play_multiplayer(void)
{
    if (configCooperative)
    {
        options_start_coop_campaign();
        open_level_select();
        return;
    }

    MENU_STATE_PLAYERS(&gMenuState) = options_get_match_players() + options_get_match_bots();
    MENU_STATE_GAME_TYPE(&gMenuState) = gConfig.menuIndex.select_multiplayer_gametype;
    bots_request(options_get_match_bots());
    *MENU_CURSOR(&gMenuMultiplayer) = gMenuRow;
    queueProc(openMatchLevelSelect);
}

bool menu_game_start_requested_map(void)
{
    if (gStartMap < 0)
        return false;

    menu_game_start_map(gStartMap);
    gStartMap = -1;
    return true;
}

bool menu_game_divert_new_game(void)
{
    if (gInPauseMenu != 0)
        return false;

    open_level_select();
    return true;
}

u16 menu_game_read_buttons(s32 pads)
{
    u16 buttons = 0;
    s32 pad, i;

    for (pad = 0; pad < pads; pad++)
        for (i = 0; i < ARRAY_COUNT(sGameButtons); i++)
            if (input_menu_waiting(pad) & sGameButtons[i].press)
                buttons |= sGameButtons[i].button;
    if ((gGameState != GAME_STATE_PLAY) && (buttons & A_BUTTON))
        buttons |= START_BUTTON;
    return buttons;
}

void menu_game_take_buttons(s32 pads, u16 buttons)
{
    s32 pad;

    for (pad = 0; pad < pads; pad++)
        input_menu_take(pad, presses_of(buttons));
}

void menu_game_give_buttons(s32 pads, u16 buttons)
{
    s32 pad;

    for (pad = 0; pad < pads; pad++)
        input_menu_give(pad, presses_of(buttons));
}
