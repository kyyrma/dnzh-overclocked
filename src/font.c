#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "imstb_truetype.h"

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/1A7C0.h"
#include "code0/4600.h"
#include "code0/7FCE0.h"

#include "configfile.h"
#include "draw2d.h"
#include "file.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "image.h"
#include "font.h"

#define FIRST_GLYPH    32
#define GLYPH_COUNT    95
#define ATLAS_COLUMNS  16
#define ATLAS_ROWS     ((GLYPH_COUNT + ATLAS_COLUMNS - 1) / ATLAS_COLUMNS)
#define GLYPH_PADDING  2.0f
#define CELL_MARGIN_X  (2 * GLYPH_PADDING)
#define CELL_MARGIN_Y  (4 * GLYPH_PADDING) /* one above the capitals, three below the baseline for descenders */
#define SCRATCH_PLANES 3 /* a glyph's coverage, then that dilated along x, then along y for its outline */
#define BAKE_TOLERANCE 0.01f
#define TRADEMARK      0x2122

#define MENU_BAKED_LINES  12.0f
#define SCREEN_OVERSAMPLE 2.0f
#define SCREEN_WIDENING   1.25f
#define TEXT_CAP_INSET    2

/* the camera the game's 3D menu letters are drawn through, and their capitals' height in model units */
#define LETTERS_EYE_DISTANCE     90.0f
#define LETTERS_HALF_FOV_DEGREES (37.0f / 2.0f)
#define LETTERS_WORLD_SCALE      0.25f
#define LETTERS_MODEL_UNITS      4.0f
#define LETTERS_HORIZON          120.0f
#define LETTERS_CAP              20.3f
#define MENU_LETTER_DEPTH        200

#define GAME_GLYPH_OVERLAP 1
#define TEXT_SHADE_FULL    0xFF

typedef struct {
    const char *path;
    char sizedBy;
    f32 height;
    f32 cellWidth;
    f32 fixedAdvance;
    f32 tracking;
    f32 wordSpacing;
    f32 drop;
    f32 outline;
    bool gameCharacters;
} Face;

typedef struct {
    const Face *face;
    u8 *file;
    stbtt_fontinfo info;
    u8 *pixels;
    s32 cellWidth, cellHeight;
    f32 pixelsPerUnit;
    f32 scale;
    s16 advances[GLYPH_COUNT][GLYPH_COUNT + 1];
    bool missing;
    bool rebaked;
} Font;

typedef struct {
    f32 x, y;
    f32 unitX, unitY;
    f32 turn;
} Placement;

static const Face sDigitFace = {
    .path = "data/fonts/DigitTech7-Italic.ttf",
    .sizedBy = '0',
    .height = 14.0f,
    .cellWidth = 11.0f,
    .fixedAdvance = 11.0f,
};

static const Face sTextFace = {
    .path = "data/fonts/LiberationSans-Bold.ttf",
    .sizedBy = 'H',
    .height = 9.0f,
    .cellWidth = 14.0f,
    .tracking = 0.5f,
    .wordSpacing = 1.0f,
    .drop = 4.5f,
};

static const Face sMenuFace = {
    .path = "data/fonts/StardosStencil-Bold.ttf",
    .sizedBy = 'H',
    .height = 20.0f,
    .cellWidth = 30.0f,
    .outline = 0.8f,
};

static const Face sScreenFace = {
    .path = "data/fonts/Aldrich-Regular.ttf",
    .sizedBy = 'H',
    .height = 9.0f,
    .cellWidth = 14.0f,
    .tracking = 1.0f,
    .wordSpacing = 3.0f,
    .outline = 0.8f,
    .gameCharacters = true,
};

static Font sDigits = { &sDigitFace };
static Font sText = { &sTextFace };
static Font sMenu = { &sMenuFace };
static Font sScreen = { &sScreenFace };
static Font sHint = { &sScreenFace };

static u32 sBakedHeight;
static s32 sBakedLines;

static s32 codepoint_of(const Font *font, char character)
{
    if (!font->face->gameCharacters)
        return character;
    if ((character == '@') || (character == '^'))
        return TRADEMARK;
    return ((character >= 'a') && (character <= 'z')) ? character - 'a' + 'A' : character;
}

static bool load(Font *font)
{
    size_t size;
    s32 glyph, next, advance, bearing;

    if (font->missing)
        return false;
    if (font->file != NULL)
        return true;

    font->file = (u8 *)file_read(font->face->path, &size);
    if ((font->file != NULL) && !stbtt_InitFont(&font->info, font->file, 0))
    {
        free(font->file);
        font->file = NULL;
    }
    font->missing = (font->file == NULL);
    if (font->missing)
        return false;

    for (glyph = 0; glyph < GLYPH_COUNT; glyph++)
    {
        s32 codepoint = codepoint_of(font, FIRST_GLYPH + glyph);

        stbtt_GetCodepointHMetrics(&font->info, codepoint, &advance, &bearing);
        for (next = 0; next <= GLYPH_COUNT; next++)
            font->advances[glyph][next] =
                advance + stbtt_GetCodepointKernAdvance(&font->info, codepoint,
                                                        (next > 0) ? codepoint_of(font, FIRST_GLYPH + next - 1) : 0);
    }
    return true;
}

static f32 advance_of(const Font *font, char character, char next)
{
    u8 glyph = character - FIRST_GLYPH;
    u8 after = next - FIRST_GLYPH;
    s32 advance;

    if (glyph >= GLYPH_COUNT)
        return 0.0f;
    if (font->face->fixedAdvance > 0.0f)
        return font->face->fixedAdvance;

    advance = font->advances[glyph][(after < GLYPH_COUNT) ? after + 1 : 0];
    return ((advance * font->scale) / font->pixelsPerUnit) + font->face->tracking +
           ((character == ' ') ? font->face->wordSpacing : 0.0f);
}

static f32 width_of(const Font *font, const char *text)
{
    f32 width = 0.0f;

    for (; *text != 0; text++)
        width += advance_of(font, text[0], text[1]);
    return width;
}

static u8 max_within(const u8 *values, s32 count, s32 stride, s32 at, s32 radius)
{
    u8 best = 0;
    s32 i;

    for (i = MAX(at - radius, 0); i <= MIN(at + radius, count - 1); i++)
        best = MAX(best, values[i * stride]);
    return best;
}

static void dilate(const u8 *shape, u8 *across, u8 *spread, s32 width, s32 height, s32 radius)
{
    s32 x, y;

    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++)
            across[(y * width) + x] = max_within(&shape[y * width], width, 1, x, radius);
    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++)
            spread[(y * width) + x] = max_within(&across[x], height, width, y, radius);
}

static void bake_glyph(Font *font, s32 glyph, s32 baseline, u8 *glyphShape)
{
    s32 codepoint = codepoint_of(font, FIRST_GLYPH + glyph);
    s32 cellX = (glyph % ATLAS_COLUMNS) * font->cellWidth;
    s32 cellY = (glyph / ATLAS_COLUMNS) * font->cellHeight;
    s32 atlasWidth = ATLAS_COLUMNS * font->cellWidth;
    s32 advance, bearing, x0, y0, left, top, width, height, x, y;
    s32 cell = font->cellWidth * font->cellHeight;
    s32 radius = (s32)ceilf(font->face->outline * font->pixelsPerUnit);
    u8 *coverage, *spread = glyphShape;

    stbtt_GetCodepointHMetrics(&font->info, codepoint, &advance, &bearing);
    coverage = stbtt_GetCodepointBitmap(&font->info, font->scale, font->scale, codepoint, &width, &height, &x0, &y0);
    if (coverage == NULL)
        return;

    left = x0 + (s32)((font->face->fixedAdvance > 0.0f) ? (font->cellWidth - (advance * font->scale)) / 2
                                                        : GLYPH_PADDING * font->pixelsPerUnit);
    top = baseline + y0;
    memset(glyphShape, 0, cell);
    for (y = 0; y < height; y++)
    {
        for (x = 0; x < width; x++)
        {
            s32 px = left + x;
            s32 py = top + y;

            if ((px >= 0) && (px < font->cellWidth) && (py >= 0) && (py < font->cellHeight))
                glyphShape[(py * font->cellWidth) + px] = coverage[(y * width) + x];
        }
    }
    stbtt_FreeBitmap(coverage, NULL);

    if (radius > 0)
    {
        spread = glyphShape + (2 * cell);
        dilate(glyphShape, glyphShape + cell, spread, font->cellWidth, font->cellHeight, radius);
    }
    for (y = 0; y < font->cellHeight; y++)
    {
        for (x = 0; x < font->cellWidth; x++)
        {
            u8 shape = glyphShape[(y * font->cellWidth) + x];
            u8 cover = spread[(y * font->cellWidth) + x];
            u8 *texel = &font->pixels[(((cellY + y) * atlasWidth) + cellX + x) * IMAGE_IA16_BYTES];

            texel[0] = (radius > 0) ? ((cover > 0) ? (shape * 255) / cover : 0) : 255;
            texel[1] = cover;
        }
    }
}

static bool bake(Font *font, f32 pixelsPerUnit)
{
    s32 cellWidth = (s32)ceilf((font->face->cellWidth + CELL_MARGIN_X) * pixelsPerUnit);
    s32 cellHeight = (s32)ceilf((font->face->height + CELL_MARGIN_Y) * pixelsPerUnit);
    s32 bytes, x0, y0, x1, y1, glyph, baseline;
    u8 *scratch, *pixels;

    if (!gfx_prepare_texture(ATLAS_COLUMNS * cellWidth, ATLAS_ROWS * cellHeight))
        return false;
    bytes = ATLAS_COLUMNS * cellWidth * ATLAS_ROWS * cellHeight * IMAGE_IA16_BYTES;
    scratch = (u8 *)malloc(cellWidth * cellHeight * SCRATCH_PLANES);
    pixels = (scratch != NULL) ? (u8 *)realloc(font->pixels, bytes) : NULL;

    if (pixels == NULL)
    {
        free(scratch);
        font->missing = true;
        return false;
    }

    font->pixels = pixels;
    font->pixelsPerUnit = pixelsPerUnit;
    font->cellWidth = cellWidth;
    font->cellHeight = cellHeight;
    memset(font->pixels, 0, bytes);

    stbtt_GetCodepointBox(&font->info, font->face->sizedBy, &x0, &y0, &x1, &y1);
    font->scale = (font->face->height * pixelsPerUnit) / (y1 - y0);
    baseline = (s32)(((GLYPH_PADDING + font->face->height) * pixelsPerUnit) + (y0 * font->scale));
    for (glyph = 0; glyph < GLYPH_COUNT; glyph++)
        bake_glyph(font, glyph, baseline, scratch);
    free(scratch);

    font->rebaked = true;
    return true;
}

static bool prepare(Font *font, f32 pixelsPerUnit)
{
    if (!load(font))
        return false;
    if (fabsf(pixelsPerUnit - font->pixelsPerUnit) > BAKE_TOLERANCE)
        return bake(font, pixelsPerUnit);
    return true;
}

static void bind_atlas(Font *font)
{
    if (font->rebaked)
        image_forget_texture(font->pixels);
    image_load_texture(font->pixels, ATLAS_COLUMNS * font->cellWidth, G_IM_FMT_IA, G_IM_SIZ_16b);
    font->rebaked = false;
    gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEIA_PRIM, G_CC_PASS2);
}

static void draw_glyph(const Font *font, char character, const Placement *at, f32 offset, f32 advance)
{
    s32 glyph = character - FIRST_GLYPH;
    f32 middle = at->x + ((offset + (advance / 2)) * at->unitX);
    f32 left = middle - ((GLYPH_PADDING + (advance / 2)) * at->unitX * at->turn);
    f32 top = at->y + ((font->face->drop - GLYPH_PADDING) * at->unitY);
    f32 right = left + ((font->cellWidth / font->pixelsPerUnit) * at->unitX * at->turn);
    f32 bottom = top + ((font->cellHeight / font->pixelsPerUnit) * at->unitY);
    s32 s, t;

    if ((glyph <= 0) || (glyph >= GLYPH_COUNT))
        return;

    s = (glyph % ATLAS_COLUMNS) * font->cellWidth;
    t = (glyph / ATLAS_COLUMNS) * font->cellHeight;

    image_draw_rect(ATLAS_COLUMNS * font->cellWidth, ATLAS_ROWS * font->cellHeight, left, top, right, bottom, s, t,
                    s + font->cellWidth, t + font->cellHeight);
}

static void draw(Font *font, const Placement *at, const char *text, FontAlign align)
{
    f32 offset = 0.0f;

    if (align == FONT_CENTRE)
        offset = -width_of(font, text) / 2;
    if (align == FONT_RIGHT)
        offset = -width_of(font, text);

    bind_atlas(font);
    for (; *text != 0; text++)
    {
        f32 advance = advance_of(font, text[0], text[1]);

        draw_glyph(font, *text, at, offset, advance);
        offset += advance;
    }
}

static f32 hud_density(void)
{
    return draw2d_hud_unit_y() * gfx_current_dimensions.height / gScreenHeight;
}

static bool draw_on_hud(Font *font, f32 x, f32 y, f32 wide, f32 tall, const char *text, FontAlign align)
{
    Placement at;

    at.unitX = draw2d_hud_unit_x();
    at.unitY = draw2d_hud_unit_y();
    at.turn = 1.0f;
    if (!prepare(font, hud_density()))
        return false;

    at.x = draw2d_hud_x(x);
    at.y = draw2d_hud_y(y);
    at.unitX *= wide;
    at.unitY *= tall;
    draw(font, &at, text, align);
    gDPSetCombineMode(gpDisplayList++, G_CC_GAME_TWO_COLOUR, G_CC_PASS2);
    return true;
}

static bool draw_game_placed(Font *font, s16 x, s16 y, const char *text)
{
    bool centred = (x == GAME_CENTRED_X);

    if (!configModernHud)
        return false;
    return draw_on_hud(font, centred ? (SCREEN_WIDTH / 2) : x, y, 1.0f, 1.0f, text, centred ? FONT_CENTRE : FONT_LEFT);
}

static bool prepare_menu(void)
{
    return prepare(&sMenu, gfx_current_dimensions.height / (MENU_BAKED_LINES * sMenuFace.height));
}

static bool prepare_screen(void)
{
    return configModernHud && prepare(&sScreen, SCREEN_OVERSAMPLE * gfx_current_dimensions.height / gScreenHeight);
}

static void draw_screen_ttf(const Placement *at, const char *text, FontAlign align)
{
    gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
    draw(&sScreen, at, text, align);
}

static s32 game_align(FontAlign align)
{
    return (align == FONT_RIGHT) ? GAME_ALIGN_RIGHT : (align == FONT_CENTRE) ? GAME_ALIGN_CENTRE : 0;
}

static FontAlign align_of_game(s32 align)
{
    return (align & GAME_ALIGN_RIGHT) ? FONT_RIGHT : (align & GAME_ALIGN_CENTRE) ? FONT_CENTRE : FONT_LEFT;
}

/* The title screen uses 320 by 480 pixels. Keep the same bitmap proportions in a pause menu
   even though a level uses a different framebuffer. Each glyph fits in one texture. */
static void draw_menu_glyph(const ScreenImage *glyph, f32 x, f32 middle, f32 scaleX)
{
    f32 unitX = (f32)gScreenWidth / SCREEN_WIDTH;
    f32 unitY = (f32)gScreenHeight / (2 * SCREEN_HEIGHT);
    f32 half = glyph->height * unitY / 2;
    f32 y = middle * gScreenHeight / SCREEN_HEIGHT;

    gDPLoadTLUT_pal256(gpDisplayList++, glyph->palette);
    image_load_texture(glyph->texture, glyph->width, G_IM_FMT_CI, G_IM_SIZ_8b);
    image_draw_rect(glyph->width, glyph->height, x * unitX, y - half, (x + glyph->width * scaleX) * unitX, y + half, 0,
                    0, glyph->width, glyph->height);
}

static void draw_bitmap_text(s32 font, f32 x, f32 y, u8 *text, s32 align, bool menu, f32 scaleX)
{
    ScreenImage *glyphs = getFontGlyphs(font);
    s8 *glyphOf = getFontGlyphIndex(font);
    s8 *advance = getFontGlyphAdvance(font);
    u8 i;

    if (align & GAME_ALIGN_CENTRE)
        x -= (gameStringWidth(text, font) / 2) * scaleX;
    if (align & GAME_ALIGN_RIGHT)
        x -= gameStringWidth(text, font) * scaleX;

    for (i = *text++; i != 0; i = *text++)
    {
        if ((i < FIRST_GLYPH) || (i >= FIRST_GLYPH + GLYPH_COUNT))
            continue;
        i -= FIRST_GLYPH;
        if (glyphOf[i] != -1)
        {
            ScreenImage *glyph = &glyphs[glyphOf[i]];

            if (menu)
                draw_menu_glyph(glyph, x, y, scaleX);
            else
                drawScreenImage(glyph, glyph->palette, x, y, 1.0f);
        }
        x += (advance[i] - GAME_GLYPH_OVERLAP) * scaleX;
    }
}

static f32 hint_size(void)
{
    return FONT_HINT_CAP / sScreenFace.height;
}

/* Bake full-screen fonts behind the opening logos and on resize to avoid a hitch on first use. */
void font_frame(void)
{
    f32 whole = (f32)gfx_current_dimensions.height / SCREEN_HEIGHT;

    if (!configModernHud || ((gfx_current_dimensions.height == sBakedHeight) && (gScreenHeight == sBakedLines)))
        return;
    sBakedHeight = gfx_current_dimensions.height;
    sBakedLines = gScreenHeight;

    prepare(&sDigits, whole);
    prepare(&sText, whole);
    prepare_menu();
    if (prepare_screen())
        prepare(&sHint, whole);
}

bool font_draw_digits(s16 x, s16 y, const char *text)
{
    return draw_game_placed(&sDigits, x, y, text);
}

bool font_draw_text(s16 x, s16 y, const char *text)
{
    return draw_game_placed(&sText, x, y, text);
}

s32 font_glyph_edge(s32 x, f32 width)
{
    f32 pixels = ((x - (SCREEN_WIDTH / 2)) * (gViewportScaleX / (SCREEN_WIDTH / 2))) + gViewportTransX + width;

    return (s32)lroundf(pixels * RDP_SUBPIXELS);
}

/* the game's string drawers take no scale, so its viewport is scaled around the text for one call */
void font_draw_scaled_game(f32 x, f32 y, f32 size, char *text, void (*drawGame)(s16, s16, char *))
{
    f32 scaleX = gViewportScaleX;
    f32 scaleY = gViewportScaleY;
    f32 transX = gViewportTransX;
    f32 transY = gViewportTransY;

    gViewportTransX = draw2d_hud_x(x);
    gViewportTransY = draw2d_hud_y(y);
    gViewportScaleX *= size;
    gViewportScaleY *= size;
    drawGame(GAME_CENTRED_X, SCREEN_HEIGHT / 2, text);
    gViewportScaleX = scaleX;
    gViewportScaleY = scaleY;
    gViewportTransX = transX;
    gViewportTransY = transY;
}

void font_draw_text_scaled(f32 x, f32 y, f32 size, const char *text)
{
    if (!configModernHud || !draw_on_hud(&sText, x, y, size, size, text, FONT_CENTRE))
        font_draw_scaled_game(x, y, size, (char *)text, drawString);
}

bool font_draw_digits_scaled(f32 x, f32 y, f32 size, const char *text)
{
    return configModernHud && draw_on_hud(&sDigits, x, y, size, size, text, FONT_CENTRE);
}

bool font_prepare_hint(void)
{
    return configModernHud && prepare(&sHint, hud_density());
}

f32 font_hint_width(f32 size, const char *text)
{
    if (!font_prepare_hint())
        return -1.0f;
    return width_of(&sHint, text) * hint_size() * SCREEN_WIDENING * size;
}

bool font_draw_hint(f32 x, f32 y, f32 size, const char *text, FontAlign align)
{
    if (!font_prepare_hint())
        return false;
    gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
    return draw_on_hud(&sHint, x, y, hint_size() * SCREEN_WIDENING * size, hint_size() * size, text, align);
}

bool font_draw_menu(f32 x, f32 y, f32 capWidth, f32 capHeight, f32 turn, const char *text, FontAlign align)
{
    Placement at;

    if (!prepare_menu())
        return false;

    at.x = x;
    at.y = y;
    at.unitX = capWidth / sMenuFace.height;
    at.unitY = capHeight / sMenuFace.height;
    at.turn = turn;
    draw(&sMenu, &at, text, align);
    return true;
}

void font_draw_object(MenuObject *object)
{
    s32 font = MENU_OBJECT_FONT(object);
    s32 x = MENU_OBJECT_X(object), y = MENU_OBJECT_Y(object);
    s32 align = MENU_OBJECT_ALIGN(object);
    u8 *text = (u8 *)MENU_OBJECT_TEXT(object);

    beginGameText(MENU_OBJECT_TEXT_FLAGS(object), MENU_OBJECT_TEXT_ALPHA(object), MENU_OBJECT_TEXT_SHADE(object), 0);
    if ((font == GAME_FONT_SCREEN) && prepare_screen())
    {
        f32 wide = ((f32)SCREEN_HEIGHT / gScreenHeight) * SCREEN_WIDENING;
        Placement at = { x, y - SPRITE_TOP_INSET + TEXT_CAP_INSET, wide, 1.0f, 1.0f };

        Anchor before = draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
        draw_screen_ttf(&at, (char *)text, align_of_game(align));
        draw2d_restore(before);
    }
    else
    {
        /* The title places its trademark against the logo, which keeps its 4:3 shape on a
           wide screen. Other screens lay the original glyphs out across the whole picture. */
        bool title = gGameState == GAME_STATE_TITLE;
        Anchor before = { 0 };

        if (title)
            before = draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
        draw_bitmap_text(font, x, y, text, align, false, 1.0f);
        if (title)
            draw2d_restore(before);
    }
    endGameText();
}

f32 font_screen_text_width(const char *text)
{
    if (prepare_screen())
        return width_of(&sScreen, text) * hint_size() * SCREEN_WIDENING;
    return gameStringWidth((u8 *)text, GAME_FONT_SCREEN);
}

void font_draw_screen_text(f32 x, f32 middle, const char *text, FontAlign align, f32 scaleX, u8 r, u8 g, u8 b, u8 a)
{
    beginGameText(0, a, TEXT_SHADE_FULL, 0);
    gDPSetPrimColor(gpDisplayList++, 0, 0, r, g, b, a);
    if (prepare_screen())
    {
        f32 unitX = (f32)gScreenWidth / SCREEN_WIDTH;
        f32 unitY = (f32)gScreenHeight / SCREEN_HEIGHT;
        Placement at = { x * unitX, (middle - FONT_HINT_CAP / 2) * unitY,
                         hint_size() * SCREEN_WIDENING * unitX * scaleX, hint_size() * unitY, 1.0f };

        draw_screen_ttf(&at, text, align);
    }
    else
        draw_bitmap_text(GAME_FONT_SCREEN, x, middle, (u8 *)text, game_align(align), true, scaleX);
    endGameText();
}

void font_draw_menu_letters(const char *text, f32 x, f32 y, f32 scale, FontAlign align, u8 r, u8 g, u8 b, u8 a)
{
    MenuObject *drawn = gDrawnMenuObject;
    MenuObject letters;

    Bmemset(&letters, 0, sizeof(letters));
    MENU_OBJECT_X(&letters) = x;
    MENU_OBJECT_Y(&letters) = y;
    MENU_OBJECT_DEPTH(&letters) = MENU_LETTER_DEPTH;
    MENU_OBJECT_SCALE(&letters) = scale;
    MENU_OBJECT_TEXT(&letters) = (void *)text;
    MENU_OBJECT_ALIGN(&letters) = game_align(align);
    MENU_OBJECT_COLOUR(&letters).r = r;
    MENU_OBJECT_COLOUR(&letters).g = g;
    MENU_OBJECT_COLOUR(&letters).b = b;
    MENU_OBJECT_ALPHA(&letters) = a;

    gDrawnMenuObject = &letters;
    drawMenuObjectText();
    gDrawnMenuObject = drawn;
}

bool font_draw_letters_object(MenuObject *object)
{
    f32 scale = MENU_OBJECT_SCALE(object) * LETTERS_WORLD_SCALE;
    f32 depth = (MENU_OBJECT_DEPTH(object) / LETTERS_MODEL_UNITS) + LETTERS_EYE_DISTANCE;
    f32 focal = 1.0f / tanf(LETTERS_HALF_FOV_DEGREES * (f32)M_PI / 180.0f);
    f32 half = gScreenHeight / 2.0f;
    f32 rise = (LETTERS_HORIZON - MENU_OBJECT_Y(object)) / LETTERS_MODEL_UNITS;
    f32 across = (MENU_OBJECT_X(object) - (gScreenWidth / 2.0f)) / LETTERS_MODEL_UNITS;
    f32 cap = (focal * LETTERS_CAP * scale / depth) * half;
    f32 x = (gScreenWidth / 2.0f) * (1.0f + (focal * across / (ASPECT_RATIO * depth)));
    f32 y = half * (1.0f - (focal * rise / depth));
    FontAlign align = align_of_game(MENU_OBJECT_ALIGN(object));
    Anchor before;

    if (!configModernHud || !prepare_menu())
        return false;

    before = draw2d_anchor(SIDE_FILL, RISE_MIDDLE);
    gDPPipeSync(gpDisplayList++);
    gDPSetCycleType(gpDisplayList++, G_CYC_1CYCLE);
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetTexturePersp(gpDisplayList++, G_TP_NONE);
    gDPSetPrimColor(gpDisplayList++, 0, 0, MENU_OBJECT_COLOUR(object).r, MENU_OBJECT_COLOUR(object).g,
                    MENU_OBJECT_COLOUR(object).b, MENU_OBJECT_ALPHA(object));
    font_draw_menu(x, y - (cap / 2.0f), cap * gScreenWidth / (ASPECT_RATIO * gScreenHeight), cap, 1.0f,
                   (const char *)MENU_OBJECT_TEXT(object), align);
    gDPSetTexturePersp(gpDisplayList++, G_TP_PERSP);
    draw2d_restore(before);
    return true;
}

void font_to_capitals(char *text)
{
    for (; *text != 0; text++)
        *text = (char)toupper((unsigned char)*text);
}
