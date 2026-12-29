#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/7FCE0.h"

#include "configfile.h"
#include "draw2d.h"
#include "font.h"
#include "gamedefs.h"
#include "mathutil.h"
#include "mouse.h"
#include "prompts.h"
#include "window.h"
#include "menukit.h"
#include "oc_version.h"

#define VIEW_WIDTH    ((f32)SCREEN_WIDTH)
#define VIEW_HEIGHT   ((f32)SCREEN_HEIGHT)
#define VIEW_CENTRE   (VIEW_WIDTH / 2)
#define VIEW_TOP      14.0f
#define VIEW_BOTTOM   224.0f
#define HIDDEN_Y      -1000.0f
#define PLANE_SCALE   0.64f
#define OUTLINE       0.4f
#define SHADOW_OFFSET 0.7f
#define WINDOWS_MAX   32

#define FIRST_ROWS      64
#define ROW_LEFT        4.0f
#define ROW_RIGHT       316.0f
#define HEADER_CAP      12.0f
#define HEADER_STEP     26.0f
#define HEADER_LINE     18.0f
#define SECTION_GAP     8.0f
#define ROW_CAP         10.0f
#define ROW_STEP        16.0f
#define ACTION_TOP      66.0f
#define GROUP_GAP       6.0f
#define LETTER_CAP      11.0f
#define FOOTER_STEP     12.0f
#define FOOTER_GAP      4.0f
#define FITTED_LENGTH   64
#define ELLIPSIS        "..."
#define COMPACT_WIDTH   0.8f

#define KEYS_STEP       8.0f
#define FACT_HALF_WIDTH 76.0f
#define KEYS_LABEL_X    6.0f
#define KEYS_CELL_WIDTH 56.0f

#define SCROLLBAR_X     316.0f
#define SCROLLBAR_WIDTH 2.0f
#define WHEEL_STEP      (3 * KEYS_STEP)

#define DENSE_SCALE       0.6f
#define SETTING_STEP      10.0f
#define DENSE_PICTURE     7.2f
#define DENSE_GAP         12.0f
#define VALUE_DIGITS      13
#define TABLE_DIGITS      27
#define DENSE_INDENT      10.0f
#define DENSE_SECTION_GAP 4.0f

#define SLIDER_WIDTH  42.0f
#define SLIDER_HEIGHT 3.0f
#define SLIDER_COLOUR_BANDS 18
#define SLIDER_REACH  4.0f
#define AMOUNT_GAP    6.0f
#define KNOB_WIDTH    4.0f
#define KNOB_HEIGHT   10.0f
#define SWITCH_BALL   6.5f
#define SWITCH_WIDTH  24.0f
#define SWITCH_HEIGHT 6.0f

#define DENSE_SLIDER_HEIGHT (SLIDER_HEIGHT * DENSE_SCALE)
#define DENSE_KNOB_WIDTH    (KNOB_WIDTH * DENSE_SCALE)
#define DENSE_KNOB_HEIGHT   (KNOB_HEIGHT * DENSE_SCALE)
#define DENSE_SWITCH_WIDTH  (SWITCH_WIDTH * DENSE_SCALE)
#define DENSE_SWITCH_HEIGHT (SWITCH_HEIGHT * DENSE_SCALE)

#define ITEM_X        14.0f
#define ITEM_STEP     9.0f
#define BRANCH_ARROW  9.0f
#define BRANCH_INDENT text_width("A")
#define LIST_BAR_X    6.0f
#define FIELD_PADDING 2.0f
#define FIELD_INSET   0.5f
#define CARET_WIDTH   1.0f
#define CARET_HEIGHT  6.0f

#define SIDE_X       208.0f
#define SIDE_WIDTH   104.0f
#define SIDE_PICTURE (SIDE_WIDTH * 0.75f)
#define SIDE_GAP     8.0f
#define SIDE_LINES   8
#define LINE_ROWS    4
#define WRAP_LENGTH  160
#define MORE_LENGTH  24
#define LIST_BREAK   ", "

#define TILE_WIDTH  60.0f
#define TILE_HEIGHT (TILE_WIDTH * 0.75f)
#define TILE_GAP    8.0f
#define TILE_STEP   (TILE_HEIGHT + ITEM_STEP + 2.0f)

#define PIXEL_ICON_SIZE  8.0f
#define VECTOR_ICON_SIZE 9.0f
#define FILL_DROP        5.0f
#define FILL_HEIGHT      1.0f
#define HOLD_MS          1000

typedef enum {
    ROW_HEADER,
    ROW_ACTION,
    ROW_CHOICE,
    ROW_STEPPER,
    ROW_TOGGLE,
    ROW_SLIDER,
    ROW_NUMBERED_SLIDER,
    ROW_PICTURE,
    ROW_KEYS,
    ROW_LINE,
    ROW_BUTTONS,
    ROW_SECTION,
    ROW_ITEM,
    ROW_TICKED,
    ROW_FIELD,
    ROW_TILES,
} RowKind;

typedef struct {
    InputCode codes[MENUKIT_BUTTON_ACTIONS];
    bool back;
    s32 id;
    f32 filled;
    f32 left, width, middle;
} Button;

typedef struct {
    RowKind kind;
    bool disabled;
    const char *label;
    const char *value;
    const char *reserve;
    char amount[MENUKIT_AMOUNT_LENGTH];
    f32 fraction;
    f32 knobWidth;
    /* a switch that is on, or a row of keys that is waiting for a press */
    bool on;
    MenuBranch branch;
    s32 depth;
    const Picture *picture;
    f32 middle; /* within the layout block */
    f32 height;
    /* Pointer input runs before the rows are rebuilt, so it tests shownAt from the last draw. */
    f32 shownAt;
    const char *cells[MENUKIT_BUTTONS_MAX];
    Button buttons[MENUKIT_BUTTONS_MAX];
    s32 cell;
    s32 count;
    s32 first;
} Row;

typedef struct {
    s32 left, top, right, bottom;
} Quad;

typedef struct {
    char text[WRAP_LENGTH];
    bool first;
} SideRow;

static const Color sHeaderColour = { 32, 255, 32 };
static const Color sIdleColour = { 140, 140, 165 };
static const Color sDisabledColour = { 108, 108, 125 };
static const Color sValueColour = { 0, 200, 200 };
static const Color sTrackColour = { 60, 60, 75 };
static const Color sSwitchOffColour = { 120, 120, 120 };
static const Color sHoverColour = { 38, 38, 48 };
static const Color sOutlineColour = { 0, 0, 0 };
static const Color sPictureColour = { 255, 0, 0 };
static const Color sSmallColour = { 190, 190, 190 };
static const Color sWhiteColour = { 255, 255, 255 };

static const f32 sCellX[BINDING_SLOTS] = { 138.0f, 198.0f, 258.0f };

static Row *sRows;
static s32 sRowCount, sRowRoom;
static struct {
    bool shown, changed, wide, preview;
    const Picture *picture;
    MenuStage stage;
    const char *lines[SIDE_LINES];
    s32 count;
} sSide;
static SideRow sWrapped[SIDE_LINES];
static struct {
    MenuStage stage;
    MenuGallery gallery;
    const char *const *labels;
    s32 chosen;
} sTiles;
static Mtx sWindows[WINDOWS_MAX];
static s32 sWindowCount;
static char sFitted[FITTED_LENGTH];
static s32 sCursor;
/* how wide the screen is drawn while the game's menu turns over, from 0 when edge on to 1 when it faces the player */
static f32 sFlip;
static f32 sTextScale = 1.0f;
static u8 sGlow;
static const char *sStatus;
static const Picture *sCursorPicture;
static MenuPointer sPointer = { MENUKIT_NO_ROW };
static f32 sPointerX, sPointerY;
static bool sPointerShown, sTurningStage, sScrolling;
static s32 sDraggedSlider = MENUKIT_NO_ROW;
static f32 sSliderGrab;
static struct {
    bool shown;
    f32 left, top, right, bottom;
} sStage;
static s32 sListFirst, sListEnd;
static struct {
    s32 first, end;
    f32 top, bottom;
} sShownList;
static bool sSettings;
static f32 sDenseLabelX, sDenseValueX, sDenseValueWidth;
static s32 sShownCursor = MENUKIT_NO_ROW;
static s32 sHovered = MENUKIT_NO_ROW;
static s32 sHoveredCell = -1;
static f32 sScroll;
static struct {
    bool shown;
    f32 x, top, view, list, middle, grab;
} sBar;

static f32 unit_x(void)
{
    return gScreenWidth / VIEW_WIDTH;
}

static f32 unit_y(void)
{
    return gScreenHeight / VIEW_HEIGHT;
}

static f32 native_x(f32 x)
{
    return x * unit_x();
}

static f32 native_y(f32 y)
{
    return y * unit_y();
}

static void set_colour(Color colour)
{
    gDPSetPrimColor(gpDisplayList++, 0, 0, colour.r, colour.g, colour.b, 0xFF);
}

static void set_draw_modes(void)
{
    gDPPipeSync(gpDisplayList++);
    gDPSetCycleType(gpDisplayList++, G_CYC_1CYCLE);
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetTexturePersp(gpDisplayList++, G_TP_NONE);
}

static f32 text_width(const char *text)
{
    return font_screen_text_width(text) * sTextScale;
}

static void draw_small_scaled(const char *string, f32 x, f32 middle, FontAlign align, Color colour, f32 scaleX)
{
    if ((string == NULL) || (string[0] == 0))
        return;

    font_draw_screen_text(x, middle, string, align, scaleX * sTextScale, colour.r, colour.g, colour.b, (u8)(255 * sFlip));
    set_draw_modes();
}

static void draw_small(const char *string, f32 x, f32 middle, FontAlign align, Color colour)
{
    draw_small_scaled(string, x, middle, align, colour, 1.0f);
}

static void draw_letters(const char *string, f32 x, f32 middle, f32 cap, FontAlign align, Color colour)
{
    Anchor before = draw2d_anchor(SIDE_FILL, RISE_MIDDLE);
    /* The 3D letter projection already accounts for wide screens. Fit its height on narrow ones. */
    f32 fit = MIN(1.0f, gfx_current_dimensions.aspect_ratio / (VIEW_WIDTH / VIEW_HEIGHT));

    gDPSetTexturePersp(gpDisplayList++, G_TP_PERSP);
    gDPSetTextureLUT(gpDisplayList++, G_TT_RGBA16);
    font_draw_menu_letters(string, (gScreenWidth / 2) + ((x - VIEW_CENTRE) * fit / PLANE_SCALE),
                           (VIEW_HEIGHT / 2) + ((middle - (VIEW_HEIGHT / 2)) * fit / PLANE_SCALE),
                           cap * fit / LETTER_CAP, align, colour.r, colour.g, colour.b, 0xFF);
    set_draw_modes();
    draw2d_restore(before);
}

static void draw_text(const char *string, f32 x, f32 middle, f32 cap, FontAlign align, Color colour)
{
    if ((string == NULL) || (string[0] == 0))
        return;

    if (configModernHud)
    {
        set_colour(colour);
        if (font_draw_menu(native_x(x), native_y(middle - (cap / 2)), cap * unit_x(), cap * unit_y(), sFlip,
                           string, align))
            return;
    }
    draw_letters(string, x, middle, cap, align, colour);
}

static Quad quad_of(f32 x, f32 y, f32 width, f32 height)
{
    f32 middle = x + (width / 2);
    f32 half = (width / 2) * sFlip;
    Quad quad;

    quad.left = (s32)roundf(native_x(middle - half) * RDP_SUBPIXELS);
    quad.top = (s32)roundf(native_y(y) * RDP_SUBPIXELS);
    quad.right = (s32)roundf(native_x(middle + half) * RDP_SUBPIXELS);
    quad.bottom = (s32)roundf(native_y(y + height) * RDP_SUBPIXELS);
    return quad;
}

static Quad grow_quad(Quad quad, f32 margin)
{
    s32 across = (s32)roundf(margin * unit_x() * sFlip * RDP_SUBPIXELS);
    s32 down = (s32)roundf(margin * unit_y() * RDP_SUBPIXELS);

    quad.left -= across;
    quad.right += across;
    quad.top -= down;
    quad.bottom += down;
    return quad;
}

static void paint_quad(Quad quad, Color colour)
{
    if ((quad.right <= quad.left) || (quad.bottom <= quad.top))
        return;

    set_colour(colour);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gSPTextureRectangle(gpDisplayList++, quad.left, quad.top, quad.right, quad.bottom, G_TX_RENDERTILE, 0, 0, 1, 1);
}

static void draw_box(f32 x, f32 y, f32 width, f32 height, Color colour)
{
    Quad quad = quad_of(x, y, width, height);

    paint_quad(grow_quad(quad, OUTLINE), sOutlineColour);
    paint_quad(quad, colour);
}

static void picture_at(const Picture *picture, f32 x, f32 y, f32 size, Color colour)
{
    f32 half = (size / 2) * sFlip;

    set_colour(colour);
    image_draw(picture, native_x(x - half), native_y(y - (size / 2)), native_x(x + half), native_y(y + (size / 2)));
}

static void shadowed_picture(const Picture *picture, f32 x, f32 y, f32 size, Color colour)
{
    if (picture == NULL)
        return;

    picture_at(picture, x + SHADOW_OFFSET, y + SHADOW_OFFSET, size, sOutlineColour);
    picture_at(picture, x, y, size, colour);
}

static bool has_value(const Row *row)
{
    switch (row->kind)
    {
    case ROW_CHOICE:
    case ROW_STEPPER:
    case ROW_TOGGLE:
    case ROW_SLIDER:
    case ROW_NUMBERED_SLIDER:
    case ROW_PICTURE:
        return true;
    default:
        return false;
    }
}

static Row *add_row(RowKind kind, const char *label, bool disabled)
{
    Row *row;

    if (sRowCount == sRowRoom)
    {
        s32 room = MAX(sRowRoom * 2, FIRST_ROWS);

        Row *grown = (Row *)realloc(sRows, room * sizeof(Row));

        if (grown == NULL)
        {
            fprintf(stderr, "Out of memory for %d menu rows\n", room);
            abort();
        }
        sRows = grown;
        sRowRoom = room;
    }

    row = &sRows[sRowCount];
    memset(row, 0, sizeof(*row));
    row->kind = kind;
    if (has_value(row))
        sSettings = true;
    row->label = label;
    row->disabled = disabled;
    sRowCount++;
    return row;
}

static s32 index_of(const Row *row)
{
    return (s32)(row - sRows);
}

static bool is_listed(const Row *row)
{
    return (row->kind == ROW_ITEM) || (row->kind == ROW_TICKED) || (row->kind == ROW_FIELD);
}

static f32 list_right(void)
{
    return sSide.shown ? SIDE_X - SIDE_GAP : ROW_RIGHT;
}

static f32 item_width(void)
{
    return list_right() - FIELD_PADDING - ITEM_X;
}

static bool read_pointer(f32 *x, f32 *y)
{
    f32 across, down, aspect, fit;

    if (!mouse_position(&across, &down))
        return false;

    aspect = gfx_current_dimensions.aspect_ratio;
    fit = CLAMP_MAX(aspect / (VIEW_WIDTH / VIEW_HEIGHT), 1.0f);
    *x = VIEW_CENTRE + ((across - 0.5f) * VIEW_HEIGHT * MAX(aspect, VIEW_WIDTH / VIEW_HEIGHT));
    *y = (fit < 1.0f) ? (0.5f + ((down - 0.5f) / fit)) * VIEW_HEIGHT : down * VIEW_HEIGHT;
    return true;
}

static s32 row_at(f32 x, f32 y)
{
    s32 i;

    if ((x < ROW_LEFT) || (x > ROW_RIGHT) || (y < VIEW_TOP) || (y > VIEW_BOTTOM))
        return MENUKIT_NO_ROW;

    for (i = 0; i < sRowCount; i++)
    {
        bool inList = (i >= sShownList.first) && (i < sShownList.end);

        if (fabsf(y - sRows[i].shownAt) > (sRows[i].height / 2))
            continue;
        if (inList && ((y < sShownList.top) || (y >= sShownList.bottom)))
            continue;
        if (is_listed(&sRows[i]) && ((x < ITEM_X - FIELD_PADDING) || (x > list_right())))
            return MENUKIT_NO_ROW;
        return i;
    }
    return MENUKIT_NO_ROW;
}

static const char *shorten(const char *label, f32 width, bool keepEnd);

static f32 icon_size(void)
{
    return configModernHud ? VECTOR_ICON_SIZE : PIXEL_ICON_SIZE;
}

static f32 key_width(InputCode code, const Picture *picture)
{
    if (picture == NULL)
        return text_width(input_code_label(code));
    return (icon_size() * picture->width) / picture->height +
           ((code & INPUT_HOLD) ? text_width("HOLD") + MENUKIT_ICON_TEXT_GAP : 0.0f);
}

static void icon_at(const Picture *picture, f32 x, f32 middle, f32 width, Color colour)
{
    set_colour(colour);
    image_draw(picture, native_x(x), native_y(middle - (icon_size() / 2)), native_x(x + width),
               native_y(middle + (icon_size() / 2)));
}

static f32 draw_key(InputCode code, f32 x, f32 middle, Color colour)
{
    const Picture *picture = prompts_get_picture(code, icon_size());
    f32 width = key_width(code, picture);
    f32 prefix = 0.0f;

    if (picture == NULL)
    {
        draw_small(input_code_label(code), x, middle, FONT_LEFT, colour);
        return width;
    }

    if (code & INPUT_HOLD)
    {
        draw_small("HOLD", x, middle, FONT_LEFT, colour);
        prefix = text_width("HOLD") + MENUKIT_ICON_TEXT_GAP;
        x += prefix;
    }

    gDPSetTextureFilter(gpDisplayList++, configModernHud ? G_TF_BILERP : G_TF_POINT);
    icon_at(picture, x + SHADOW_OFFSET, middle + SHADOW_OFFSET, width - prefix, sOutlineColour);
    icon_at(picture, x, middle, width - prefix, colour);
    set_draw_modes();
    return width;
}

/* The same slot must fit both input devices, even when only one has key art. */
static f32 button_width(const MenuButton *button, bool pad)
{
    f32 width = text_width(button->text);
    s32 key;
    bool hasKey = false;

    if (button->reserve != NULL)
        width = MAX(width, text_width(button->reserve));
    for (key = 0; key < MENUKIT_BUTTON_ACTIONS; key++)
    {
        s32 action = button->actions[key];
        InputCode code = (action >= 0) ? input_prompt_for_device(action, pad) : 0;

        if (code != 0)
        {
            width += key_width(code, prompts_get_picture(code, icon_size())) + MENUKIT_ICON_GAP;
            hasKey = true;
        }
    }
    return width + (hasKey ? MENUKIT_ICON_TEXT_GAP : 0.0f);
}

static f32 slot_width(const MenuButton *button)
{
    f32 keyboard = button_width(button, false);
    f32 pad = button_width(button, true);

    return MAX(keyboard, pad);
}

static f32 button_gap(const Row *row)
{
    return (row->count >= 4) ? MENUKIT_BUTTON_GAP / 2 : MENUKIT_BUTTON_GAP;
}

/* Text in place of missing key art can push a footer outside the clickable area. */
static f32 lay_out_buttons(Row *row)
{
    s32 first, end, i;
    f32 height = 0.0f;

    for (first = 0; first < row->count; first = end)
    {
        f32 width = row->buttons[first].width;
        f32 left;

        for (end = first + 1; end < row->count; end++)
        {
            f32 next = width + button_gap(row) + row->buttons[end].width;

            if (next > ROW_RIGHT - ROW_LEFT)
                break;
            width = next;
        }
        left = VIEW_CENTRE - (width / 2);
        for (i = first; i < end; i++)
        {
            row->buttons[i].left = left;
            row->buttons[i].middle = height + (FOOTER_STEP / 2);
            left += row->buttons[i].width + button_gap(row);
        }
        height += FOOTER_STEP;
    }
    return height;
}

static f32 tile_left(s32 column)
{
    f32 all = (MENUKIT_TILE_COLUMNS * TILE_WIDTH) + ((MENUKIT_TILE_COLUMNS - 1) * TILE_GAP);

    return VIEW_CENTRE - (all / 2) + (column * (TILE_WIDTH + TILE_GAP));
}

static f32 stepper_arrow_x(s32 direction)
{
    return sDenseValueX + (direction == MENU_ARROW_LEFT ? ROW_STEP / 2 : sDenseValueWidth - ROW_STEP / 2);
}

static bool is_slider(const Row *row)
{
    return (row->kind == ROW_SLIDER) || (row->kind == ROW_NUMBERED_SLIDER);
}

static f32 slider_left(const Row *row)
{
    return sDenseValueX + (row->kind == ROW_NUMBERED_SLIDER ? ROW_STEP : 0.0f);
}

static f32 slider_width(const Row *row)
{
    return row->kind == ROW_NUMBERED_SLIDER ? sDenseValueWidth - 2 * ROW_STEP : SLIDER_WIDTH;
}

static f32 knob_centre(const Row *row)
{
    return slider_left(row) + (row->knobWidth / 2) + (slider_width(row) - row->knobWidth) * row->fraction;
}

/* The arrows of a numbered slider start where its track ends. */
static bool on_slider(const Row *row, f32 x)
{
    f32 reach = row->kind == ROW_NUMBERED_SLIDER ? 0.0f : SLIDER_REACH;

    return is_slider(row) && !row->disabled && (x >= slider_left(row) - reach) &&
           (x <= slider_left(row) + slider_width(row) + reach);
}

static s32 cell_at(const Row *row, f32 x, f32 y)
{
    s32 i;

    switch (row->kind)
    {
    case ROW_STEPPER:
    case ROW_NUMBERED_SLIDER:
        for (i = MENU_ARROW_LEFT; i <= MENU_ARROW_RIGHT; i++)
            if (fabsf(x - stepper_arrow_x(i)) <= ROW_STEP / 2)
                return i;
        break;
    case ROW_TICKED:
        if ((row->branch != MENU_SINGLE) && (x >= ITEM_X + row->depth * BRANCH_INDENT - FIELD_PADDING) &&
            (x < ITEM_X + row->depth * BRANCH_INDENT + BRANCH_ARROW))
            return MENU_BRANCH_ARROW;
        if (x >= ITEM_X + item_width() - DENSE_SWITCH_WIDTH - FIELD_PADDING)
            return MENU_BRANCH_SWITCH;
        break;
    case ROW_TILES:
        if (y >= row->shownAt - (row->height / 2) + TILE_HEIGHT + ITEM_STEP)
            break;
        for (i = 0; i < row->count; i++)
            if ((x >= tile_left(i)) && (x <= tile_left(i) + TILE_WIDTH))
                return i;
        break;
    case ROW_BUTTONS:
        for (i = 0; i < row->count; i++)
        {
            const Button *button = &row->buttons[i];

            if ((button->id != MENUKIT_NO_BUTTON) &&
                (fabsf(y - row->shownAt + (row->height / 2) - button->middle) <= FOOTER_STEP / 2) &&
                (fabsf(x - button->left - (button->width / 2)) <= (button->width + button_gap(row)) / 2))
                return i;
        }
        break;
    case ROW_KEYS:
        for (i = 0; i < BINDING_SLOTS; i++)
            if ((x >= sCellX[i]) && (x < sCellX[i] + KEYS_CELL_WIDTH))
                return i;
        break;
    default:
        break;
    }
    return -1;
}

static Color row_colour(const Row *row, s32 index)
{
    Color glow = { sGlow, sGlow, sGlow };

    if (row->kind == ROW_HEADER)
        return sHeaderColour;
    if (row->disabled)
        return sDisabledColour;
    return (index == sCursor) ? glow : sIdleColour;
}

static Color slider_colour(f32 along)
{
    Color colour;

    colour.r = (u8)(255 * CLAMP_MAX(along * 2, 1.0f));
    colour.g = (u8)(220 * CLAMP_MAX((1.0f - along) * 2, 1.0f));
    colour.b = 0;
    return colour;
}

typedef struct {
    const char *path;
    Picture picture;
    bool missing;
} Bead;

static const Picture *bead_picture(Bead *bead)
{
    if ((bead->picture.pixels == NULL) && !bead->missing)
        bead->missing = !image_load_colour(bead->path, &bead->picture);
    return bead->missing ? NULL : &bead->picture;
}

static void draw_metal(const Picture *picture, f32 left, f32 middle, f32 width, f32 height, Color shade)
{
    set_colour(shade);
    gDPSetTextureFilter(gpDisplayList++, configModernHud ? G_TF_BILERP : G_TF_POINT);
    image_draw_colour(picture, native_x(left + ((width / 2) * (1.0f - sFlip))), native_y(middle - (height / 2)),
                      native_x(left + ((width / 2) * (1.0f + sFlip))), native_y(middle + (height / 2)));
    set_draw_modes();
}

static void draw_bead(f32 left, f32 middle, f32 width, f32 height, Color shade, Color plain)
{
    static Bead modern = { "data/menu/slider_bead.webp" };
    static Bead retro = { "data/menu/slider_bead_retro.webp" };
    const Picture *picture = bead_picture(configModernHud ? &modern : &retro);

    draw_box(left, middle - (height / 2), width, height, picture ? sOutlineColour : plain);
    if (picture)
        draw_metal(picture, left, middle, width, height, shade);
}

static void draw_switch(const Row *row, f32 x, f32 middle, Color colour)
{
    static Bead modern = { "data/menu/switch.webp" };
    static Bead retro = { "data/menu/switch_retro.webp" };
    const Picture *picture = bead_picture(configModernHud ? &modern : &retro);
    /* Overlapping strips round both ends, with the same outline as the tab. */
    static const f32 inset[] = { 1.2f, 0.55f, 0.15f, 0.0f };
    f32 step = DENSE_SWITCH_HEIGHT / ARRAY_COUNT(inset);
    f32 centre = x + (row->on ? DENSE_SWITCH_WIDTH - DENSE_SWITCH_HEIGHT / 2 : DENSE_SWITCH_HEIGHT / 2);
    Color shade = row->disabled ? sDisabledColour : sWhiteColour;
    s32 pass, i;
    Color fill = row->disabled ? sTrackColour : row->on ? slider_colour(0.0f) : sSwitchOffColour;

    /* Dimmed children still show which switches will come back with their pack. */
    if (row->disabled && row->on && (row->kind == ROW_TICKED))
        fill = (Color){ 32, 112, 56 };
    for (pass = 0; pass < 2; pass++)
    {
        for (i = 0; i < ARRAY_COUNT(inset); i++)
        {
            f32 height = DENSE_SWITCH_HEIGHT - (i * step);
            Quad strip = quad_of(x + inset[i], middle - height / 2, DENSE_SWITCH_WIDTH - 2 * inset[i], height);

            paint_quad(pass ? strip : grow_quad(strip, OUTLINE), pass ? fill : sOutlineColour);
        }
    }
    if (picture)
        draw_metal(picture, centre - SWITCH_BALL / 2, middle, SWITCH_BALL, SWITCH_BALL, shade);
    else
        draw_bead(centre - DENSE_KNOB_WIDTH / 2, middle, DENSE_KNOB_WIDTH, DENSE_KNOB_HEIGHT, shade, colour);
}

static void draw_slider(const Row *row, f32 middle, Color colour)
{
    f32 top = middle - (DENSE_SLIDER_HEIGHT / 2);
    f32 x = sDenseValueX + SLIDER_WIDTH + AMOUNT_GAP;
    f32 step = SLIDER_WIDTH / SLIDER_COLOUR_BANDS;
    f32 centre = (DENSE_KNOB_WIDTH / 2) + (SLIDER_WIDTH - DENSE_KNOB_WIDTH) * row->fraction;
    s32 i;

    draw_box(sDenseValueX, top, SLIDER_WIDTH, DENSE_SLIDER_HEIGHT, sTrackColour);
    if (!row->disabled)
        for (i = 0; i < SLIDER_COLOUR_BANDS; i++)
        {
            Color segment = slider_colour((i + 0.5f) / SLIDER_COLOUR_BANDS);

            if ((i + 0.5f) * step > centre)
            {
                segment.r /= 3;
                segment.g /= 3;
            }
            paint_quad(quad_of(sDenseValueX + (i * step), top, step, DENSE_SLIDER_HEIGHT), segment);
        }
    draw_bead(sDenseValueX + centre - DENSE_KNOB_WIDTH / 2, middle, DENSE_KNOB_WIDTH,
              DENSE_KNOB_HEIGHT, row->disabled ? sDisabledColour : sWhiteColour, colour);
    draw_small(shorten(row->amount, ROW_RIGHT - FIELD_PADDING - x, true), x, middle, FONT_LEFT,
               row->disabled ? sDisabledColour : sValueColour);
}

static void draw_arrow(f32 x, f32 middle, s32 direction, Color colour)
{
    for (s32 pass = 0; pass < 2; pass++)
    {
        for (s32 i = 0; i < 4; i++)
        {
            f32 offset = i - 2.0f;
            f32 half = (3.5f - i) * 0.8f;
            Quad quad;

            if (direction == MENU_ARROW_LEFT)
                offset = -offset - 1.0f;
            if (direction == MENU_ARROW_DOWN)
                quad = quad_of(x - half, middle + offset, 2 * half, 1.0f);
            else
                quad = quad_of(x + offset, middle - half, 1.0f, 2 * half);
            paint_quad(pass ? quad : grow_quad(quad, OUTLINE), pass ? colour : sOutlineColour);
        }
    }
}

static void draw_stepper_arrows(const Row *row, f32 middle, Color colour)
{
    s32 hovered = index_of(row) == sHovered ? sHoveredCell : -1;

    for (s32 i = MENU_ARROW_LEFT; i <= MENU_ARROW_RIGHT; i++)
        draw_arrow(stepper_arrow_x(i), middle, i, hovered == i ? sHeaderColour : colour);
}

static void draw_value(const Row *row, f32 middle, Color colour)
{
    Color valueColour = row->disabled ? sDisabledColour : sValueColour;

    switch (row->kind)
    {
    case ROW_STEPPER:
        draw_stepper_arrows(row, middle, colour);
        draw_small(shorten(row->value, sDenseValueWidth - 2 * ROW_STEP, true), sDenseValueX + sDenseValueWidth / 2,
                   middle, FONT_CENTRE, valueColour);
        break;
    case ROW_SLIDER:
        draw_slider(row, middle, colour);
        break;
    case ROW_NUMBERED_SLIDER:
        draw_stepper_arrows(row, middle, colour);
        draw_box(slider_left(row), middle - (DENSE_SLIDER_HEIGHT / 2), slider_width(row), DENSE_SLIDER_HEIGHT,
                 sTrackColour);
        draw_box(knob_centre(row) - (row->knobWidth / 2), middle - (ITEM_STEP / 2) + FIELD_INSET, row->knobWidth,
                 ITEM_STEP - (2 * FIELD_INSET), sHoverColour);
        draw_small(row->amount, knob_centre(row), middle, FONT_CENTRE, valueColour);
        break;
    case ROW_TOGGLE:
        draw_switch(row, sDenseValueX, middle, colour);
        break;
    case ROW_PICTURE:
        shadowed_picture(row->picture, sDenseValueX + (DENSE_PICTURE / 2), middle, DENSE_PICTURE,
                         row->disabled ? sDisabledColour : sPictureColour);
        break;
    case ROW_CHOICE:
        if (row->value != NULL)
            draw_small(shorten(row->value, ROW_RIGHT - FIELD_PADDING - sDenseValueX, true), sDenseValueX, middle,
                       FONT_LEFT, valueColour);
        break;
    default:
        break;
    }
}

static void draw_keys(const Row *row, f32 middle, bool chosen)
{
    Color plain = chosen ? sWhiteColour : sSmallColour;
    s32 i;

    if (row->label != NULL)
        draw_small(shorten(row->label, sCellX[0] - KEYS_LABEL_X - FIELD_PADDING, true), KEYS_LABEL_X, middle, FONT_LEFT,
                   plain);
    for (i = 0; i < BINDING_SLOTS; i++)
    {
        Color colour = (i != row->cell) ? plain : row->on ? sHeaderColour : sValueColour;
        f32 width = text_width(row->cells[i]);
        f32 scale = (width > KEYS_CELL_WIDTH) ? KEYS_CELL_WIDTH / width : 1.0f;

        draw_small_scaled(row->cells[i], sCellX[i], middle, FONT_LEFT, colour, scale);
    }
}

static bool is_titled_header(const Row *row)
{
    return (row->kind == ROW_HEADER) && (row->label != NULL) && (row->label[strspn(row->label, " ")] != 0);
}

static f32 row_height(Row *row)
{
    switch (row->kind)
    {
    case ROW_HEADER:
        return is_titled_header(row) ? HEADER_LINE : 0.0f;
    case ROW_SECTION:
        return SETTING_STEP + DENSE_SECTION_GAP;
    case ROW_ACTION:
        return ROW_STEP;
    case ROW_TICKED:
        return row->depth ? ITEM_STEP : ITEM_STEP + 2.0f;
    case ROW_ITEM:
    case ROW_FIELD:
        return ITEM_STEP;
    case ROW_TILES:
        return TILE_STEP;
    case ROW_KEYS:
    case ROW_LINE:
        return KEYS_STEP;
    case ROW_BUTTONS:
        return lay_out_buttons(row);
    default:
        return SETTING_STEP;
    }
}

static f32 lay_out(s32 first, s32 end)
{
    f32 y = 0.0f;
    s32 i;

    for (i = first; i < end; i++)
    {
        bool header = is_titled_header(&sRows[i]);
        bool continues = header && (i + 1 < end) && is_titled_header(&sRows[i + 1]);
        f32 height = row_height(&sRows[i]);

        if (header && (i > first) && (sRows[i - 1].kind != ROW_HEADER))
            y += SECTION_GAP;
        if (sSettings && (sRows[i].kind == ROW_ACTION) && (i > first) && (sRows[i - 1].kind != ROW_ACTION))
            y += SECTION_GAP + DENSE_SECTION_GAP;
        sRows[i].middle = y + (height / 2);
        sRows[i].height = height;
        y += (header && !continues) ? HEADER_STEP : height;
    }
    return y;
}

static void keep_cursor_in_view(s32 listEnd, f32 view)
{
    bool inList = (sCursor >= sListFirst) && (sCursor < listEnd);
    bool preview = sSide.shown && sSide.preview;
    bool moved = (sShownCursor == MENUKIT_NO_ROW) || ((sCursor != sShownCursor) && (preview || (sCursor != sHovered)));
    bool resized = (view != sShownList.bottom - sShownList.top) || (listEnd != sShownList.end);
    s32 top = sCursor, bottom = sCursor;

    sShownCursor = sCursor;
    if (!inList || (!moved && !resized))
        return;

    while ((top > sListFirst) && (sRows[top - 1].kind == ROW_SECTION))
        top--;
    /* Scroll an open group only as far as needed to show its first child. */
    if ((sRows[sCursor].branch == MENU_EXPANDED) && (bottom + 1 < listEnd) &&
        (sRows[bottom + 1].depth > sRows[sCursor].depth))
        bottom++;
    sScroll = CLAMP_MAX(sScroll, sRows[top].middle - (sRows[top].height / 2));
    sScroll = CLAMP_MIN(sScroll, sRows[bottom].middle + (sRows[bottom].height / 2) - view);
}

static void draw_scrollbar(f32 top, f32 view, f32 list)
{
    f32 x = sSide.shown ? LIST_BAR_X : SCROLLBAR_X;
    f32 along = sScroll / (list - view);

    sBar.shown = true;
    sBar.x = x;
    sBar.top = top;
    sBar.view = view;
    sBar.list = list;
    sBar.middle = top + (KNOB_HEIGHT / 2) + ((view - KNOB_HEIGHT) * along);
    draw_box(x, top, SCROLLBAR_WIDTH, view, sTrackColour);
    draw_bead(x + (SCROLLBAR_WIDTH / 2) - (KNOB_WIDTH / 2), sBar.middle, KNOB_WIDTH, KNOB_HEIGHT, sWhiteColour,
              sIdleColour);
}

static void draw_buttons(const Row *row, s32 index, f32 middle)
{
    s32 i, key;

    for (i = 0; i < row->count; i++)
    {
        Color colour = ((index == sHovered) && (i == sHoveredCell)) ? sWhiteColour : sSmallColour;
        const Button *button = &row->buttons[i];
        f32 x = button->left;
        f32 y = middle - (row->height / 2) + button->middle;

        if (button->id == MENUKIT_NO_BUTTON)
            continue;
        for (key = 0; key < MENUKIT_BUTTON_ACTIONS; key++)
            if (button->codes[key] != 0)
                x += draw_key(button->codes[key], x, y, colour) + MENUKIT_ICON_GAP;
        draw_small(row->cells[i], x + ((x > button->left) ? MENUKIT_ICON_TEXT_GAP : 0.0f), y, FONT_LEFT, colour);
        if (button->filled > 0.0f)
            draw_box(button->left, y + FILL_DROP, button->width * MIN(button->filled, 1.0f), FILL_HEIGHT, sValueColour);
    }
}

/* Keep distinguishing suffixes on long pack names, model labels and settings. */
static const char *shorten(const char *label, f32 width, bool keepEnd)
{
    s32 length = (s32)strlen(label);
    s32 visible;

    if (text_width(label) <= width)
        return label;
    for (visible = MIN(length, FITTED_LENGTH - (s32)sizeof(ELLIPSIS)); visible > 0; visible--)
    {
        s32 tail = keepEnd ? visible / 3 : 0;

        snprintf(sFitted, sizeof(sFitted), "%.*s%s%s", visible - tail, label, ELLIPSIS, label + length - tail);
        if (text_width(sFitted) <= width)
            return sFitted;
    }
    return ELLIPSIS;
}

static void draw_listed(const Row *row, f32 middle, bool chosen, bool hovered)
{
    f32 width = item_width();
    f32 room = (row->kind == ROW_TICKED) ? DENSE_SWITCH_WIDTH + (2 * FIELD_PADDING) : 0.0f;
    f32 indent = 0.0f;
    f32 scale = 1.0f;
    const char *label = (row->label != NULL) ? row->label : "";
    Color colour = (chosen || (row->kind == ROW_FIELD)) ? sWhiteColour : sSmallColour;

    if (chosen || hovered || (row->kind == ROW_FIELD))
        draw_box(ITEM_X - FIELD_PADDING, middle - (ITEM_STEP / 2) + FIELD_INSET, width + (2 * FIELD_PADDING),
                 ITEM_STEP - (2 * FIELD_INSET), (chosen || (row->kind == ROW_FIELD)) ? sTrackColour : sHoverColour);
    if (row->kind == ROW_TICKED)
    {
        indent = row->depth * BRANCH_INDENT + BRANCH_ARROW;
        if (row->branch != MENU_SINGLE)
            draw_arrow(ITEM_X + row->depth * BRANCH_INDENT + 3.5f, middle,
                       row->branch == MENU_EXPANDED ? MENU_ARROW_DOWN : MENU_ARROW_RIGHT,
                       chosen ? sWhiteColour : sValueColour);
        if (!chosen && !row->depth)
            colour = sWhiteColour;
        draw_switch(row, ITEM_X + width - DENSE_SWITCH_WIDTH, middle, colour);
    }
    else if ((row->kind == ROW_ITEM) && row->amount[0])
    {
        draw_small(row->amount, ITEM_X, middle, FONT_LEFT, colour);
        indent = text_width("0000  ");
        scale = configModernHud ? 0.85f : 1.0f;
    }
    label = shorten(label, (width - room - indent) / scale, row->kind == ROW_TICKED);
    if (row->kind == ROW_FIELD)
        draw_box(ITEM_X + text_width(label) + CARET_WIDTH, middle - (CARET_HEIGHT / 2), CARET_WIDTH,
                 CARET_HEIGHT, sValueColour);
    if (row->disabled)
        colour = (row->kind == ROW_TICKED) ? sIdleColour : sDisabledColour;
    draw_small_scaled(label, ITEM_X + indent, middle, FONT_LEFT, colour, scale);
}

static f32 fill_x(f32 x)
{
    f32 narrower = CLAMP_MAX((VIEW_WIDTH / VIEW_HEIGHT) / gfx_current_dimensions.aspect_ratio, 1.0f);

    return (VIEW_CENTRE + ((x - VIEW_CENTRE) * narrower)) * unit_x();
}

static f32 fill_y(f32 y)
{
    f32 shorter = CLAMP_MAX(gfx_current_dimensions.aspect_ratio / (VIEW_WIDTH / VIEW_HEIGHT), 1.0f);

    return ((VIEW_HEIGHT / 2) + ((y - (VIEW_HEIGHT / 2)) * shorter)) * unit_y();
}

static void draw_window(MenuStage stage, s32 shown, f32 x0, f32 y0, f32 x1, f32 y1)
{
    Anchor before;
    f32 left = fill_x(x0) / gScreenWidth;
    f32 right = fill_x(x1) / gScreenWidth;
    f32 top = fill_y(y0) / gScreenHeight;
    f32 bottom = fill_y(y1) / gScreenHeight;
    f32 placed[4][4] = { { right - left, 0.0f, 0.0f, 0.0f },
                         { 0.0f, bottom - top, 0.0f, 0.0f },
                         { 0.0f, 0.0f, 1.0f, 0.0f },
                         { left + right - 1.0f, 1.0f - top - bottom, 0.0f, 1.0f } };

    if ((sFlip < 1.0f) || (sWindowCount == WINDOWS_MAX))
        return;

    before = draw2d_anchor(SIDE_FILL, RISE_MIDDLE);
    guMtxF2L(placed, &sWindows[sWindowCount]);
    stage(shown, &sWindows[sWindowCount++], gfx_current_dimensions.aspect_ratio * (right - left) / (bottom - top));
    draw2d_restore(before);
    set_draw_modes();
}

static void fit_picture(const Picture *picture, f32 x, f32 y, f32 width, f32 height)
{
    f32 scale, half, high, middle, top;

    if (picture == NULL)
        return;
    scale = MIN(width / picture->width, height / picture->height);
    half = (picture->width * scale / 2) * sFlip;
    high = picture->height * scale;
    middle = x + (width / 2);
    top = y + ((height - high) / 2);
    set_colour(sWhiteColour);
    gDPSetTextureFilter(gpDisplayList++, G_TF_POINT);
    image_draw_colour(picture, native_x(middle - half), native_y(top), native_x(middle + half), native_y(top + high));
    set_draw_modes();
}

static void draw_tiles(const Row *row, s32 index, f32 middle)
{
    f32 top = middle - (row->height / 2);
    f32 label = top + TILE_HEIGHT + (ITEM_STEP / 2);
    s32 i;

    for (i = 0; i < row->count; i++)
    {
        s32 tile = row->first + i;
        bool chosen = (tile == sTiles.chosen);
        bool hovered = (index == sHovered) && (i == sHoveredCell);
        f32 left = tile_left(i);
        Color plain = chosen ? sWhiteColour : sSmallColour;

        if (chosen || hovered)
            draw_box(left, top, TILE_WIDTH, TILE_HEIGHT + ITEM_STEP, chosen ? sTrackColour : sHoverColour);
        if (sTiles.gallery != NULL)
            fit_picture(sTiles.gallery(tile), left + FIELD_PADDING, top + FIELD_PADDING, TILE_WIDTH - (2 * FIELD_PADDING),
                        TILE_HEIGHT - (2 * FIELD_PADDING));
        else
            draw_window(sTiles.stage, tile, left, top, left + TILE_WIDTH, top + TILE_HEIGHT);
        draw_small(shorten(sTiles.labels[tile], TILE_WIDTH - (2 * FIELD_PADDING), false), left + FIELD_PADDING, label,
                   FONT_LEFT, plain);
    }
}

static s32 count_items(const char *list)
{
    s32 count = 1;

    while ((list = strstr(list, LIST_BREAK)) != NULL)
    {
        list += strlen(LIST_BREAK);
        count++;
    }
    return count;
}

static s32 cut_row(char *row, const char *line, const char *breaker, bool counted, f32 width)
{
    char more[MORE_LENGTH] = "";
    s32 cut;

    for (cut = MIN((s32)strlen(line), WRAP_LENGTH - 1); cut > 0; cut--)
    {
        if (strncmp(line + cut, breaker, strlen(breaker)) != 0)
            continue;
        if (counted)
            snprintf(more, sizeof(more), " AND %d MORE", count_items(line + cut + strlen(breaker)));
        snprintf(row, WRAP_LENGTH, "%.*s%s", cut, line, more);
        if (text_width(row) <= width)
            return cut;
    }
    return 0;
}

static s32 wrap_line(const char *line, f32 width, s32 room, bool first, SideRow *rows)
{
    bool list = strstr(line, LIST_BREAK) != NULL;
    const char *breaker = list ? LIST_BREAK : " ";
    s32 count, cut;

    room = MIN(room, LINE_ROWS);
    for (count = 0; (count < room) && (line[0] != '\0'); count++)
    {
        char *row = rows[count].text;
        bool last = count == room - 1;

        rows[count].first = first;
        if (text_width(line) <= width)
        {
            snprintf(row, WRAP_LENGTH, "%s", line);
            return count + 1;
        }
        cut = cut_row(row, line, breaker, last && list, width);
        if ((cut == 0) || (last && !list))
            snprintf(row, WRAP_LENGTH, "%s", shorten(line, width, false));
        if ((cut == 0) || last)
            return count + 1;
        line += cut + strlen(breaker);
    }
    return count;
}

static s32 wrap_side(f32 width, s32 capacity)
{
    s32 i, rows = 0;

    for (i = 0; (i < sSide.count) && (rows < capacity); i++)
    {
        /* Leave at least one row for each remaining detail. */
        s32 room = MAX(1, capacity - rows - (sSide.count - i - 1));

        rows += wrap_line(sSide.lines[i], width, room, i == 0, &sWrapped[rows]);
    }
    return rows;
}

static void draw_side(f32 top, f32 bottom)
{
    f32 left = sSide.wide ? ROW_LEFT : SIDE_X;
    f32 width = sSide.wide ? ROW_RIGHT - ROW_LEFT : SIDE_WIDTH;
    bool centered = sSide.wide || sSide.preview;
    f32 x = centered ? left + width / 2 : left;
    f32 y = top;
    s32 i, rows, capacity = SIDE_LINES;

    sStage.shown = false;
    if (!sSide.shown)
        return;

    if (sSide.wide || sSide.preview || (sSide.stage != NULL))
    {
        /* Reserve the version, ID and two status lines even when the preview is unavailable.
           Wide pictures have a size line above the map numbers. */
        if (sSide.preview)
            capacity = 4;
        else if (sSide.wide)
            capacity = (sSide.stage == NULL) ? LINE_ROWS + 1 : LINE_ROWS;
        else
            capacity = (sSide.count > 1) ? 4 : 1;
        y = bottom - (capacity * ITEM_STEP);
        if (sSide.stage != NULL)
        {
            sStage.shown = true;
            sStage.left = left;
            sStage.top = top;
            sStage.right = left + width;
            sStage.bottom = y - GROUP_GAP;
            draw_window(sSide.stage, 0, left, top, left + width, sStage.bottom);
        }
        else
            fit_picture(sSide.picture, left, top, width, y - GROUP_GAP - top);
    }
    else if (sSide.picture != NULL)
    {
        f32 inset = (width / 2) * (1.0f - sFlip);

        draw_box(left, top, width, SIDE_PICTURE, sOutlineColour);
        set_colour(sWhiteColour);
        gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
        if (sSide.changed)
            image_forget_texture(sSide.picture->pixels);
        image_draw_colour(sSide.picture, native_x(left + inset), native_y(top), native_x(left + width - inset),
                          native_y(top + SIDE_PICTURE));
        set_draw_modes();
        y += SIDE_PICTURE + GROUP_GAP;
    }

    /* Centered preview captions can use the side margins without widening the drag area. */
    if (sSide.preview)
        width = 2 * (ROW_RIGHT - x);
    rows = wrap_side(width, capacity);
    for (i = 0; i < rows; i++)
        draw_small(sWrapped[i].text, x, y + (i * ITEM_STEP) + (ITEM_STEP / 2), centered ? FONT_CENTRE : FONT_LEFT,
                   sWrapped[i].first ? sWhiteColour : sSmallColour);
}

static void draw_row(const Row *row, s32 index, f32 middle)
{
    Color colour = row_colour(row, index);
    bool chosen = (index == sCursor);
    Color plain = row->disabled ? sDisabledColour : chosen ? sWhiteColour : sSmallColour;

    switch (row->kind)
    {
    case ROW_SECTION:
        draw_small(row->label, sDenseLabelX - DENSE_INDENT, middle + (DENSE_SECTION_GAP / 2), FONT_LEFT, sHeaderColour);
        break;
    case ROW_HEADER:
        draw_text(row->label, VIEW_CENTRE, middle, HEADER_CAP, FONT_CENTRE, colour);
        break;
    case ROW_KEYS:
        draw_keys(row, middle, chosen);
        break;
    case ROW_LINE:
        if (row->value != NULL)
        {
            draw_small(row->label, VIEW_CENTRE - FACT_HALF_WIDTH, middle, FONT_LEFT, sSmallColour);
            draw_small(row->value, VIEW_CENTRE + FACT_HALF_WIDTH, middle, FONT_RIGHT, sWhiteColour);
        }
        else
            draw_small(row->label, VIEW_CENTRE, middle, FONT_CENTRE, sWhiteColour);
        break;
    case ROW_BUTTONS:
        draw_buttons(row, index, middle);
        break;
    case ROW_TILES:
        draw_tiles(row, index, middle);
        break;
    case ROW_ITEM:
    case ROW_TICKED:
    case ROW_FIELD:
        draw_listed(row, middle, chosen, !row->disabled && (index == sHovered));
        break;
    case ROW_ACTION:
        draw_text(row->label, VIEW_CENTRE, middle, ROW_CAP, FONT_CENTRE, colour);
        break;
    default:
        draw_small(shorten(row->label, sDenseValueX - sDenseLabelX - DENSE_GAP, false), sDenseLabelX, middle, FONT_LEFT,
                   plain);
        draw_value(row, middle, plain);
        break;
    }
}

/* Center a table of fixed labels and a value field. Short labels leave the rest of the
   minimum span to the controls, including named slider amounts. Never measure the selection. */
static void setting_columns(void)
{
    f32 digit = text_width("0");
    f32 field = ceilf(VALUE_DIGITS * digit);
    f32 labels = 0.0f;
    f32 span;
    s32 i;

    for (i = sListFirst; i < sListEnd; i++)
        if (has_value(&sRows[i]) && (sRows[i].label != NULL))
        {
            f32 width = ceilf(text_width(sRows[i].label));

            labels = MAX(labels, width);
            if (sRows[i].reserve)
                field = MAX(field, ceilf(text_width(sRows[i].reserve)) + 2 * ROW_STEP);
        }
    span = MAX(ceilf(TABLE_DIGITS * digit), labels + DENSE_GAP + field);
    sDenseLabelX = MAX(VIEW_CENTRE - span / 2, ROW_LEFT + DENSE_INDENT);
    sDenseValueX = MIN(sDenseLabelX + labels + DENSE_GAP, ROW_RIGHT - FIELD_PADDING - field);
    sDenseValueWidth = field;
}

static void draw_cursor(void)
{
    f32 flip = sFlip;
    f32 x, y;

    if (!sPointerShown || (sCursorPicture == NULL) || !read_pointer(&x, &y))
        return;

    sFlip = 1.0f;
    shadowed_picture(sCursorPicture, x, y, MENUKIT_CURSOR_SIZE, sPictureColour);
    sFlip = flip;
}

static void finish_drawing(void)
{
    draw2d_side(SIDE_FILL);
    gDPPipeSync(gpDisplayList++);
    gDPSetTextureLUT(gpDisplayList++, G_TT_RGBA16);
    gDPSetTexturePersp(gpDisplayList++, G_TP_PERSP);
    gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEIA, G_CC_MODULATEIA);
}

static void clip_list(f32 top, f32 bottom)
{
    Anchor before = draw2d_anchor(SIDE_FILL, RISE_MIDDLE);

    gDPPipeSync(gpDisplayList++);
    if (top < bottom)
    {
        gDPSetScissorFrac(gpDisplayList++, G_SC_NON_INTERLACE, 0, (s32)roundf(fill_y(top) * RDP_SUBPIXELS),
                          gScreenWidth * RDP_SUBPIXELS, (s32)roundf(fill_y(bottom) * RDP_SUBPIXELS));
    }
    else
    {
        gDPSetScissor(gpDisplayList++, G_SC_NON_INTERLACE, 0, 0, gScreenWidth, gScreenHeight);
    }
    draw2d_restore(before);
}

void menukit_begin(s32 cursor, f32 flip, u8 glow)
{
    sRowCount = 0;
    sCursor = cursor;
    sFlip = flip;
    sGlow = glow;
    sStatus = NULL;
    sListFirst = 0;
    sListEnd = 0;
    sSettings = false;
    sSide.shown = false;
    sTextScale = 1.0f;
}

void menukit_draw_version(void)
{
    if (sFlip > 0.0f)
    {
        Anchor before = draw2d_anchor(SIDE_LEFT, RISE_TOP);

        draw_small("OC " OC_VERSION, ROW_LEFT, VIEW_TOP / 2, FONT_LEFT, sSmallColour);
        draw2d_restore(before);
    }
}

void menukit_use_compact_text(void)
{
    if (!configModernHud)
        sTextScale = COMPACT_WIDTH;
}

void menukit_add_header(const char *label)
{
    add_row(ROW_HEADER, label, false);
}

void menukit_add_section(const char *label)
{
    add_row(ROW_SECTION, label, false);
}

void menukit_add_action(const char *label, bool disabled)
{
    add_row(ROW_ACTION, label, disabled);
}

void menukit_add_choice(const char *label, const char *value, bool disabled)
{
    add_row(ROW_CHOICE, label, disabled)->value = value;
}

void menukit_add_stepper(const char *label, const char *value, const char *reserve)
{
    Row *row = add_row(ROW_STEPPER, label, false);

    row->value = value;
    row->reserve = reserve;
}

void menukit_add_toggle(const char *label, bool on, bool disabled)
{
    add_row(ROW_TOGGLE, label, disabled)->on = on;
}

void menukit_add_slider(const char *label, f32 fraction, const char *amount, bool disabled)
{
    Row *row = add_row(ROW_SLIDER, label, disabled);

    row->fraction = fraction;
    row->knobWidth = DENSE_KNOB_WIDTH;
    snprintf(row->amount, sizeof(row->amount), "%s", (amount != NULL) ? amount : "");
}

void menukit_add_numbered_slider(const char *label, f32 fraction, s32 number, s32 most, bool disabled)
{
    Row *row = add_row(ROW_NUMBERED_SLIDER, label, disabled);
    s32 digits = snprintf(row->amount, sizeof(row->amount), "%d", most);

    row->fraction = fraction;
    row->knobWidth = (digits * text_width("0")) + (2 * FIELD_PADDING);
    snprintf(row->amount, sizeof(row->amount), "%d", number);
}

void menukit_add_picture(const char *label, const Picture *picture, bool disabled)
{
    add_row(ROW_PICTURE, label, disabled)->picture = picture;
}

void menukit_add_keys(const char *label, const char **cells, s32 cell, bool listening)
{
    Row *row = add_row(ROW_KEYS, label, false);
    s32 i;

    for (i = 0; i < BINDING_SLOTS; i++)
        row->cells[i] = cells[i];
    row->cell = cell;
    row->on = listening;
}

void menukit_add_line(const char *text)
{
    add_row(ROW_LINE, text, false);
}

void menukit_add_fact(const char *name, const char *value)
{
    add_row(ROW_LINE, name, false)->value = value;
}

void menukit_add_item(const char *label, bool disabled)
{
    add_row(ROW_ITEM, label, disabled);
}

void menukit_add_numbered_item(s32 id, const char *label)
{
    Row *row = add_row(ROW_ITEM, label, false);

    snprintf(row->amount, sizeof(row->amount), "%d", id);
}

void menukit_add_ticked(const char *label, bool on, MenuBranch branch, s32 depth, bool disabled)
{
    Row *row = add_row(ROW_TICKED, label, disabled);

    row->on = on;
    row->branch = branch;
    row->depth = depth;
}

void menukit_add_field(const char *text)
{
    add_row(ROW_FIELD, text, false);
}

bool menukit_item_fits(const char *label)
{
    return text_width(label) + (2 * CARET_WIDTH) <= item_width();
}

void menukit_show_side(const Picture *picture, bool changed, const char *const *lines, s32 count)
{
    s32 i;

    sSide.shown = true;
    sSide.picture = picture;
    sSide.stage = NULL;
    sSide.wide = false;
    sSide.preview = false;
    sSide.changed = changed;
    sSide.count = MIN(count, SIDE_LINES);
    for (i = 0; i < sSide.count; i++)
        sSide.lines[i] = lines[i];
}

void menukit_show_stage(MenuStage stage, const char *const *lines, s32 count)
{
    menukit_show_side(NULL, false, lines, count);
    sSide.stage = stage;
}

void menukit_show_preview(MenuStage stage, const Picture *picture, const char *const *lines, s32 count)
{
    menukit_show_side(picture, false, lines, count);
    sSide.stage = stage;
    sSide.preview = true;
}

void menukit_show_scene(MenuStage stage, const char *const *lines, s32 count)
{
    menukit_show_stage(stage, lines, count);
    sSide.wide = true;
}

void menukit_show_picture(const Picture *picture, const char *const *lines, s32 count)
{
    menukit_show_side(picture, false, lines, count);
    sSide.wide = true;
}

void menukit_add_tiles(MenuStage stage, const char *const *labels, s32 count, s32 chosen)
{
    s32 first;

    sTiles.stage = stage;
    sTiles.gallery = NULL;
    sTiles.labels = labels;
    sTiles.chosen = chosen;
    for (first = 0; first < count; first += MENUKIT_TILE_COLUMNS)
    {
        Row *row = add_row(ROW_TILES, NULL, false);

        row->first = first;
        row->count = MIN(count - first, MENUKIT_TILE_COLUMNS);
        if ((chosen >= first) && (chosen < first + MENUKIT_TILE_COLUMNS))
            sCursor = index_of(row);
    }
}

void menukit_add_gallery(MenuGallery gallery, const char *const *labels, s32 count, s32 chosen)
{
    menukit_add_tiles(NULL, labels, count, chosen);
    sTiles.gallery = gallery;
}

s32 menukit_add_buttons(const MenuButton *buttons, s32 count)
{
    Row *row = add_row(ROW_BUTTONS, NULL, false);
    s32 i, key;

    count = MIN(count, MENUKIT_BUTTONS_MAX);
    for (i = 0; i < count; i++)
    {
        row->cells[i] = buttons[i].text;
        row->buttons[i].id = buttons[i].id;
        row->buttons[i].back = buttons[i].actions[0] == ACT_MENU_BACK;
        row->buttons[i].filled = buttons[i].filled;
        for (key = 0; key < MENUKIT_BUTTON_ACTIONS; key++)
            row->buttons[i].codes[key] = (buttons[i].actions[key] >= 0) ? input_prompt_code(buttons[i].actions[key]) : 0;
        row->buttons[i].width = slot_width(&buttons[i]);
        if (buttons[i].alternate != NULL)
        {
            f32 alternate = slot_width(buttons[i].alternate);

            row->buttons[i].width = MAX(row->buttons[i].width, alternate);
        }
    }
    row->count = count;
    return index_of(row);
}

void menukit_list_begin(void)
{
    sListFirst = sRowCount;
}

void menukit_list_end(void)
{
    sListEnd = sRowCount;
}

void menukit_set_status(const char *text)
{
    sStatus = text;
}

void menukit_set_cursor_picture(const Picture *picture)
{
    sCursorPicture = picture;
}

static void release_drag(void)
{
    sDraggedSlider = MENUKIT_NO_ROW;
    sTurningStage = false;
    sScrolling = false;
}

const MenuPointer *menukit_read_pointer(void)
{
    bool held = input_action_down(ACT_MENU_CLICK);
    s32 previousButton = sPointer.button;
    f32 x, y, dx, dy;
    bool moved, overBar;

    sPointer.row = MENUKIT_NO_ROW;
    sPointer.pressed = input_action_pressed(ACT_MENU_CLICK);
    sPointer.back = input_action_pressed(ACT_MENU_CLICK_BACK);
    sPointer.onSlider = false;
    sPointer.cell = -1;
    sPointer.tile = -1;
    sPointer.button = MENUKIT_NO_BUTTON;
    sPointer.dragX = 0.0f;
    sPointer.dragY = 0.0f;
    sHovered = MENUKIT_NO_ROW;
    sHoveredCell = -1;
    if (!held)
    {
        release_drag();
        if (input_action_down(ACT_MENU_SCROLL_UP))
            sScroll -= WHEEL_STEP;
        if (input_action_down(ACT_MENU_SCROLL_DOWN))
            sScroll += WHEEL_STEP;
    }
    if ((sFlip < 1.0f) || !read_pointer(&x, &y))
    {
        release_drag();
        sPointer.pressed = false;
        return &sPointer;
    }

    dx = x - sPointerX;
    dy = y - sPointerY;
    moved = (dx != 0.0f) || (dy != 0.0f);
    sPointerX = x;
    sPointerY = y;
    if (moved || held || sPointer.back)
        sPointerShown = true;
    if (!sPointerShown)
        return &sPointer;

    overBar = sBar.shown && (fabsf(x - (sBar.x + (SCROLLBAR_WIDTH / 2))) <= SLIDER_REACH) && (y >= sBar.top) &&
              (y <= sBar.top + sBar.view);
    if (sPointer.pressed)
    {
        sScrolling = overBar;
        sTurningStage =
            sStage.shown && (x >= sStage.left) && (x <= sStage.right) && (y >= sStage.top) && (y <= sStage.bottom);
        if (sScrolling)
            sBar.grab = (fabsf(y - sBar.middle) <= KNOB_HEIGHT / 2) ? y - sBar.middle : 0.0f;
    }
    if (sScrolling)
    {
        if (sBar.shown)
            sScroll =
                ((y - sBar.grab - sBar.top - (KNOB_HEIGHT / 2)) / (sBar.view - KNOB_HEIGHT)) * (sBar.list - sBar.view);
        sPointer.pressed = false;
        return &sPointer;
    }
    if (sTurningStage)
    {
        if (!sPointer.pressed && sStage.shown)
        {
            sPointer.dragX = dx;
            sPointer.dragY = dy;
        }
        sPointer.pressed = false;
        return &sPointer;
    }

    sHovered = overBar ? MENUKIT_NO_ROW : row_at(x, y);
    if (sPointer.pressed && (sHovered >= 0) && on_slider(&sRows[sHovered], x))
    {
        const Row *row = &sRows[sHovered];
        f32 off = x - knob_centre(row);

        sDraggedSlider = sHovered;
        /* A number is wide enough to be picked up off its centre. */
        sSliderGrab = ((row->kind == ROW_NUMBERED_SLIDER) && (fabsf(off) <= row->knobWidth / 2)) ? off : 0.0f;
    }
    if (sDraggedSlider >= 0)
    {
        sHovered = MENUKIT_NO_ROW;
        if ((sDraggedSlider < sRowCount) && is_slider(&sRows[sDraggedSlider]) && !sRows[sDraggedSlider].disabled &&
            (sRows[sDraggedSlider].shownAt != HIDDEN_Y))
        {
            const Row *row = &sRows[sDraggedSlider];

            sPointer.row = sDraggedSlider;
            sPointer.onSlider = true;
            sPointer.fraction =
                CLAMP((x - sSliderGrab - slider_left(row) - (row->knobWidth / 2)) / (slider_width(row) - row->knobWidth),
                      0.0f, 1.0f);
        }
        return &sPointer;
    }

    if (sHovered >= 0)
        sHoveredCell = cell_at(&sRows[sHovered], x, y);
    if (!moved && !held && !sPointer.back)
        return &sPointer;

    sPointer.row = sHovered;
    sPointer.cell = sHoveredCell;
    if ((sPointer.row >= 0) && (sRows[sPointer.row].kind == ROW_TILES) && (sPointer.cell >= 0))
        sPointer.tile = sRows[sPointer.row].first + sPointer.cell;
    if ((sPointer.row >= 0) && (sRows[sPointer.row].kind == ROW_BUTTONS) && (sPointer.cell >= 0))
    {
        Button *button = &sRows[sPointer.row].buttons[sPointer.cell];

        if (sPointer.pressed && !button->back && menukit_reveal_cursor())
            return &sPointer;
        /* Crossing a button while already dragging must not start a hold action. */
        if (!held || sPointer.pressed || (button->id == previousButton))
            sPointer.button = button->id;
    }
    return &sPointer;
}

MenuInput menukit_read_input(MenuPresses pressed)
{
    MenuInput input;

    input.pointer = menukit_read_pointer();
    input.clicked = input.pointer->pressed ? input.pointer->button : MENUKIT_NO_BUTTON;
    input.confirmed = (pressed & (MENU_PRESS_CONFIRM | MENU_PRESS_PAUSE)) != 0;
    input.declined = input.pointer->back || ((pressed & MENU_PRESS_BACK) != 0);
    input.cleared = input_action_pressed(ACT_MENU_CLEAR);
    input.pageStep = input_action_pressed(ACT_MENU_LOWER) - input_action_pressed(ACT_MENU_HIGHER);
    if ((pressed || input.cleared || input.pageStep) && !input_action_down(ACT_MENU_CLICK))
        menukit_set_pointer_visible(false);
    if ((input.confirmed || input.cleared || menukit_horizontal_step(pressed)) && menukit_reveal_cursor())
        input.confirmed = input.cleared = false;
    return input;
}

bool menukit_hold(MenuHold *hold, const MenuPointer *pointer, s32 action, s32 button, bool allowed)
{
    bool down = input_action_down(action) || ((pointer->button == button) && input_action_down(ACT_MENU_CLICK));

    if (!down || !allowed)
    {
        hold->holding = false;
        hold->spent = hold->spent && down;
        return false;
    }
    if (hold->spent)
        return false;
    if (!hold->holding)
    {
        hold->holding = true;
        hold->since = window_milliseconds();
    }
    if (menukit_get_held(hold) < 1.0f)
        return false;
    hold->holding = false;
    hold->spent = true;
    return true;
}

f32 menukit_get_held(const MenuHold *hold)
{
    return hold->holding ? (f32)(window_milliseconds() - hold->since) / HOLD_MS : 0.0f;
}

s32 menukit_wrap(s32 at, s32 count, s32 by)
{
    return (at + count + by) % count;
}

s32 menukit_vertical_step(MenuPresses pressed)
{
    if (pressed & MENU_PRESS_UP)
        return -1;
    if (pressed & MENU_PRESS_DOWN)
        return 1;
    return 0;
}

s32 menukit_horizontal_step(MenuPresses pressed)
{
    if (pressed & MENU_PRESS_LEFT)
        return -1;
    if (pressed & MENU_PRESS_RIGHT)
        return 1;
    return 0;
}

void menukit_set_pointer_visible(bool visible)
{
    sPointerShown = visible;
    if (!visible)
        sHovered = MENUKIT_NO_ROW;
}

bool menukit_reveal_cursor(void)
{
    const Row *row;

    if ((sCursor < sShownList.first) || (sCursor >= sShownList.end))
        return false;
    row = &sRows[sCursor];
    /* The gallery can draw a slice of a tile. Require a fully visible selection for keyboard actions. */
    if ((row->shownAt - row->height / 2 >= sShownList.top) && (row->shownAt + row->height / 2 <= sShownList.bottom))
        return false;
    menukit_focus_cursor();
    return true;
}

void menukit_focus_cursor(void)
{
    sShownCursor = MENUKIT_NO_ROW;
}

void menukit_reset_scroll(void)
{
    release_drag();
    menukit_focus_cursor();
    sScroll = 0.0f;
}

void menukit_end(void)
{
    s32 listEnd = sListEnd;
    bool actions = !sSettings && (sListFirst < listEnd) && (sRows[sListFirst].kind == ROW_ACTION);
    f32 above = lay_out(0, sListFirst);
    f32 list = lay_out(sListFirst, listEnd);
    f32 below = lay_out(listEnd, sRowCount);
    f32 bottom = VIEW_BOTTOM - below - FOOTER_GAP;
    f32 top = VIEW_TOP;
    f32 listTop, view;
    bool scrolls;
    s32 i;

    /* Keep the original large-letter menus together. Data pages have a fixed
       header. Center settings in the available space and keep preview lists top-aligned. */
    if (actions && (above > 0.0f))
        top = CLAMP(bottom - above - list, VIEW_TOP, ACTION_TOP);
    listTop = top + above;
    view = MIN(list, bottom - listTop);
    scrolls = list > view;
    if (sSettings || (above == 0.0f))
        listTop += (bottom - listTop - view) / 2;

    keep_cursor_in_view(listEnd, view);
    sScroll = CLAMP(sScroll, 0.0f, list - view);
    sShownList.first = sListFirst;
    sShownList.end = listEnd;
    sShownList.top = listTop;
    sShownList.bottom = listTop + view;

    if (sFlip <= 0.0f)
        return;

    sWindowCount = 0;
    set_draw_modes();
    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    if (sSettings)
        setting_columns();

    for (i = 0; i < sRowCount; i++)
    {
        Row *row = &sRows[i];
        f32 half = row->height / 2;
        bool shown = true;

        if (scrolls && (i == sListFirst))
            clip_list(listTop, listTop + view);
        if (scrolls && (i == listEnd))
            clip_list(0.0f, 0.0f);
        if (i < sListFirst)
            row->shownAt = top + row->middle;
        else if (i >= listEnd)
            row->shownAt = VIEW_BOTTOM - below + row->middle;
        else
        {
            row->shownAt = listTop + row->middle - sScroll;
            if (row->kind != ROW_TILES)
                shown = (row->shownAt - half >= listTop) && (row->shownAt + half <= listTop + view);
            else
                shown = (row->shownAt + half > listTop) && (row->shownAt - half < listTop + view);
        }

        if (shown)
            draw_row(row, i, row->shownAt);
        else
            row->shownAt = HIDDEN_Y;
    }
    if (scrolls && (listEnd >= sRowCount))
        clip_list(0.0f, 0.0f);

    sBar.shown = false;
    if (scrolls)
        draw_scrollbar(listTop, view, list);
    draw_side(listTop, bottom);
    if (sStatus != NULL)
    {
        f32 room = ROW_RIGHT - ROW_LEFT;
        const char *label = shorten(sStatus, room / 0.7f, true);
        f32 width = text_width(label);

        draw_small_scaled(label, VIEW_CENTRE, (VIEW_BOTTOM + VIEW_HEIGHT) / 2, FONT_CENTRE, sWhiteColour,
                          width > room ? room / width : 1.0f);
    }
    draw_cursor();
    finish_drawing();
}
