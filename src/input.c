#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"

#include "automap.h"
#include "bots.h"
#include "computer.h"
#include "configfile.h"
#include "demo.h"
#include "fast3d/gfx_sdl.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mouselook.h"
#include "objectives.h"
#include "photo.h"
#include "player_state.h"
#include "snapshot.h"
#include "wheel.h"
#include "input.h"

#define CAPTURE_HOLD_MS       500
#define BUTTON_HOLD_MS        350
#define PULSES_MAX            8
#define KEY_LABEL_LENGTH      12
#define KEYPAD_PREFIX         "Keypad "
#define GAME_STICK_FULL       80.0f
#define RESPAWN_PROMPT_LENGTH 32
#define TYPED_LENGTH          64

#define X(id, cfg, label, b1, b2, b3) { b1, b2, b3 },
const InputCode gInputDefaultBinding[ACT_COUNT][BINDING_SLOTS] = { INPUT_ACTIONS(X) };
InputCode configBinding[ACT_COUNT][BINDING_SLOTS] = { INPUT_ACTIONS(X) };
#undef X
#define X(id, cfg, label, b1, b2, b3) label,
const char *const gInputActionLabel[ACT_COUNT] = { INPUT_ACTIONS(X) };
#undef X

static f32 sValue[INPUT_CODE_COUNT];
static f32 sPadValue[INPUT_PADS][INPUT_CODE_COUNT - INPUT_PAD_BUTTON];
static u8 sPulses[INPUT_CODE_COUNT];
static bool sSuppressed[INPUT_CODE_COUNT];
static bool sPadSuppressed[INPUT_PADS][INPUT_CODE_COUNT - INPUT_PAD_BUTTON];
static bool sBlocked;
static bool sMenuContext;
static s32 sPauseDevice = -1;
static bool sPausePadMissing;
static MenuPresses sMenuHeld[MAXPLAYERS];
static MenuPresses sMenuWaiting[MAXPLAYERS];
static bool sStartDown[MAXPLAYERS];
static bool sPadLook[MAXPLAYERS];
static InputCode sCaptured;
static s32 sCaptureDevice;
static u32 sCaptureStart;
static bool sCaptureReleased, sCaptureHeld;
static bool sIgnoreHeldPads;
static bool sCapturing;

typedef struct {
    InputCode code;
    s32 device, player;
    u32 start;
    bool released, held, sampled, live, photo;
} Hold;

/* Only buttons with an applicable HOLD binding need tracking. Pads remain separate even in solo play. */
static Hold sHolds[ACT_COUNT * BINDING_SLOTS + INPUT_PADS * SDL_CONTROLLER_BUTTON_MAX];
static s32 sHoldCount;
static bool sUsingPad;
static struct {
    char *out;
    int size;
    const char *text;
} sLive;
static s32 sLastPad;
static bool sWheelGap[INPUT_WHEEL_DOWN - INPUT_WHEEL_UP + 1];
static bool sTyping;
static char sTyped[TYPED_LENGTH];
static char sRespawnPrompt[RESPAWN_PROMPT_LENGTH];
static char sKeyLabels[INPUT_MOUSE_BUTTON][KEY_LABEL_LENGTH];
static bool sActionWasDown[ACT_COUNT];
static bool sPlayerWasDown[MAXPLAYERS][ACT_COUNT];

static const char *key_label(InputCode code)
{
    /* Keep names legible in a binding cell. The bitmap font lacks brackets and the grave accent. */
    static const char *const renamed[][2] = {
        { "Backspace", "BKSP" },
        { "Return", "ENTER" },
        { "Escape", "ESC" },
        { "Delete", "DEL" },
        { "Insert", "INS" },
        { "Left Ctrl", "LCTRL" },
        { "Right Ctrl", "RCTRL" },
        { "Left Shift", "LSHIFT" },
        { "Right Shift", "RSHIFT" },
        { "Left Alt", "LALT" },
        { "Right Alt", "RALT" },
        { "CapsLock", "CAPS" },
        { "PageUp", "PGUP" },
        { "PageDown", "PGDN" },
        { "[", "LBRACK" },
        { "]", "RBRACK" },
        { "`", "GRAVE" },
        { "PrintScreen", "PRTSC" },
        { "ScrollLock", "SCRLK" },
        { "Keypad Enter", "KP ENT" },
        { "Application", "MENU" },
        { "Left GUI", "LGUI" },
        { "Right GUI", "RGUI" },
    };
    const char *name;
    s32 i;

    if (sKeyLabels[code][0] != 0)
        return sKeyLabels[code];

    name = gfx_key_name(code);
    for (i = 0; i < ARRAY_COUNT(renamed); i++)
        if (strcmp(name, renamed[i][0]) == 0)
            name = renamed[i][1];
    if (strncmp(name, KEYPAD_PREFIX, sizeof(KEYPAD_PREFIX) - 1) == 0)
        snprintf(sKeyLabels[code], KEY_LABEL_LENGTH, "KP %s", name + sizeof(KEYPAD_PREFIX) - 1);
    else
        snprintf(sKeyLabels[code], KEY_LABEL_LENGTH, "%s", name);
    font_to_capitals(sKeyLabels[code]);
    return sKeyLabels[code];
}

static bool is_choosing_character(s32 player)
{
    return (gGameState == GAME_STATE_PLAY) && (gInPauseMenu == 0) && (gCharacterSelect[player] != 0);
}

static bool is_in_menu(void)
{
    return (gGameState != GAME_STATE_PLAY) || (gInPauseMenu != 0);
}

static bool is_menu_action(s32 action)
{
    return (action >= ACT_FIRST_MENU) && (action <= ACT_MENU_LOWER);
}

static bool can_answer(s32 player, s32 action)
{
    if ((action == ACT_PAUSE) || ((action == ACT_MENU_CONFIRM) && player_is_dead(&gPlayer[player])))
        return true;
    return is_menu_action(action) == (sMenuContext || is_choosing_character(player));
}

static InputCode menu_stick(s32 action)
{
    switch (action)
    {
    case ACT_MENU_UP:
        return PAD_LSTICK_UP;
    case ACT_MENU_DOWN:
        return PAD_LSTICK_DOWN;
    case ACT_MENU_LEFT:
        return PAD_LSTICK_LEFT;
    case ACT_MENU_RIGHT:
        return PAD_LSTICK_RIGHT;
    default:
        return 0;
    }
}

static bool devices_split(void)
{
    return (gGameState == GAME_STATE_PLAY) && (bots_count_humans() > 1);
}

static bool is_pad_code(InputCode code)
{
    return (code & ~INPUT_HOLD) >= INPUT_PAD_BUTTON;
}

bool input_can_hold(InputCode code)
{
    return ((code > 0) && (code <= MOUSE_5)) ||
           ((code >= PAD_A) && (code < PAD_A + SDL_CONTROLLER_BUTTON_MAX)) || (code == PAD_LT) || (code == PAD_RT);
}

static s32 device_player(s32 device)
{
    if (!devices_split())
        return 0;
    if ((sPauseDevice >= 0) && (device == (sPausePadMissing ? INPUT_DEVICE_KEYBOARD : sPauseDevice)))
        return gMenuPad;
    for (s32 player = 0; player < bots_count_humans(); player++)
        if (configPlayerDevice[player] == device)
            return player;
    return -1;
}

static bool hold_applies(s32 player, s32 action)
{
    if (!can_answer(player, action) || !input_action_available(action))
        return false;
    if (is_menu_action(action) || (action == ACT_PAUSE) || (action == ACT_TOGGLE_HUD))
        return true;
    if (action == ACT_STOP_DEMO)
        return demo_holds_settings();
    if (action == ACT_SKIP_CUTSCENE)
        return configSkipCutscenes && CAMPAIGN && player_is_in_cutscene(&gPlayer[0]);
    if (photo_is_free_camera())
        return (action <= ACT_FIRE) || (action == ACT_USE) || (action == ACT_PHOTO) ||
               (action == ACT_ZOOM_IN) || (action == ACT_ZOOM_OUT);
    if (!player_is_in_live_play(player))
        return false;
    switch (action)
    {
    case ACT_KICK:
        return configQuickMelee;
    case ACT_CROUCH:
        return configManualCrouch;
    case ACT_WALK:
        return configWalk;
    case ACT_WEAPON_WHEEL:
    case ACT_ITEM_WHEEL:
        return configQuickWheels && !configfile_is_vanilla();
    case ACT_QUICK_SAVE:
    case ACT_QUICK_LOAD:
        return game_is_solo_live() && !demo_protects_progress();
    case ACT_OBJECTIVES:
        return CAMPAIGN && (configObjectiveMarkers != OBJECTIVES_OFF);
    case ACT_COMPUTER:
        return CAMPAIGN;
    case ACT_ZOOM_IN:
    case ACT_ZOOM_OUT:
        return player_is_scoped(&gPlayer[player]);
    case ACT_MAP:
        return configAutomap != AUTOMAP_OFF;
    default:
        return true;
    }
}

/* Decide priority once on the physical edge. A transient lock such as a reload must never turn a
   recognized hold back into a tap. */
static bool button_edge(s32 device, InputCode code, bool down)
{
    u32 now = SDL_GetTicks();
    s32 player, action;

    if (sBlocked)
        return false;
    if (sCapturing)
    {
        if (down && (!sCaptured || (code == KEY_ESC)))
        {
            sCaptured = code;
            sCaptureDevice = device;
            sCaptureStart = now;
            sCaptureHeld = sCaptureReleased = false;
        }
        else if (!down && (device == sCaptureDevice) && (code == sCaptured))
        {
            sCaptureHeld = now - sCaptureStart >= CAPTURE_HOLD_MS;
            sCaptureReleased = true;
        }
        /* Leave pointer clicks available to the Cancel button and raw codes to save-name editing. */
        return false;
    }
    /* Keep edits in order with text received between ticks. Save names use raw capture above. */
    if (sTyping && down && (code == KEY_BACKSPACE))
    {
        input_type_text("\b");
        return true;
    }
    if (!input_can_hold(code))
        return false;
    for (s32 i = 0; i < sHoldCount; i++)
    {
        Hold *h = &sHolds[i];

        if ((h->device != device) || (h->code != code))
            continue;
        if (down)
        {
            sHolds[i] = sHolds[--sHoldCount];
            break;
        }
        /* The wheel already saw its press, even if slow motion hasn't advanced a tick yet. */
        if (h->held && wheel_is_open(h->player) &&
            (input_is_bound(ACT_WEAPON_WHEEL, code | INPUT_HOLD) || input_is_bound(ACT_ITEM_WHEEL, code | INPUT_HOLD)))
            h->sampled = true;
        h->released = true;
        h->held = now - h->start >= BUTTON_HOLD_MS;
        return true;
    }
    if (!down)
        return false;
    player = device_player(device);
    if (player < 0)
        return false;
    for (action = 0; action < ACT_COUNT; action++)
        if (input_is_bound(action, code | INPUT_HOLD) && hold_applies(player, action))
            break;
    if ((action == ACT_COUNT) || (sHoldCount == ARRAY_COUNT(sHolds)))
        return false;
    sHolds[sHoldCount++] = (Hold){ .code = code, .device = device, .player = player, .start = now,
                                   .live = player_is_in_live_play(player), .photo = photo_is_free_camera() };
    return true;
}

/* Frame actions (wheels, Computer) and game ticks (Pause, Fire) sample at different rates.
   Keep a short release visible through one game tick, even at high refresh rates. */
void input_update_holds(bool tick)
{
    u32 now = SDL_GetTicks();

    sIgnoreHeldPads = false;
    if (sMenuContext != is_in_menu())
        sHoldCount = 0;
    for (s32 i = sHoldCount - 1; i >= 0; i--)
    {
        Hold *h = &sHolds[i];

        if ((h->released && h->sampled) || (h->player != device_player(h->device)) ||
            (h->live != player_is_in_live_play(h->player)) || (h->photo != photo_is_free_camera()))
        {
            sHolds[i] = sHolds[--sHoldCount];
            continue;
        }
        if (!h->released)
            h->held = now - h->start >= BUTTON_HOLD_MS;
        /* Photo Mode reads the controls each frame while game ticks are paused. */
        if ((tick || h->photo) && (h->held || h->released))
            h->sampled = true;
    }
}

static f32 code_value(s32 player, InputCode binding, bool ownDevice)
{
    InputCode code = binding & ~INPUT_HOLD;
    s32 device = -1;

    if ((code == 0) || (code >= INPUT_CODE_COUNT))
        return 0.0f;
    /* Global menu shortcuts and the pointer still accept keyboard and mouse input.
       Only the pausing player's pad supplies their controller equivalents. */
    if ((sPauseDevice >= 0) && (ownDevice ? (player == gMenuPad) : is_pad_code(code)))
        device = sPausePadMissing ? INPUT_DEVICE_KEYBOARD : sPauseDevice;
    else if (ownDevice)
        device = configPlayerDevice[player];

    for (s32 i = 0; i < sHoldCount; i++)
    {
        const Hold *h = &sHolds[i];

        if ((h->code != code) || ((device >= 0) && (device != h->device)))
            continue;
        if ((binding & INPUT_HOLD) ? h->held : (h->released && !h->held))
            return 1.0f;
        if (device >= 0)
            return 0.0f;
    }
    if (binding & INPUT_HOLD)
        return 0.0f;
    if (device < 0)
        return sSuppressed[code] ? 0.0f : sValue[code];
    if (!is_pad_code(code))
        return ((device == INPUT_DEVICE_KEYBOARD) && !sSuppressed[code]) ? sValue[code] : 0.0f;
    if ((device == INPUT_DEVICE_KEYBOARD) || (device > INPUT_PADS))
        return 0.0f;
    if (sPadSuppressed[device - 1][code - INPUT_PAD_BUTTON])
        return 0.0f;
    return sPadValue[device - 1][code - INPUT_PAD_BUTTON];
}

static f32 bound_value(s32 player, s32 action, bool ownDevice)
{
    f32 value = 0.0f;
    f32 held;
    bool cycleItemWhileScoped;
    s32 i;

    if (sBlocked || (sCapturing && (action != ACT_MENU_CLICK)) || !can_answer(player, action))
        return 0.0f;

    /* Zoom takes precedence over item cycling on shared bindings. Demos store the resulting actions. */
    cycleItemWhileScoped =
        ((action == ACT_NEXT_ITEM) || (action == ACT_PREV_ITEM)) && player_is_scoped(&gPlayer[player]);
    for (i = 0; i < BINDING_SLOTS; i++)
    {
        InputCode code = configBinding[action][i];

        if (cycleItemWhileScoped && (input_is_bound(ACT_ZOOM_IN, code) || input_is_bound(ACT_ZOOM_OUT, code)))
            continue;
        held = code_value(player, code, ownDevice);
        value = MAX(value, held);
    }
    held = code_value(player, menu_stick(action), ownDevice);
    value = MAX(value, held);
    return demo_filter_input(player, action, ownDevice, value);
}

static bool bot_driven(s32 player, s32 action)
{
    bool watched = (player == 0) && (bots_count_humans() == 0) && ((action == ACT_PAUSE) || sMenuContext);

    return (gGameState == GAME_STATE_PLAY) && bots_is_bot(player) && !watched;
}

static bool is_moving(s32 player, s32 action)
{
    f32 ahead = input_player_value(player, ACT_MOVE_FORWARD) - input_player_value(player, ACT_MOVE_BACK);
    f32 aside = input_player_value(player, ACT_STRAFE_RIGHT) - input_player_value(player, ACT_STRAFE_LEFT);
    f32 pushed = MIN(sqrtf((ahead * ahead) + (aside * aside)), 1.0f);
    f32 value = input_player_value(player, action);

    if (!configWalk)
        return value >= INPUT_HELD_FROM;
    return (value > 0.0f) && (value >= pushed * INPUT_HELD_FROM);
}

static MenuPresses held_menu_presses(s32 player)
{
    bool inGame = (gGameState == GAME_STATE_PLAY);
    bool startup = (gGameState == GAME_STATE_LOGOS) || (gGameState == GAME_STATE_TITLE);
    MenuPresses held = 0;

    if (is_choosing_character(player))
        return 0;

    if (is_in_menu() && input_player_down(player, ACT_MENU_BACK))
        held |= startup ? MENU_PRESS_CONFIRM : MENU_PRESS_BACK;
    else if (input_player_down(player, ACT_PAUSE))
        held |= inGame ? MENU_PRESS_PAUSE : MENU_PRESS_CONFIRM;
    if (!is_in_menu())
        return held;

    if (input_player_down(player, ACT_MENU_UP))
        held |= MENU_PRESS_UP;
    if (input_player_down(player, ACT_MENU_DOWN))
        held |= MENU_PRESS_DOWN;
    if (input_player_down(player, ACT_MENU_LEFT))
        held |= MENU_PRESS_LEFT;
    if (input_player_down(player, ACT_MENU_RIGHT))
        held |= MENU_PRESS_RIGHT;
    if (input_player_down(player, ACT_MENU_CONFIRM) && !(held & MENU_PRESS_BACK))
        held |= MENU_PRESS_CONFIRM;
    return held;
}

static bool is_start_down(s32 player)
{
    if (gGameState != GAME_STATE_PLAY)
        return false;
    if (is_choosing_character(player))
        return input_player_down(player, ACT_MENU_CONFIRM);
    if (is_in_menu() && input_player_down(player, ACT_MENU_BACK))
        return false;
    if (input_player_down(player, ACT_PAUSE))
        return true;
    return !is_in_menu() && player_is_dead(&gPlayer[player]) && input_player_down(player, ACT_MENU_CONFIRM);
}

static s16 steering(s32 player, s32 more, s32 less)
{
    return (input_player_value(player, more) - input_player_value(player, less)) * GAME_STICK_FULL;
}

static void use_device(bool pad)
{
    if (sUsingPad == pad)
        return;
    sUsingPad = pad;
    if (sLive.out != NULL)
        input_prompt_text(sLive.out, sLive.size, sLive.text);
}

/* Capture follows the physical transition even when another pad keeps the merged value high. */
static void set_value(InputCode code, f32 value, bool pressed)
{
    if (pressed)
        use_device(is_pad_code(code));
    sValue[code] = value;
    if (value < INPUT_HELD_FROM)
        sSuppressed[code] = false;
}

void input_set(InputCode code, float value)
{
    bool pressed;

    if ((code == 0) || (code >= INPUT_CODE_COUNT))
        return;

    pressed = value >= INPUT_HELD_FROM;
    if (pressed == (sValue[code] >= INPUT_HELD_FROM))
    {
        sValue[code] = value;
        return;
    }
    if (button_edge(INPUT_DEVICE_KEYBOARD, code, pressed))
        sSuppressed[code] = true;
    set_value(code, value, pressed);
    if (pressed && !sBlocked && !sCapturing && !sSuppressed[code] && input_is_bound(ACT_FIRE, code))
        photo_request_capture();
}

void input_pulse(InputCode code, unsigned int count)
{
    if ((code == 0) || (code >= INPUT_CODE_COUNT))
        return;

    if (sBlocked)
        return;
    if (sCapturing && (sCaptured == 0))
        sCaptured = code;
    use_device(false);
    sPulses[code] += MIN(count, (u32)(PULSES_MAX - sPulses[code]));
}

void input_release_all(void)
{
    sCaptured = 0;
    sHoldCount = 0;
    sIgnoreHeldPads = true;
    memset(sValue, 0, sizeof(sValue));
    memset(sPulses, 0, sizeof(sPulses));
    memset(sSuppressed, 0, sizeof(sSuppressed));
    memset(sPadValue, 0, sizeof(sPadValue));
    memset(sPadSuppressed, 0, sizeof(sPadSuppressed));
}

void input_set_blocked(bool blocked)
{
    if (sBlocked == blocked)
        return;

    sCaptured = 0;
    sTyped[0] = 0;
    input_suppress_held();
    sBlocked = blocked;
}

bool input_action_available(int action)
{
    return SNAPSHOT_SUPPORTED || ((action != ACT_QUICK_SAVE) && (action != ACT_QUICK_LOAD));
}

bool input_action_editable(int action)
{
    return ((action < ACT_REBINDABLE_END) || (action == ACT_TOGGLE_HUD)) && input_action_available(action);
}

bool input_is_bound(int action, InputCode code)
{
    s32 slot;

    for (slot = 0; slot < BINDING_SLOTS; slot++)
        if (configBinding[action][slot] == code)
            return true;
    return false;
}

int input_bind(int action, int slot, InputCode code)
{
    s32 other, conflict = -1;

    for (other = 0; other < ACT_COUNT; other++)
    {
        if ((other == action) || (is_menu_action(other) != is_menu_action(action)) || !input_is_bound(other, code))
            continue;
        if (!input_action_editable(other))
            return other;
        if (conflict < 0)
            conflict = other;
    }
    if (conflict < 0)
        configBinding[action][slot] = code;
    return conflict;
}

void input_bind_alone(int action, int slot, InputCode code)
{
    s32 other, taken;

    for (other = 0; other < ACT_COUNT; other++)
    {
        if ((other == action) || (is_menu_action(other) != is_menu_action(action)) || !input_action_editable(other))
            continue;
        for (taken = 0; taken < BINDING_SLOTS; taken++)
            if (configBinding[other][taken] == code)
                configBinding[other][taken] = 0;
    }
    configBinding[action][slot] = code;
}

void input_capture_begin(void)
{
    sHoldCount = 0;
    sCapturing = true;
    sCaptured = 0;
}

void input_capture_end(void)
{
    sCapturing = false;
    sCaptured = 0;
}

static void suppress_held(const f32 *values, bool *suppressed, s32 count)
{
    s32 i;

    for (i = 0; i < count; i++)
        suppressed[i] = (values[i] >= INPUT_HELD_FROM);
}

void input_suppress_held(void)
{
    s32 pad;

    sHoldCount = 0;
    suppress_held(sValue, sSuppressed, INPUT_CODE_COUNT);
    for (pad = 0; pad < INPUT_PADS; pad++)
        suppress_held(sPadValue[pad], sPadSuppressed[pad], ARRAY_COUNT(sPadValue[pad]));
    memset(sPulses, 0, sizeof(sPulses));
    memset(sStartDown, 0, sizeof(sStartDown));
}

/* Another player may still be choosing or already playing on a separate device. */
void input_finish_character_select(int player)
{
    s32 pad;

    if (bots_is_bot(player))
        return;
    if (!devices_split())
    {
        input_suppress_held();
        return;
    }

    for (s32 i = sHoldCount - 1; i >= 0; i--)
        if (sHolds[i].player == player)
            sHolds[i] = sHolds[--sHoldCount];
    pad = (s32)configPlayerDevice[player] - 1;
    if (configPlayerDevice[player] == INPUT_DEVICE_KEYBOARD)
    {
        suppress_held(sValue, sSuppressed, INPUT_PAD_BUTTON);
        memset(sPulses, 0, sizeof(sPulses));
    }
    else if ((pad >= 0) && (pad < INPUT_PADS))
        suppress_held(sPadValue[pad], sPadSuppressed[pad], ARRAY_COUNT(sPadValue[pad]));
    sStartDown[player] = false;
}

const char *input_code_label(InputCode code)
{
    static const char *const mouse[] = { "MOUSE 1", "MOUSE 2", "MOUSE 3", "MOUSE 4", "MOUSE 5" };
    static const char *const buttons[] = {
        "PAD A", "PAD B",  "PAD X",  "PAD Y",   "BACK",   "GUIDE", "START", "LS",    "RS",    "LB",    "RB",
        "D UP",  "D DOWN", "D LEFT", "D RIGHT", "MISC 1", "PDL 1", "PDL 2", "PDL 3", "PDL 4", "TOUCH",
    };
    static const char *const axes[] = { "LS L", "LS R", "LS U", "LS D", "RS L", "RS R",
                                        "RS U", "RS D", "",     "LT",   "",     "RT" };

    if (code & INPUT_HOLD)
    {
        static char labels[INPUT_CODE_COUNT][KEY_LABEL_LENGTH + 5];

        code &= ~INPUT_HOLD;
        if (code >= INPUT_CODE_COUNT)
            return "?";
        if (!labels[code][0])
            snprintf(labels[code], sizeof(labels[code]), "HOLD %s", input_code_label(code));
        return labels[code];
    }
    if (code == 0)
        return "-";
    if (code < INPUT_MOUSE_BUTTON)
        return key_label(code);
    if (code < INPUT_MOUSE_BUTTON + ARRAY_COUNT(mouse))
        return mouse[code - INPUT_MOUSE_BUTTON];
    if (code == INPUT_WHEEL_UP)
        return "WHL UP";
    if (code == INPUT_WHEEL_DOWN)
        return "WHL DN";
    if ((code >= INPUT_PAD_BUTTON) && (code < INPUT_PAD_BUTTON + ARRAY_COUNT(buttons)))
        return buttons[code - INPUT_PAD_BUTTON];
    if ((code >= INPUT_PAD_AXIS) && (code < INPUT_PAD_AXIS + ARRAY_COUNT(axes)))
        return axes[code - INPUT_PAD_AXIS];
    return "?";
}

static InputCode device_binding(s32 action, bool pad)
{
    s32 i;

    for (i = 0; i < BINDING_SLOTS; i++)
    {
        InputCode code = configBinding[action][i];

        if ((code != 0) && ((code & ~INPUT_HOLD) < INPUT_CODE_COUNT) && (is_pad_code(code) == pad))
            return code;
    }
    return 0;
}

InputCode input_prompt_for_device(int action, bool pad)
{
    InputCode code = configBinding[action][BINDING_PAD_SLOT];

    if (pad && is_pad_code(code) && ((code & ~INPUT_HOLD) < INPUT_CODE_COUNT))
        return code;
    code = device_binding(action, pad);
    return (code != 0) ? code : device_binding(action, !pad);
}

InputCode input_prompt_code(int action)
{
    return input_prompt_for_device(action, sUsingPad);
}

InputCode input_player_prompt(int player, int action)
{
    bool pad = devices_split() ? (configPlayerDevice[player] != INPUT_DEVICE_KEYBOARD) : sUsingPad;

    return device_binding(action, pad);
}

bool input_using_pad(void)
{
    return sUsingPad;
}

InputCode input_capture_poll(void)
{
    InputCode code = sCaptured;

    if (code != 0)
        input_capture_end();
    return code;
}

InputCode input_capture_preview(void)
{
    bool held = sCaptureReleased ? sCaptureHeld : (SDL_GetTicks() - sCaptureStart >= CAPTURE_HOLD_MS);

    return (held && input_can_hold(sCaptured) && (sCaptured != KEY_ESC)) ? sCaptured | INPUT_HOLD : sCaptured;
}

InputCode input_capture_binding(int slot)
{
    if ((sCaptured != KEY_ESC) && (is_pad_code(sCaptured) != (slot == BINDING_PAD_SLOT)))
        sCaptured = 0;
    if ((sCaptured != KEY_ESC) && input_can_hold(sCaptured) && !sCaptureReleased)
        return 0;
    sCaptured = input_capture_preview();
    return input_capture_poll();
}

void input_typing_begin(void)
{
    sTyping = true;
    sTyped[0] = 0;
    SDL_StartTextInput();
}

void input_typing_end(void)
{
    sTyping = false;
    SDL_StopTextInput();
}

void input_type_text(const char *text)
{
    size_t length = strlen(sTyped);

    if (sTyping && !sBlocked)
        snprintf(&sTyped[length], sizeof(sTyped) - length, "%s", text);
}

bool input_take_typed(char *out, int size)
{
    snprintf(out, size, "%s", sTyped);
    sTyped[0] = 0;
    return out[0] != 0;
}

float input_action_value(int action)
{
    return bound_value(0, action, false);
}

bool input_action_down(int action)
{
    return input_action_value(action) >= INPUT_HELD_FROM;
}

bool input_action_pressed(int action)
{
    return input_went_down(input_action_down(action), &sActionWasDown[action]);
}

int input_take_turns(int action)
{
    s32 turns = 0;
    s32 i;

    for (i = 0; i < BINDING_SLOTS; i++)
    {
        InputCode code = configBinding[action][i];

        if ((code >= INPUT_WHEEL_UP) && (code <= INPUT_WHEEL_DOWN))
        {
            turns += sPulses[code];
            sPulses[code] = 0;
        }
    }
    return turns;
}

void input_set_pad(int pad, InputCode code, float value)
{
    bool down = value >= INPUT_HELD_FROM;
    bool wasDown = sPadValue[pad][code - INPUT_PAD_BUTTON] >= INPUT_HELD_FROM;
    bool pressed = down && !wasDown;
    f32 held = 0.0f;
    s32 i;

    if (!sBlocked && (sPauseDevice >= 0) && (sPauseDevice != pad + 1))
        pressed = false;
    if (pressed || (wasDown && !down))
    {
        /* After focus returns, wait for a fresh press on the controller. */
        if (sIgnoreHeldPads || button_edge(pad + 1, code, down))
        {
            sPadSuppressed[pad][code - INPUT_PAD_BUTTON] = true;
            sSuppressed[code] = true;
        }
        if (sIgnoreHeldPads)
            pressed = false;
    }
    if (pressed)
        sLastPad = pad;
    sPadValue[pad][code - INPUT_PAD_BUTTON] = value;
    if (value < INPUT_HELD_FROM)
        sPadSuppressed[pad][code - INPUT_PAD_BUTTON] = false;
    for (i = 0; i < INPUT_PADS; i++)
        held = MAX(held, sPadValue[i][code - INPUT_PAD_BUTTON]);
    set_value(code, held, pressed);
}

void input_pad_disconnected(int pad)
{
    if (sCaptureDevice == pad + 1)
        sCaptured = 0;
    for (s32 i = sHoldCount - 1; i >= 0; i--)
        if (sHolds[i].device == pad + 1)
            sHolds[i] = sHolds[--sHoldCount];
}

int input_keyboard_player(void)
{
    bool playing = demo_is_playing();
    s32 player;

    if (!devices_split())
        return bots_is_bot(0) ? -1 : 0;

    for (player = 0; player < bots_count_humans(); player++)
        if (playing ? configfile_demo_uses_mouse(player) : (configPlayerDevice[player] == INPUT_DEVICE_KEYBOARD))
            return player;
    return -1;
}

float input_player_value(int player, int action)
{
    /* A title attract demo plays the game's recorded inputs. A live key can only stop it. */
    if (!gNotPlayback && (action < ACT_FIRST_MENU) && (action != ACT_PAUSE))
        return 0.0f;
    if (bot_driven(player, action))
        return bots_get_action_value(player, action);
    if (!devices_split())
        return (player == 0) ? bound_value(0, action, false) : 0.0f;
    return bound_value(player, action, true);
}

bool input_player_down(int player, int action)
{
    return input_player_value(player, action) >= INPUT_HELD_FROM;
}

bool input_player_pressed(int player, int action)
{
    return input_went_down(input_player_down(player, action), &sPlayerWasDown[player][action]);
}

bool input_went_down(bool down, bool *wasDown)
{
    bool pressed = down && !*wasDown;

    *wasDown = down;
    return pressed;
}

int input_game_action(int player, int slot)
{
    bool scoped = player_is_scoped(&gPlayer[player]);
    bool acting = !wheel_is_open(player);

    switch (slot)
    {
    case GAME_ACTION_JUMP:
        return acting && input_player_down(player, ACT_JUMP);
    case GAME_ACTION_FIRE:
        return acting && !wheel_holds_fire(player) && !computer_is_open(player) && input_player_down(player, ACT_FIRE);
    case GAME_ACTION_PREV_WEAPON:
        return acting && !scoped && input_player_down(player, ACT_PREV_WEAPON);
    case GAME_ACTION_NEXT_WEAPON:
        return acting && !scoped && input_player_down(player, ACT_NEXT_WEAPON);
    case GAME_ACTION_PREV_ITEM:
        return acting && input_player_down(player, ACT_PREV_ITEM);
    case GAME_ACTION_NEXT_ITEM:
        return acting && input_player_down(player, ACT_NEXT_ITEM);
    case GAME_ACTION_USE:
        return acting && input_player_down(player, ACT_USE);
    case GAME_ACTION_USE_ITEM:
        return !wheel_holds_item(player) && input_player_down(player, ACT_USE_ITEM);
    case GAME_ACTION_FORWARD:
        return is_moving(player, ACT_MOVE_FORWARD);
    case GAME_ACTION_BACK:
        return is_moving(player, ACT_MOVE_BACK);
    case GAME_ACTION_STRAFE_LEFT:
        return is_moving(player, ACT_STRAFE_LEFT);
    case GAME_ACTION_STRAFE_RIGHT:
        return is_moving(player, ACT_STRAFE_RIGHT);
    default:
        return 0;
    }
}

bool input_take_activity(int player)
{
    bool mouse = (player == input_keyboard_player()) && mouselook_take_moved();
    s32 i;

    for (i = 0; i < ACT_FIRST_MENU; i++)
    {
        if (input_player_value(player, i) > 0.0f)
            return true;
    }
    return mouse;
}

void input_prompt_text(char *out, int size, const char *text)
{
    const struct {
        const char *token;
        s32 action;
    } inputs[] = {
        { "{confirm}", ACT_MENU_CONFIRM },
        { "{back}", ACT_MENU_BACK },
        { "{start}", sUsingPad ? ACT_PAUSE : ACT_MENU_CONFIRM },
        { "{use}", ACT_USE },
        { "{jump}", ACT_JUMP },
        { "{forward}", ACT_MOVE_FORWARD },
        { "{fire}", ACT_FIRE },
        { "{crouch}", configManualCrouch ? ACT_CROUCH : ACT_USE },
        { "{duck}", configManualCrouch ? ACT_CROUCH : ACT_USE },
    };
    s32 length = 0;
    s32 i;

    while ((*text != 0) && (length < size - 1))
    {
        s32 action;
        InputCode code;

        for (i = 0; i < ARRAY_COUNT(inputs); i++)
            if (strncmp(text, inputs[i].token, strlen(inputs[i].token)) == 0)
                break;

        if (i == ARRAY_COUNT(inputs))
        {
            out[length++] = *text++;
            continue;
        }
        action = inputs[i].action;
        if ((action < ACT_FIRST_MENU) && (action != ACT_PAUSE))
        {
            code = input_player_prompt(gPlayerNum, action);
            /* The cart also accepts Use when Crouch is unbound. */
            if (!code && !strcmp(inputs[i].token, "{duck}"))
                code = input_player_prompt(gPlayerNum, ACT_USE);
        }
        else
            code = input_prompt_code(action);
        if ((code & INPUT_HOLD) && (length >= 6) && !memcmp(&out[length - 6], "PRESS ", 6))
            length -= 6;
        length += snprintf(&out[length], size - length, "%s", code ? input_code_label(code) : "UNBOUND");
        length = MIN(length, size - 1);
        text += strlen(inputs[i].token);
    }
    out[length] = 0;
}

void input_prompt_live(char *out, int size, const char *text)
{
    sLive.out = out;
    sLive.size = size;
    sLive.text = text;
    input_prompt_text(out, size, text);
}

const char *input_respawn_prompt(int player)
{
    InputCode code = input_player_prompt(player, ACT_MENU_CONFIRM);

    if (code == 0)
        return "";
    snprintf(sRespawnPrompt, sizeof(sRespawnPrompt), "%s%s", (code & INPUT_HOLD) ? "" : "PRESS ",
             input_code_label(code));
    return sRespawnPrompt;
}

void input_rumble(int player, float low, float high, int milliseconds)
{
    s32 pad = -1;

    if (bots_is_bot(player))
        return;
    if (devices_split())
        pad = (s32)configPlayerDevice[player] - 1;
    else if (sUsingPad && (player == 0))
        pad = sLastPad;

    if ((pad >= 0) && (pad < INPUT_PADS))
        input_pad_rumble(pad, low, high, milliseconds);
}

void input_frame(void)
{
    bool inMenu = is_in_menu();
    s32 i;

    input_update_holds(true);

    for (i = INPUT_WHEEL_UP; i <= INPUT_WHEEL_DOWN; i++)
    {
        if ((sPulses[i] > 0) && !sWheelGap[i - INPUT_WHEEL_UP])
        {
            sPulses[i]--;
            sValue[i] = 1.0f;
            sWheelGap[i - INPUT_WHEEL_UP] = true;
        }
        else
        {
            sValue[i] = 0.0f;
            sSuppressed[i] = false;
            sWheelGap[i - INPUT_WHEEL_UP] = false;
        }
    }

    /* A device reassignment takes effect in play. Keep the pad that opened the pause menu. */
    if (!inMenu || (gGameState != GAME_STATE_PLAY))
        sPauseDevice = -1;
    else if ((sPauseDevice < 0) && devices_split())
        sPauseDevice = configPlayerDevice[gMenuPad];
    sPausePadMissing = (sPauseDevice > 0) && (input_pad_name(sPauseDevice - 1) == NULL);

    if (inMenu != sMenuContext)
    {
        sMenuContext = inMenu;
        input_suppress_held();
    }
}

void input_menu_tick(void)
{
    s32 player;

    for (player = 0; player < MAXPLAYERS; player++)
    {
        MenuPresses held = held_menu_presses(player);

        sMenuWaiting[player] |= held & ~sMenuHeld[player];
        sMenuWaiting[player] &= ~(sMenuHeld[player] & ~held);
        sMenuHeld[player] = held;
    }
}

MenuPresses input_menu_waiting(int player)
{
    return sMenuWaiting[player];
}

void input_menu_take(int player, MenuPresses presses)
{
    sMenuWaiting[player] &= ~presses;
}

void input_menu_give(int player, MenuPresses presses)
{
    sMenuWaiting[player] |= presses;
}

/* The arrow keys share the look actions, but controller sensitivity and inversion must leave them alone. */
static bool is_pad_looking(s32 player)
{
    f32 pad = 0.0f, keys = 0.0f;
    s32 action, slot;

    if (!gNotPlayback || (player >= bots_count_humans()))
        return false;
    for (action = ACT_TURN_LEFT; action <= ACT_LOOK_DOWN; action++)
        for (slot = 0; slot < BINDING_SLOTS; slot++)
        {
            InputCode code = configBinding[action][slot];
            f32 value = code_value(player, code, devices_split());

            if (is_pad_code(code))
                pad = MAX(pad, value);
            else
                keys = MAX(keys, value);
        }
    return pad > keys;
}

void input_update_look(int player)
{
    sPadLook[player] = demo_filter_pad_look(player, is_pad_looking(player));
}

/* the game reads a player's start press several times in a tick and expects one answer */
void input_tick_player(int player)
{
    sStartDown[player] = is_start_down(player);
    input_update_look(player);
}

bool input_start_down(int player)
{
    return sStartDown[player];
}

s16 input_turn_axis(int player)
{
    if (is_choosing_character(player))
        return steering(player, ACT_MENU_RIGHT, ACT_MENU_LEFT);
    if (is_in_menu() || wheel_is_open(player))
        return 0;
    return steering(player, ACT_TURN_RIGHT, ACT_TURN_LEFT);
}

s16 input_look_axis(int player)
{
    if (is_choosing_character(player) || is_in_menu() || wheel_is_open(player))
        return 0;
    return steering(player, ACT_LOOK_DOWN, ACT_LOOK_UP);
}

float input_turn_scale(int player)
{
    return sPadLook[player] ? configPadSensitivityX / 100.0f : 1.0f;
}

float input_look_scale(int player)
{
    f32 scale = sPadLook[player] ? configPadSensitivityY / 100.0f : 1.0f;

    return (sPadLook[player] && configPadInvertY) ? -scale : scale;
}
