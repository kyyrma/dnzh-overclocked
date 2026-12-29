#ifndef MENUKIT_H
#define MENUKIT_H

#include <stdbool.h>
#include "common.h"
#include "image.h"
#include "input.h"

#define MENUKIT_TILE_COLUMNS   4
#define MENUKIT_AMOUNT_LENGTH  24
#define MENUKIT_CURSOR_SIZE    12.0f
#define MENUKIT_PICTURE_SIZE   9.0f
#define MENUKIT_BUTTONS_MAX    5
#define MENUKIT_BUTTON_ACTIONS 2
#define MENUKIT_NO_ACTION      -1
#define MENUKIT_TITLE_ROWS     1
#define MENUKIT_NO_ROW         -1
#define MENUKIT_NO_BUTTON      -1

#define MENUKIT_ICON_GAP      1.0f
#define MENUKIT_ICON_TEXT_GAP 3.0f
#define MENUKIT_BUTTON_GAP    14.0f

typedef void (*MenuStage)(s32 shown, Mtx *window, f32 aspect);
typedef const Picture *(*MenuGallery)(s32 shown);

typedef enum {
    MENU_SINGLE,
    MENU_COLLAPSED,
    MENU_EXPANDED,
} MenuBranch;

enum { MENU_BRANCH_ARROW, MENU_BRANCH_SWITCH };
enum { MENU_ARROW_LEFT, MENU_ARROW_RIGHT, MENU_ARROW_DOWN };

typedef struct MenuButton {
    s32 actions[MENUKIT_BUTTON_ACTIONS];
    const char *text;
    s32 id;
    f32 filled;
    /* Reserve the wider label for a changing hint. MENUKIT_NO_BUTTON keeps the slot empty. */
    const char *reserve;
    /* When both the keys and the label can change, reserve the larger complete hint. */
    const struct MenuButton *alternate;
} MenuButton;

typedef struct {
    s32 row;
    bool pressed, back;
    bool onSlider;
    s32 cell;
    s32 tile;
    s32 button; /* the id of the button under the pointer, or MENUKIT_NO_BUTTON */
    f32 fraction;
    f32 dragX, dragY;
} MenuPointer;

typedef struct {
    bool holding, spent;
    u32 since;
} MenuHold;

typedef struct {
    const MenuPointer *pointer;
    s32 clicked;
    s32 pageStep;
    bool confirmed, declined;
    bool cleared;
} MenuInput;

/* Add the header and any column headings, bracket the body with list_begin/list_end,
   then add fixed actions and the footer. Status and previews never consume a cursor row.
   Keep row labels and values valid until menukit_end returns. Slider amounts are copied. */
void menukit_begin(s32 cursor, f32 flip, u8 glow);
/* Call after menukit_begin. */
void menukit_draw_version(void);
void menukit_use_compact_text(void);
void menukit_add_header(const char *label);
void menukit_add_section(const char *label);
void menukit_add_action(const char *label, bool disabled);
void menukit_add_choice(const char *label, const char *value, bool disabled);
/* Steppers share a fixed value column. The pointer cell identifies the clicked arrow. */
void menukit_add_stepper(const char *label, const char *value, const char *reserve);
void menukit_add_toggle(const char *label, bool on, bool disabled);
void menukit_add_slider(const char *label, f32 fraction, const char *amount, bool disabled);
/* The number is the knob, between the arrows of a stepper. Its width is reserved for the most it can show. */
void menukit_add_numbered_slider(const char *label, f32 fraction, s32 number, s32 most, bool disabled);
void menukit_add_picture(const char *label, const Picture *picture, bool disabled);
void menukit_add_keys(const char *label, const char **cells, s32 cell, bool listening);
void menukit_add_line(const char *text);
void menukit_add_fact(const char *name, const char *value);
void menukit_add_item(const char *label, bool disabled);
void menukit_add_numbered_item(s32 id, const char *label);
void menukit_add_ticked(const char *label, bool on, MenuBranch branch, s32 depth, bool disabled);
void menukit_add_field(const char *text);
bool menukit_item_fits(const char *label);
void menukit_show_side(const Picture *picture, bool changed, const char *const *lines, s32 count);
void menukit_show_stage(MenuStage stage, const char *const *lines, s32 count);
void menukit_show_preview(MenuStage stage, const Picture *picture, const char *const *lines, s32 count);
void menukit_show_scene(MenuStage stage, const char *const *lines, s32 count);
void menukit_show_picture(const Picture *picture, const char *const *lines, s32 count);
void menukit_add_tiles(MenuStage stage, const char *const *labels, s32 count, s32 chosen);
void menukit_add_gallery(MenuGallery gallery, const char *const *labels, s32 count, s32 chosen);
s32 menukit_add_buttons(const MenuButton *buttons, s32 count);
void menukit_list_begin(void);
void menukit_list_end(void);
void menukit_set_status(const char *text);
void menukit_set_cursor_picture(const Picture *picture);
const MenuPointer *menukit_read_pointer(void);
MenuInput menukit_read_input(MenuPresses pressed);
/* true on the frame the action, or a click on the button, has been held long enough */
bool menukit_hold(MenuHold *hold, const MenuPointer *pointer, s32 action, s32 button, bool allowed);
f32 menukit_get_held(const MenuHold *hold);
s32 menukit_wrap(s32 at, s32 count, s32 by);
s32 menukit_vertical_step(MenuPresses pressed);
s32 menukit_horizontal_step(MenuPresses pressed);
void menukit_set_pointer_visible(bool visible);
/* After free scrolling, the first action on an unseen selection brings it back into view. */
bool menukit_reveal_cursor(void);
/* Keep the target visible while a binding, name or confirmation consumes input. */
void menukit_focus_cursor(void);
void menukit_reset_scroll(void);
void menukit_end(void);

#endif
