#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/24610.h"
#include "code0/graphics.h"
#include "code0/code0.h"

#include "configfile.h"
#include "draw2d.h"
#include "font.h"
#include "gamenames.h"
#include "hud.h"
#include "image.h"
#include "imagefile.h"
#include "input.h"
#include "prompts.h"

#define SHEET_PATH      "data/prompts/pixel.webp"
#define SHEET_COLUMNS   34
#define TILE_SIZE       16
#define EXTRA_TILE      816 /* first tile of the row added below Kenney's sheet */
#define PATH_LENGTH_MAX 64

#define KEY_SHADOW        0.6f
#define HINT_MIDDLE       226.0f
#define HINT_KEY          9.0f
#define HINT_PLAIN_RISE   8.0f
#define HINT_PLAIN_MARGIN 8.0f
#define HINT_LENGTH_MAX   160
#define ITEM_HINT_PAD     3.0f
#define ITEM_HINT_HALF    6.0f
#define ITEM_HINT_ALPHA   190
#define PAGE_KEY_HEIGHT   16.0f
#define PAGE_KEY_WIDTH    26.0f

typedef struct {
    u16 code;
    const char *vector;
    u16 firstTile;
    u8 widthInTiles;
} Prompt;

typedef struct {
    SvgCache vector;
    Picture pixel;
    bool noPixel;
} Drawn;

static const Prompt sPrompts[] = {
    { KEY_ESC, "keyboard_escape", 17, 1 },
    { KEY_1, "keyboard_1", 51, 1 },
    { KEY_2, "keyboard_2", 52, 1 },
    { KEY_3, "keyboard_3", 53, 1 },
    { KEY_4, "keyboard_4", 54, 1 },
    { KEY_5, "keyboard_5", 55, 1 },
    { KEY_6, "keyboard_6", 56, 1 },
    { KEY_7, "keyboard_7", 57, 1 },
    { KEY_8, "keyboard_8", 58, 1 },
    { KEY_9, "keyboard_9", 59, 1 },
    { KEY_0, "keyboard_0", 60, 1 },
    { KEY_MINUS, "keyboard_minus", 61, 1 },
    { KEY_EQUALS, "keyboard_equals", 63, 1 },
    { KEY_BACKSPACE, "keyboard_backspace", 66, 2 },
    { KEY_TAB, "keyboard_tab", 189, 2 },
    { KEY_Q, "keyboard_q", 85, 1 },
    { KEY_W, "keyboard_w", 86, 1 },
    { KEY_E, "keyboard_e", 87, 1 },
    { KEY_R, "keyboard_r", 88, 1 },
    { KEY_T, "keyboard_t", 89, 1 },
    { KEY_Y, "keyboard_y", 90, 1 },
    { KEY_U, "keyboard_u", 91, 1 },
    { KEY_I, "keyboard_i", 92, 1 },
    { KEY_O, "keyboard_o", 93, 1 },
    { KEY_P, "keyboard_p", 94, 1 },
    { KEY_LBRACKET, "keyboard_bracket_open", 95, 1 },
    { KEY_RBRACKET, "keyboard_bracket_close", 96, 1 },
    { KEY_ENTER, "keyboard_enter", EXTRA_TILE, 2 },
    { KEY_LCTRL, "keyboard_ctrl", 221, 2 },
    { KEY_A, "keyboard_a", 120, 1 },
    { KEY_S, "keyboard_s", 121, 1 },
    { KEY_D, "keyboard_d", 122, 1 },
    { KEY_F, "keyboard_f", 123, 1 },
    { KEY_G, "keyboard_g", 124, 1 },
    { KEY_H, "keyboard_h", 125, 1 },
    { KEY_J, "keyboard_j", 126, 1 },
    { KEY_K, "keyboard_k", 127, 1 },
    { KEY_L, "keyboard_l", 128, 1 },
    { KEY_SEMICOLON, "keyboard_semicolon", 132, 1 },
    { KEY_APOSTROPHE, "keyboard_apostrophe", 129, 1 },
    { KEY_TILDE, "keyboard_tilde", 30, 1 },
    { KEY_LSHIFT, "keyboard_shift", 255, 2 },
    { KEY_BACKSLASH, "keyboard_slash_back", 99, 1 },
    { KEY_Z, "keyboard_z", 155, 1 },
    { KEY_X, "keyboard_x", 156, 1 },
    { KEY_C, "keyboard_c", 157, 1 },
    { KEY_V, "keyboard_v", 158, 1 },
    { KEY_B, "keyboard_b", 159, 1 },
    { KEY_N, "keyboard_n", 160, 1 },
    { KEY_M, "keyboard_m", 161, 1 },
    { KEY_COMMA, "keyboard_comma", 231, 1 },
    { KEY_PERIOD, "keyboard_period", 197, 1 },
    { KEY_SLASH, "keyboard_slash_forward", 165, 1 },
    { KEY_RSHIFT, "keyboard_shift", 255, 2 },
    { KEY_LALT, "keyboard_alt", 187, 2 },
    { KEY_SPACE, "keyboard_space", 235, 3 },
    { KEY_CAPSLOCK, "keyboard_capslock", 223, 2 },
    { KEY_F1, "keyboard_f1", 18, 1 },
    { KEY_F2, "keyboard_f2", 19, 1 },
    { KEY_F3, "keyboard_f3", 20, 1 },
    { KEY_F4, "keyboard_f4", 21, 1 },
    { KEY_F5, "keyboard_f5", 22, 1 },
    { KEY_F6, "keyboard_f6", 23, 1 },
    { KEY_F7, "keyboard_f7", 24, 1 },
    { KEY_F8, "keyboard_f8", 25, 1 },
    { KEY_F9, "keyboard_f9", 26, 1 },
    { KEY_F10, "keyboard_f10", 27, 1 },
    { KEY_F11, "keyboard_f11", 28, 1 },
    { KEY_F12, "keyboard_f12", 29, 1 },
    { KEY_RCTRL, "keyboard_ctrl", 221, 2 },
    { KEY_RALT, "keyboard_alt", 187, 2 },
    { KEY_HOME, "keyboard_home", 225, 2 },
    { KEY_UP, "keyboard_arrow_up", 166, 1 },
    { KEY_PAGE_UP, "keyboard_page_up", 227, 2 },
    { KEY_LEFT, "keyboard_arrow_left", 169, 1 },
    { KEY_RIGHT, "keyboard_arrow_right", 167, 1 },
    { KEY_END, "keyboard_end", 193, 2 },
    { KEY_DOWN, "keyboard_arrow_down", 168, 1 },
    { KEY_PAGE_DOWN, "keyboard_page_down", 229, 2 },
    { KEY_INSERT, "keyboard_insert", 257, 2 },
    { KEY_DELETE, "keyboard_delete", 191, 2 },

    { MOUSE_LEFT, "mouse_left", 77, 1 },
    { MOUSE_RIGHT, "mouse_right", 78, 1 },
    { MOUSE_MIDDLE, "mouse_scroll", 79, 1 },
    { INPUT_WHEEL_UP, "mouse_scroll_up", 80, 1 },
    { INPUT_WHEEL_DOWN, "mouse_scroll_down", 81, 1 },

    { PAD_A, "xbox_button_a", 4, 1 },
    { PAD_B, "xbox_button_b", 5, 1 },
    { PAD_X, "xbox_button_x", 6, 1 },
    { PAD_Y, "xbox_button_y", 7, 1 },
    { PAD_BACK, "xbox_button_back", 0, 0 },
    { PAD_GUIDE, "xbox_guide", 0, 0 },
    { PAD_START, "xbox_button_start", 0, 0 },
    { PAD_LSTICK, "xbox_ls", 220, 1 },
    { PAD_RSTICK, "xbox_rs", 288, 1 },
    { PAD_LB, "xbox_lb", 553, 1 },
    { PAD_RB, "xbox_rb", 554, 1 },
    { PAD_UP, "xbox_dpad_up", 69, 1 },
    { PAD_DOWN, "xbox_dpad_down", 71, 1 },
    { PAD_LEFT, "xbox_dpad_left", 72, 1 },
    { PAD_RIGHT, "xbox_dpad_right", 70, 1 },
    { PAD_LSTICK_LEFT, "xbox_stick_l_left", 216, 1 },
    { PAD_LSTICK_RIGHT, "xbox_stick_l_right", 214, 1 },
    { PAD_LSTICK_UP, "xbox_stick_l_up", 213, 1 },
    { PAD_LSTICK_DOWN, "xbox_stick_l_down", 215, 1 },
    { PAD_RSTICK_LEFT, "xbox_stick_r_left", 284, 1 },
    { PAD_RSTICK_RIGHT, "xbox_stick_r_right", 282, 1 },
    { PAD_RSTICK_UP, "xbox_stick_r_up", 281, 1 },
    { PAD_RSTICK_DOWN, "xbox_stick_r_down", 283, 1 },
    { PAD_LT, "xbox_lt", 551, 1 },
    { PAD_RT, "xbox_rt", 552, 1 },
};

static const Color sWhite = { 0xFF, 0xFF, 0xFF };
static const Color sBlack = { 0, 0, 0 };

static Drawn sDrawn[ARRAY_COUNT(sPrompts)];
static u8 *sSheet;
static s32 sSheetWidth, sSheetHeight;
static bool sSheetMissing;

static const Picture *vector_picture(s32 index, f32 lines)
{
    char path[PATH_LENGTH_MAX];

    snprintf(path, sizeof(path), "data/prompts/%s.svg", sPrompts[index].vector);
    return image_get_svg(&sDrawn[index].vector, path, lines);
}

static bool sheet_loaded(void)
{
    if ((sSheet == NULL) && !sSheetMissing)
    {
        sSheet = imagefile_load(SHEET_PATH, &sSheetWidth, &sSheetHeight);
        sSheetMissing = (sSheet == NULL);
    }
    return sSheet != NULL;
}

static const Picture *pixel_picture(s32 index)
{
    const Prompt *prompt = &sPrompts[index];
    Drawn *drawn = &sDrawn[index];
    s32 width = prompt->widthInTiles * TILE_SIZE;
    s32 left = (prompt->firstTile % SHEET_COLUMNS) * TILE_SIZE;
    s32 top = (prompt->firstTile / SHEET_COLUMNS) * TILE_SIZE;
    u8 *pixels;
    s32 x, y;

    if (drawn->pixel.pixels != NULL)
        return &drawn->pixel;
    if (drawn->noPixel)
        return NULL;

    if ((prompt->widthInTiles == 0) || !sheet_loaded() || (left + width > sSheetWidth) ||
        (top + TILE_SIZE > sSheetHeight))
    {
        drawn->noPixel = true;
        return NULL;
    }
    pixels = (u8 *)malloc(width * TILE_SIZE * IMAGE_IA16_BYTES);
    if (pixels == NULL)
    {
        drawn->noPixel = true;
        return NULL;
    }

    for (y = 0; y < TILE_SIZE; y++)
    {
        for (x = 0; x < width; x++)
        {
            u8 alpha = sSheet[((((top + y) * sSheetWidth) + left + x) * IMAGE_RGBA32_BYTES) + IMAGE_RGBA32_ALPHA];

            memset(&pixels[((y * width) + x) * IMAGE_IA16_BYTES], alpha, IMAGE_IA16_BYTES);
        }
    }

    drawn->pixel.pixels = pixels;
    drawn->pixel.width = width;
    drawn->pixel.height = TILE_SIZE;
    return &drawn->pixel;
}

static void key_caption(const char *text, f32 x, f32 middle, f32 width, Color colour, u8 alpha)
{
    f32 size = MIN(FONT_LABEL_SIZE, width / MAX(hud_get_game_string_width(text), 1.0f));

    setTintAlpha(colour.r, colour.g, colour.b, 0, 0, 0, alpha);
    font_draw_text_scaled(x, middle - (HINT_PLAIN_RISE * size), size, text);
}

static void draw_key(InputCode code, f32 x, f32 y, f32 size, f32 room, Color colour, u8 alpha, bool shadowed)
{
    f32 unitX = draw2d_hud_unit_x();
    f32 unitY = draw2d_hud_unit_y();
    const Picture *picture = prompts_get_picture(code, size * unitY);
    f32 shadow = KEY_SHADOW * unitY;
    f32 halfWidth, halfHeight;

    if (!code || !alpha)
        return;

    if (code & INPUT_HOLD)
    {
        key_caption("HOLD", x, y - size * 0.4f, room, colour, alpha);
        y += size * 0.2f;
        size *= 0.65f;
    }
    if (picture == NULL)
    {
        key_caption(input_code_label(code & ~INPUT_HOLD), x, y, room, colour, alpha);
        return;
    }

    halfHeight = (size / 2) * unitY;
    halfWidth = (size / 2) * unitX * picture->width / picture->height;
    x = draw2d_hud_x(x);
    y = draw2d_hud_y(y);
    draw2d_begin_shapes();
    gDPSetTexturePersp(gpDisplayList++, G_TP_NONE);
    gDPSetTextureFilter(gpDisplayList++, configModernHud ? G_TF_BILERP : G_TF_POINT);
    if (shadowed)
    {
        draw2d_colour(sBlack, alpha);
        image_draw(picture, x - halfWidth + shadow, y - halfHeight + shadow, x + halfWidth + shadow,
                   y + halfHeight + shadow);
    }
    draw2d_colour(colour, alpha);
    image_draw(picture, x - halfWidth, y - halfHeight, x + halfWidth, y + halfHeight);
    gDPPipeSync(gpDisplayList++);
}

static f32 hint_text(const char *string, f32 x, f32 middle, f32 size, bool drawn)
{
    if (drawn)
    {
        setTintAlpha(sWhite.r, sWhite.g, sWhite.b, sWhite.r, sWhite.g, sWhite.b, 0xFF);
        font_draw_hint(x, middle - (FONT_HINT_CAP * size / 2), size, string, FONT_LEFT);
    }
    return font_hint_width(size, string);
}

static f32 hint_key(InputCode code, f32 x, f32 middle, f32 size, bool drawn)
{
    f32 height = HINT_KEY * size;
    const Picture *picture = prompts_get_picture(code, height * draw2d_hud_unit_y());
    f32 width, prefix = 0.0f;

    if (picture == NULL)
        return hint_text(input_code_label(code), x, middle, size, drawn);

    if (code & INPUT_HOLD)
        prefix = hint_text("HOLD", x, middle, size, drawn) + MENUKIT_ICON_TEXT_GAP * size;
    width = (height * picture->width) / picture->height;
    if (drawn)
        draw_key(code & ~INPUT_HOLD, x + prefix + (width / 2), middle, height, width, sWhite, 0xFF, true);
    return prefix + width;
}

static InputCode hint_code(s16 player, s32 action)
{
    return (player < 0) ? input_prompt_code(action) : input_player_prompt(player, action);
}

static f32 hint_row(s16 player, const MenuButton *hints, s32 count, f32 x, f32 size, bool drawn)
{
    s32 i, key;

    for (i = 0; i < count; i++)
    {
        for (key = 0; key < ARRAY_COUNT(hints[i].actions); key++)
            if (hints[i].actions[key] >= 0)
                x += hint_key(hint_code(player, hints[i].actions[key]), x, HINT_MIDDLE, size, drawn) +
                     MENUKIT_ICON_GAP * size;
        if (hints[i].actions[0] >= 0)
            x += MENUKIT_ICON_TEXT_GAP * size;
        x += hint_text(hints[i].text, x, HINT_MIDDLE, size, drawn);
        x += (i < count - 1) ? MENUKIT_BUTTON_GAP * size : 0.0f;
    }
    return x;
}

static f32 item_hint_row(InputCode first, InputCode second, f32 x, f32 middle, f32 size, bool drawn)
{
    f32 gap = MENUKIT_ICON_TEXT_GAP * size;

    if (first == 0)
        return x + hint_text("AUTOMATIC", x, middle, size, drawn);

    if (!((first | second) & INPUT_HOLD))
        x += hint_text("PRESS", x, middle, size, drawn) + gap;
    x += hint_key(first, x, middle, size, drawn) + gap;
    if (second != 0)
    {
        x += hint_text("OR", x, middle, size, drawn) + gap;
        x += hint_key(second, x, middle, size, drawn) + gap;
    }
    return x + hint_text("TO USE", x, middle, size, drawn);
}

static void item_hint_back(f32 x, f32 middle, f32 width)
{
    f32 half = (width / 2) + ITEM_HINT_PAD;
    s32 left = (s32)(draw2d_hud_x(x - half) * RDP_SUBPIXELS);
    s32 right = (s32)(draw2d_hud_x(x + half) * RDP_SUBPIXELS);
    s32 top = (s32)(draw2d_hud_y(middle - ITEM_HINT_HALF) * RDP_SUBPIXELS);
    s32 bottom = (s32)(draw2d_hud_y(middle + ITEM_HINT_HALF) * RDP_SUBPIXELS);

    draw2d_begin_shapes();
    draw2d_colour(sBlack, ITEM_HINT_ALPHA);
    gSPTextureRectangle(gpDisplayList++, left, top, right, bottom, G_TX_RENDERTILE, 0, 0, 1, 1);
}

static void draw_plain_hints(s16 player, const MenuButton *hints, s32 count)
{
    char line[HINT_LENGTH_MAX] = "";
    f32 size = FONT_LABEL_SIZE;
    s32 length = 0;
    s32 i, key;

    for (i = 0; i < count; i++)
    {
        for (key = 0; key < ARRAY_COUNT(hints[i].actions); key++)
        {
            if (hints[i].actions[key] < 0)
                continue;
            length += snprintf(line + length, sizeof(line) - length, "%s ",
                               input_code_label(hint_code(player, hints[i].actions[key])));
            length = MIN(length, (s32)sizeof(line) - 1);
        }
        length += snprintf(line + length, sizeof(line) - length, "%s%s", hints[i].text, (i < count - 1) ? "   " : "");
        length = MIN(length, (s32)sizeof(line) - 1);
    }
    if (!configModernHud)
    {
        /* The bitmap font clips at the edges of the 320-wide layout, even on a widescreen display. */
        f32 room = SCREEN_WIDTH - (2 * HINT_PLAIN_MARGIN);
        f32 width;

        font_to_capitals(line);
        width = hud_get_game_string_width(line);
        if (width * size > room)
            size = room / width;
    }
    setTintAlpha(sWhite.r, sWhite.g, sWhite.b, sWhite.r, sWhite.g, sWhite.b, 0xFF);
    font_draw_text_scaled(SCREEN_WIDTH / 2, HINT_MIDDLE - HINT_PLAIN_RISE, size, line);
}

const Picture *prompts_get_picture(InputCode code, f32 lines)
{
    s32 i;

    code &= ~INPUT_HOLD;
    for (i = 0; i < ARRAY_COUNT(sPrompts); i++)
        if (sPrompts[i].code == code)
            return configModernHud ? vector_picture(i, lines) : pixel_picture(i);
    return NULL;
}

void prompts_draw_key(s32 action, f32 x, f32 y, f32 size, f32 strength)
{
    draw_key(input_player_prompt(gPlayerNum, action), x, y, size, size * 2, sWhite, (u8)(0xFF * MAX(strength, 0.0f)),
             true);
}

void prompts_draw_key_tinted(s32 action, f32 x, f32 y, f32 size, Color colour, u8 alpha)
{
    draw_key(input_player_prompt(gPlayerNum, action), x, y, size, size + 2, colour, alpha, false);
}

void prompts_draw_computer_key(f32 x, f32 y)
{
    InputCode code = input_player_prompt(gPlayerNum, ACT_USE);
    const Picture *picture = prompts_get_picture(code, PAGE_KEY_HEIGHT * draw2d_hud_unit_y());
    f32 size = PAGE_KEY_HEIGHT;

    if (picture != NULL)
        size = MIN(size, PAGE_KEY_WIDTH * picture->height / picture->width);
    draw_key(code, x, y, size, PAGE_KEY_WIDTH, sWhite, 0xFF, false);
}

void prompts_draw_hints(s16 player, const MenuButton *hints, s32 count)
{
    draw2d_anchor(SIDE_CENTRE, RISE_BOTTOM);
    if (font_prepare_hint())
    {
        f32 width = hint_row(player, hints, count, 0.0f, 1.0f, false);
        f32 room = SCREEN_WIDTH - 2 * HINT_PLAIN_MARGIN;
        f32 size = (width > room) ? room / width : 1.0f;

        hint_row(player, hints, count, (SCREEN_WIDTH - width * size) / 2, size, true);
    }
    else
        draw_plain_hints(player, hints, count);
    draw2d_side(SIDE_FILL);
}

void prompts_draw_item_hint(f32 x, f32 middle, f32 room, bool automatic)
{
    InputCode first = 0, second = 0;
    f32 width, size;

    if (!automatic)
    {
        first = input_player_prompt(gPlayerNum, ACT_USE_ITEM);
        second = input_player_prompt(gPlayerNum, ACT_FIRE);
        if (first == 0)
            first = second;
        if (first == 0)
            return;
        if (second == first)
            second = 0;
    }

    room -= 2 * ITEM_HINT_PAD;
    if (font_prepare_hint())
    {
        width = item_hint_row(first, second, 0.0f, middle, 1.0f, false);
        size = MIN(1.0f, room / width);
        item_hint_back(x, middle, width * size);
        item_hint_row(first, second, x - (width * size / 2), middle, size, true);
    }
    else
    {
        char line[HINT_LENGTH_MAX];
        const char *press = ((first | second) & INPUT_HOLD) ? "" : "PRESS ";

        if (automatic)
            snprintf(line, sizeof(line), "AUTOMATIC");
        else if (second != 0)
            snprintf(line, sizeof(line), "%s%s OR %s TO USE", press, input_code_label(first), input_code_label(second));
        else
            snprintf(line, sizeof(line), "%s%s TO USE", press, input_code_label(first));
        font_to_capitals(line);
        width = hud_get_game_string_width(line);
        size = MIN(FONT_LABEL_SIZE, room / width);
        item_hint_back(x, middle, width * size);
        setTintAlpha(sWhite.r, sWhite.g, sWhite.b, sWhite.r, sWhite.g, sWhite.b, 0xFF);
        font_draw_text_scaled(x, middle - (HINT_PLAIN_RISE * size), size, line);
    }
}
