#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#else
#include <ultra64.h>
#endif

#define INPUT_MOUSE_BUTTON 0x200
#define INPUT_WHEEL_UP     0x210
#define INPUT_WHEEL_DOWN   0x211
#define INPUT_PAD_BUTTON   0x300
#define INPUT_PAD_AXIS     0x400
#define INPUT_CODE_COUNT   0x440
#define INPUT_HOLD         0x800u
#define INPUT_PADS         4
#define INPUT_DEVICE_KEYBOARD 0
#define INPUT_HELD_FROM    0.5f

#define PAD_AXIS_NEG(axis) (INPUT_PAD_AXIS + (axis) * 2)
#define PAD_AXIS_POS(axis) (INPUT_PAD_AXIS + (axis) * 2 + 1)

typedef unsigned int InputCode;

/* A press waits until a menu consumes it or the player releases the button. */
enum {
    MENU_PRESS_UP = 1 << 0,
    MENU_PRESS_DOWN = 1 << 1,
    MENU_PRESS_LEFT = 1 << 2,
    MENU_PRESS_RIGHT = 1 << 3,
    MENU_PRESS_CONFIRM = 1 << 4,
    MENU_PRESS_BACK = 1 << 5,
    MENU_PRESS_PAUSE = 1 << 6,
    MENU_PRESS_ALL = (1 << 7) - 1,
};

typedef unsigned char MenuPresses;

enum {
    KEY_ESC = 0x001,
    KEY_1 = 0x002,
    KEY_2 = 0x003,
    KEY_3 = 0x004,
    KEY_4 = 0x005,
    KEY_5 = 0x006,
    KEY_6 = 0x007,
    KEY_7 = 0x008,
    KEY_8 = 0x009,
    KEY_9 = 0x00A,
    KEY_0 = 0x00B,
    KEY_MINUS = 0x00C,
    KEY_EQUALS = 0x00D,
    KEY_BACKSPACE = 0x00E,
    KEY_TAB = 0x00F,
    KEY_Q = 0x010,
    KEY_W = 0x011,
    KEY_E = 0x012,
    KEY_R = 0x013,
    KEY_T = 0x014,
    KEY_Y = 0x015,
    KEY_U = 0x016,
    KEY_I = 0x017,
    KEY_O = 0x018,
    KEY_P = 0x019,
    KEY_LBRACKET = 0x01A,
    KEY_RBRACKET = 0x01B,
    KEY_ENTER = 0x01C,
    KEY_LCTRL = 0x01D,
    KEY_A = 0x01E,
    KEY_S = 0x01F,
    KEY_D = 0x020,
    KEY_F = 0x021,
    KEY_G = 0x022,
    KEY_H = 0x023,
    KEY_J = 0x024,
    KEY_K = 0x025,
    KEY_L = 0x026,
    KEY_SEMICOLON = 0x027,
    KEY_APOSTROPHE = 0x028,
    KEY_TILDE = 0x029,
    KEY_LSHIFT = 0x02A,
    KEY_BACKSLASH = 0x02B,
    KEY_Z = 0x02C,
    KEY_X = 0x02D,
    KEY_C = 0x02E,
    KEY_V = 0x02F,
    KEY_B = 0x030,
    KEY_N = 0x031,
    KEY_M = 0x032,
    KEY_COMMA = 0x033,
    KEY_PERIOD = 0x034,
    KEY_SLASH = 0x035,
    KEY_RSHIFT = 0x036,
    KEY_LALT = 0x038,
    KEY_SPACE = 0x039,
    KEY_CAPSLOCK = 0x03A,
    KEY_F1 = 0x03B,
    KEY_F2 = 0x03C,
    KEY_F3 = 0x03D,
    KEY_F4 = 0x03E,
    KEY_F5 = 0x03F,
    KEY_F6 = 0x040,
    KEY_F7 = 0x041,
    KEY_F8 = 0x042,
    KEY_F9 = 0x043,
    KEY_F10 = 0x044,
    KEY_F11 = 0x057,
    KEY_F12 = 0x058,
    KEY_RCTRL = 0x11D,
    KEY_RALT = 0x138,
    KEY_HOME = 0x147,
    KEY_UP = 0x148,
    KEY_PAGE_UP = 0x149,
    KEY_LEFT = 0x14B,
    KEY_RIGHT = 0x14D,
    KEY_END = 0x14F,
    KEY_DOWN = 0x150,
    KEY_PAGE_DOWN = 0x151,
    KEY_INSERT = 0x152,
    KEY_DELETE = 0x153,

    MOUSE_LEFT = INPUT_MOUSE_BUTTON,
    MOUSE_RIGHT,
    MOUSE_MIDDLE,
    MOUSE_4,
    MOUSE_5,

    PAD_A = INPUT_PAD_BUTTON,
    PAD_B,
    PAD_X,
    PAD_Y,
    PAD_BACK,
    PAD_GUIDE,
    PAD_START,
    PAD_LSTICK,
    PAD_RSTICK,
    PAD_LB,
    PAD_RB,
    PAD_UP,
    PAD_DOWN,
    PAD_LEFT,
    PAD_RIGHT,

    PAD_LSTICK_LEFT = PAD_AXIS_NEG(0),
    PAD_LSTICK_RIGHT,
    PAD_LSTICK_UP,
    PAD_LSTICK_DOWN,
    PAD_RSTICK_LEFT,
    PAD_RSTICK_RIGHT,
    PAD_RSTICK_UP,
    PAD_RSTICK_DOWN,
    PAD_LT = PAD_AXIS_POS(4),
    PAD_RT = PAD_AXIS_POS(5),
};

/* Demos store the ACT_ number as a byte. Check tools/demo_actions.cpp before changing the order.
   The group keys are indexed from WEAPON_GROUP_1 through WEAPON_GROUP_0. */
/* clang-format off */
#define INPUT_ACTIONS(X) \
    X(MOVE_FORWARD,     move_forward,     "Move forward",      KEY_W,         0,          PAD_LSTICK_UP) \
    X(MOVE_BACK,        move_back,        "Move back",         KEY_S,         0,          PAD_LSTICK_DOWN) \
    X(STRAFE_LEFT,      strafe_left,      "Strafe left",       KEY_A,         0,          PAD_LSTICK_LEFT) \
    X(STRAFE_RIGHT,     strafe_right,     "Strafe right",      KEY_D,         0,          PAD_LSTICK_RIGHT) \
    X(TURN_LEFT,        turn_left,        "Turn left",         KEY_LEFT,      0,          PAD_RSTICK_LEFT) \
    X(TURN_RIGHT,       turn_right,       "Turn right",        KEY_RIGHT,     0,          PAD_RSTICK_RIGHT) \
    X(LOOK_UP,          look_up,          "Look up",           KEY_UP,        0,          PAD_RSTICK_UP) \
    X(LOOK_DOWN,        look_down,        "Look down",         KEY_DOWN,      0,          PAD_RSTICK_DOWN) \
    X(JUMP,             jump,             "Jump",              KEY_SPACE,     0,          PAD_A) \
    X(CROUCH,           crouch,           "Crouch",            KEY_C,         0,          PAD_B) \
    X(WALK,             walk,             "Walk",              KEY_LCTRL,     0,          0) \
    X(FIRE,             fire,             "Fire",              MOUSE_LEFT,    0,          PAD_RT) \
    X(ALT_FIRE,         alt_fire,         "Alt fire",          MOUSE_RIGHT,   0,          PAD_LT) \
    X(USE,              use,              "Use",               KEY_E,         0,          PAD_X) \
    X(USE_ITEM,         use_item,         "Use item",          KEY_F,         0,          PAD_Y) \
    X(KICK,             kick,             "Quick melee",       KEY_R,         0,          PAD_RSTICK) \
    X(NEXT_WEAPON,      next_weapon,      "Next weapon",       INPUT_WHEEL_DOWN, 0,       PAD_RIGHT) \
    X(PREV_WEAPON,      prev_weapon,      "Previous weapon",   INPUT_WHEEL_UP,   0,       PAD_LEFT) \
    X(WEAPON_GROUP_1,   weapon_group_1,   "Weapon group 1",    KEY_1,         0,          0) \
    X(WEAPON_GROUP_2,   weapon_group_2,   "Weapon group 2",    KEY_2,         0,          0) \
    X(WEAPON_GROUP_3,   weapon_group_3,   "Weapon group 3",    KEY_3,         0,          0) \
    X(WEAPON_GROUP_4,   weapon_group_4,   "Weapon group 4",    KEY_4,         0,          0) \
    X(WEAPON_GROUP_5,   weapon_group_5,   "Weapon group 5",    KEY_5,         0,          0) \
    X(WEAPON_GROUP_6,   weapon_group_6,   "Weapon group 6",    KEY_6,         0,          0) \
    X(WEAPON_GROUP_7,   weapon_group_7,   "Weapon group 7",    KEY_7,         0,          0) \
    X(WEAPON_GROUP_8,   weapon_group_8,   "Weapon group 8",    KEY_8,         0,          0) \
    X(WEAPON_GROUP_9,   weapon_group_9,   "Weapon group 9",    KEY_9,         0,          0) \
    X(WEAPON_GROUP_0,   weapon_group_0,   "Weapon group 0",    KEY_0,         0,          0) \
    X(WEAPON_FISTS,     weapon_fists,     "Fists",             KEY_H,         0,          0) \
    X(LAST_WEAPON,      last_weapon,      "Last weapon",       0,             0,          PAD_RB) \
    X(NEXT_ITEM,        next_item,        "Next item",         KEY_RBRACKET,  0,          PAD_UP) \
    X(PREV_ITEM,        prev_item,        "Previous item",     KEY_LBRACKET,  0,          PAD_DOWN) \
    X(ZOOM_IN,          zoom_in,          "Zoom in",           INPUT_WHEEL_UP,   0,       PAD_UP) \
    X(ZOOM_OUT,         zoom_out,         "Zoom out",          INPUT_WHEEL_DOWN, 0,       PAD_DOWN) \
    X(TOGGLE_MOUSELOOK, toggle_mouselook, "Toggle mouselook",  KEY_K,        0,          0) \
    X(TOGGLE_VIEW,      toggle_view,      "Toggle view",       KEY_V,         0,          PAD_LSTICK) \
    X(SKIP_CUTSCENE,    skip_cutscene,    "Skip cutscene",     KEY_ENTER,     0,          PAD_START) \
    X(WEAPON_WHEEL,     weapon_wheel,     "Weapon wheel",      KEY_Q,         0,          INPUT_HOLD | PAD_RB) \
    X(ITEM_WHEEL,       item_wheel,       "Item wheel",        KEY_TAB,       0,          PAD_LB) \
    X(NIGHT_VISION,     night_vision,     "Night vision",      KEY_N,         0,          0) \
    X(MEDKIT,           medkit,           "Medkit",            KEY_G,         0,          0) \
    X(GAS_MASK,         gas_mask,         "Gas mask",          KEY_B,         0,          0) \
    X(VITAMIN_X,        vitamin_x,        "Vitamin X",         KEY_X,         0,          0) \
    X(QUICK_SAVE,       quick_save,       "Quicksave",         KEY_F5,        0,          INPUT_HOLD | PAD_START) \
    X(QUICK_LOAD,       quick_load,       "Quickload",         KEY_F9,        0,          0) \
    X(VANILLA_SWITCH,   vanilla_switch,   "Vanilla mode",      KEY_F10,       0,          0) \
    X(MAP,              map,              "Overhead map",      KEY_M,         0,          0) \
    X(OBJECTIVES,       objectives,       "Next objectives",   KEY_O,         0,          INPUT_HOLD | PAD_BACK) \
    X(COMPUTER,         computer,         "Computer",          KEY_F1,        0,          PAD_BACK) \
    X(PHOTO,            photo,            "Photo mode",        KEY_P,         0,          0) \
    X(STOP_DEMO,        stop_demo,        "Stop demo",         KEY_F8,        0,          0) \
    X(PAUSE,            pause,            "Pause",             KEY_ESC,       0,          PAD_START) \
    X(MENU_UP,          menu_up,          "Menu up",           KEY_UP,        KEY_W,      PAD_UP) \
    X(MENU_DOWN,        menu_down,        "Menu down",         KEY_DOWN,      KEY_S,      PAD_DOWN) \
    X(MENU_LEFT,        menu_left,        "Menu left",         KEY_LEFT,      KEY_A,      PAD_LEFT) \
    X(MENU_RIGHT,       menu_right,       "Menu right",        KEY_RIGHT,     KEY_D,      PAD_RIGHT) \
    X(MENU_ALT_SELECT,  menu_alt_select,  "Menu alt action",   KEY_P,         0,          PAD_Y) \
    X(MENU_CONFIRM,     menu_confirm,     "Confirm",           KEY_ENTER,     KEY_SPACE,  PAD_A) \
    X(MENU_BACK,        menu_back,        "Back",              KEY_ESC,       KEY_BACKSPACE, PAD_B) \
    X(MENU_CLICK,       menu_click,       "Click",             MOUSE_LEFT,    0,          0) \
    X(MENU_CLICK_BACK,  menu_click_back,  "Click back",        MOUSE_RIGHT,   0,          0) \
    X(MENU_CLEAR,       menu_clear,       "Clear binding",     KEY_DELETE,    0,          PAD_X) \
    X(MENU_SCROLL_UP,   menu_scroll_up,   "Scroll up",         INPUT_WHEEL_UP,   0,       0) \
    X(MENU_SCROLL_DOWN, menu_scroll_down, "Scroll down",       INPUT_WHEEL_DOWN, 0,       0) \
    X(MENU_TURN_LEFT,   menu_turn_left,   "Turn model left",   0,             0,          PAD_RSTICK_LEFT) \
    X(MENU_TURN_RIGHT,  menu_turn_right,  "Turn model right",  0,             0,          PAD_RSTICK_RIGHT) \
    X(MENU_TILT_UP,     menu_tilt_up,     "Tilt model up",     0,             0,          PAD_RSTICK_UP) \
    X(MENU_TILT_DOWN,   menu_tilt_down,   "Tilt model down",   0,             0,          PAD_RSTICK_DOWN) \
    X(MENU_EXPORT,      menu_export,      "Export",            KEY_E,         0,          PAD_BACK) \
    X(MENU_HIGHER,      menu_higher,      "Raise pack",        KEY_PAGE_UP,   0,          PAD_LB) \
    X(MENU_LOWER,       menu_lower,       "Lower pack",        KEY_PAGE_DOWN, 0,          PAD_RB) \
    X(TOGGLE_HUD,       toggle_hud,       "Toggle HUD",        0,             0,          0)
/* clang-format on */

enum {
#define X(id, cfg, label, b1, b2, b3) ACT_##id,
    INPUT_ACTIONS(X)
#undef X
        ACT_COUNT
};

#define ACT_FIRST_MENU     ACT_MENU_UP
#define ACT_REBINDABLE_END ACT_MENU_CONFIRM

enum {
    BINDING_KEY_SLOT,
    BINDING_ALT_SLOT,
    BINDING_PAD_SLOT,
    BINDING_SLOTS,
};
extern InputCode configBinding[ACT_COUNT][BINDING_SLOTS];
extern const InputCode gInputDefaultBinding[ACT_COUNT][BINDING_SLOTS];
extern const char *const gInputActionLabel[ACT_COUNT];

void input_set(InputCode code, float value);
void input_pulse(InputCode code, unsigned int count);
void input_release_all(void);
void input_set_blocked(bool blocked);

bool input_action_available(int action);
bool input_action_editable(int action);
bool input_can_hold(InputCode code);
bool input_is_bound(int action, InputCode code);
int input_bind(int action, int slot, InputCode code);
void input_bind_alone(int action, int slot, InputCode code);
void input_capture_begin(void);
void input_capture_end(void);
void input_suppress_held(void);
void input_finish_character_select(int player);
const char *input_code_label(InputCode code);
InputCode input_prompt_for_device(int action, bool pad);
InputCode input_prompt_code(int action);
InputCode input_player_prompt(int player, int action);
bool input_using_pad(void);
InputCode input_capture_preview(void);
InputCode input_capture_poll(void);
InputCode input_capture_binding(int slot);
void input_typing_begin(void);
void input_typing_end(void);
void input_type_text(const char *text);
bool input_take_typed(char *out, int size);

float input_action_value(int action);
bool input_action_down(int action);
bool input_action_pressed(int action);
int input_take_turns(int action);
void input_set_pad(int pad, InputCode code, float value);
const char *input_pad_name(int pad);
void input_poll_pads(void);
void input_pad_disconnected(int pad);
void input_update_holds(bool tick);
int input_keyboard_player(void);
void input_pad_rumble(int pad, float low, float high, int milliseconds);
float input_player_value(int player, int action);
bool input_player_down(int player, int action);
bool input_player_pressed(int player, int action);
bool input_went_down(bool down, bool *wasDown);
int input_game_action(int player, int slot);
bool input_take_activity(int player);
void input_prompt_text(char *out, int size, const char *text);
/* Device changes refresh the last live prompt. Keep both out and text valid until the next call. */
void input_prompt_live(char *out, int size, const char *text);
const char *input_respawn_prompt(int player);
/* Strengths from 0 to 1 for the low- and high-frequency motors. */
void input_rumble(int player, float low, float high, int milliseconds);
void input_frame(void);
void input_menu_tick(void);
MenuPresses input_menu_waiting(int player);
void input_menu_take(int player, MenuPresses presses);
void input_menu_give(int player, MenuPresses presses);
void input_tick_player(int player);
bool input_start_down(int player);
short input_turn_axis(int player);
short input_look_axis(int player);
/* Controller sensitivity for the next two, sampled each tick and by Photo Mode each frame. */
void input_update_look(int player);
float input_turn_scale(int player);
/* Negative when the controller's Y-axis is inverted. */
float input_look_scale(int player);

#ifdef __cplusplus
}
#endif

#endif
