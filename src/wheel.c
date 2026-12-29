#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/graphics.h"
#include "code0/9410.h"
#include "code0/1A7C0.h"
#include "code0/24610.h"
#include "code0/FDE0.h"
#include "code0/debug.h"
#include "code0/A06F0.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"

#include "configfile.h"
#include "coop.h"
#include "draw2d.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "hud.h"
#include "image.h"
#include "input.h"
#include "inventory.h"
#include "item_wheel.h"
#include "mathutil.h"
#include "mouse.h"
#include "weapon_select.h"
#include "port.h"
#include "prompts.h"
#include "weapon_wheel.h"
#include "wheel.h"

#define TIME_SCALE 0.2f

#define WHEEL_X              79.0f
#define WHEEL_Y              22.0f
#define WIDE_ASPECT          1.5f
#define WHEEL_RADIUS         73.5f
#define ENTRY_RADIUS_SHARE   0.79f
#define POINTER_RADIUS_SHARE 1.06f

#define RING_SIZE         256
#define RING_INNER        0.58f
#define RING_BEVEL        0.06f
#define RING_EDGE         0.012f
#define RING_RELIEF       0.75f
#define RING_SHADE        0.48f
#define RING_TILE         3616
#define RING_PICKED_LIGHT 2.5f
#define CENTRE_ALPHA      150
#define WHEEL_TILE_SIZE   64
#define TILE_REPEATS      3
#define LIGHT_X           -0.7071f
#define LIGHT_Y           -0.7071f

#define RED_SHIFT       11
#define GREEN_SHIFT     6
#define BLUE_SHIFT      1
#define CHANNEL_MAX     31
#define CHANNEL_TO_BYTE 8

#define POINTER_REACH    0.5f
#define POINTER_DEADZONE 0.2f
#define POINTER_SIZE     3.5f
#define DOT_SIZE         32
#define MOUSE_UNITS      0.004f
#define STICK_PICK       0.5f

#define ICON_SCALE        0.126f
#define ICON_PICKED_EXTRA 0.074f
#define CROWDED_COUNT     20.0f
#define ICON_GROWTH       1.5f
#define PAIR_OFFSET       2.2f
#define SHADOW_OFFSET     0.9f

#define DIM_ALPHA             90
#define DIM_AMBIENT           28
#define DIM_LIGHT             20
#define LIGHT_AHEAD           127
#define NAME_LINE             7.0f
#define WHEEL_NAME_LENGTH_MAX 40
#define COUNT_LINE            9.0f
#define COUNT_LENGTH_MAX      16
#define COUNT_DROP            0.5f
#define LABEL_RISE            2.8f
#define HINT_RISE             15.0f
#define HINT_ABOVE_CLOCK      20.0f

#define CHANNEL(colour, shift) ((((colour) >> (shift)) & CHANNEL_MAX) * CHANNEL_TO_BYTE)

typedef struct {
    const WheelKind *open;
    bool holdsFire, holdsItem;
    WheelEntry entries[WHEEL_ENTRIES_MAX];
    s32 count;
    s32 picked;
    f32 pointerX, pointerY;
    Picture ring;
    s32 ringCount, ringPicked;
} Wheel;

static const WheelKind *const sKinds[] = { &gWeaponWheel, &gItemWheel };

static Wheel sWheels[MAXPLAYERS];
static Picture sDot;
static Lights2 sShadowLights = gdSPDefLights2(0, 0, 0, 0, 0, 0, 0, 0, LIGHT_AHEAD, 0, 0, 0, 0, 0, LIGHT_AHEAD);
static Lights2 sDimLights = gdSPDefLights2(DIM_AMBIENT, DIM_AMBIENT, DIM_AMBIENT, DIM_LIGHT, DIM_LIGHT, DIM_LIGHT, 0, 0,
                                           LIGHT_AHEAD, 0, 0, 0, 0, 0, LIGHT_AHEAD);

static s32 sector_at(const Wheel *wheel, f32 x, f32 y)
{
    f32 turn = atan2f(x, -y) / FULL_TURN_RADIANS;

    return (s32)floorf(((turn < 0.0f) ? turn + 1.0f : turn) * wheel->count + 0.5f) % wheel->count;
}

static f32 pointer_length(const Wheel *wheel)
{
    return hypotf(wheel->pointerX, wheel->pointerY);
}

static void move_pointer(Wheel *wheel, s16 player)
{
    f32 stickX = input_player_value(player, ACT_TURN_RIGHT) - input_player_value(player, ACT_TURN_LEFT);
    f32 stickY = input_player_value(player, ACT_LOOK_DOWN) - input_player_value(player, ACT_LOOK_UP);
    f32 length;
    s32 dx = 0;
    s32 dy = 0;

    if (player == input_keyboard_player())
        mouse_get_delta(&dx, &dy);
    wheel->pointerX += dx * MOUSE_UNITS;
    wheel->pointerY += dy * MOUSE_UNITS;
    if (hypotf(stickX, stickY) > STICK_PICK)
    {
        wheel->pointerX = stickX * POINTER_REACH;
        wheel->pointerY = stickY * POINTER_REACH;
    }

    length = pointer_length(wheel);
    if (length > POINTER_REACH)
    {
        wheel->pointerX *= POINTER_REACH / length;
        wheel->pointerY *= POINTER_REACH / length;
    }
    if (wheel->count && length > POINTER_DEADZONE)
        wheel->picked = sector_at(wheel, wheel->pointerX, wheel->pointerY);
}

static void player_frame(Wheel *wheel, s16 player)
{
    bool allowed = configQuickWheels && weapon_select_ready(player);
    bool fire = input_player_pressed(player, ACT_FIRE);
    bool use = input_player_pressed(player, ACT_USE_ITEM);
    s32 i;

    if (wheel->holdsFire && !input_player_down(player, ACT_FIRE))
        wheel->holdsFire = false;
    if (wheel->holdsItem && !input_player_down(player, ACT_USE_ITEM))
        wheel->holdsItem = false;
    if (wheel->open && (!allowed || !input_player_down(player, wheel->open->action)))
        wheel->open = NULL;

    for (i = 0; allowed && !wheel->open && (i < ARRAY_COUNT(sKinds)); i++)
    {
        if (input_player_down(player, sKinds[i]->action))
        {
            wheel->open = sKinds[i];
            wheel->pointerX = 0.0f;
            wheel->pointerY = 0.0f;
            wheel->picked = -1;
        }
    }
    if (!wheel->open)
        return;

    wheel->count = wheel->open->list(player, wheel->entries);
    if (wheel->picked >= wheel->count)
        wheel->picked = -1;
    move_pointer(wheel, player);

    /* A tap can begin and end between slowed game ticks. Consume both
       bindings through release, even if the last item disappears. */
    if (wheel->open->use)
    {
        wheel->holdsFire |= fire;
        wheel->holdsItem |= use;
    }
    if (wheel->picked < 0 || wheel->entries[wheel->picked].dimmed)
        return;

    s16 id = wheel->entries[wheel->picked].id;
    if (wheel->open->use && (fire || use))
    {
        wheel->open->use(player, id);
        wheel->count = wheel->open->list(player, wheel->entries);
        wheel->picked = wheel->count ? sector_at(wheel, wheel->pointerX, wheel->pointerY) : -1;
    }
    else
        wheel->open->choose(player, id);
}

static f32 shade_relief(f32 distance, f32 towardX, f32 towardY)
{
    f32 outer = CLAMP((1.0f - distance) / RING_BEVEL, 0.0f, 1.0f);
    f32 inner = CLAMP((distance - RING_INNER) / RING_BEVEL, 0.0f, 1.0f);
    f32 facing = (towardX * LIGHT_X) + (towardY * LIGHT_Y);

    if (outer < 1.0f)
        return facing * (1.0f - outer);
    if (inner < 1.0f)
        return -facing * (1.0f - inner);
    return 0.0f;
}

static u16 texel(const u8 *tile, s32 x, s32 y)
{
    s32 at = (((y * TILE_REPEATS * WHEEL_TILE_SIZE) / RING_SIZE) % WHEEL_TILE_SIZE) * WHEEL_TILE_SIZE +
             (((x * TILE_REPEATS * WHEEL_TILE_SIZE) / RING_SIZE) % WHEEL_TILE_SIZE);

    return image_tile_colour(tile, image_tile_index(tile, at));
}

static const Picture *ring_picture(Wheel *wheel)
{
    const u8 *tile;
    u8 *pixels;
    s32 lit = wheel->picked;
    s32 x;
    s32 y;

    if ((lit >= 0) && wheel->entries[lit].dimmed)
        lit = -1;
    if ((wheel->ring.pixels != NULL) && (wheel->ringCount == wheel->count) && (wheel->ringPicked == lit))
        return &wheel->ring;

    pixels = (wheel->ring.pixels != NULL) ? (u8 *)wheel->ring.pixels
                                          : (u8 *)malloc(RING_SIZE * RING_SIZE * IMAGE_RGBA32_BYTES);
    if (pixels == NULL)
        return NULL;

    wheel->ringCount = wheel->count;
    wheel->ringPicked = lit;
    tile = loadTile(getTileId(RING_TILE));
    for (y = 0; y < RING_SIZE; y++)
    {
        for (x = 0; x < RING_SIZE; x++)
        {
            f32 fx = ((x + 0.5f) / (RING_SIZE / 2)) - 1.0f;
            f32 fy = ((y + 0.5f) / (RING_SIZE / 2)) - 1.0f;
            f32 distance = hypotf(fx, fy);
            f32 band = CLAMP((distance - RING_INNER) / RING_EDGE, 0.0f, 1.0f);
            f32 cover = CLAMP((1.0f - distance) / RING_EDGE, 0.0f, 1.0f);
            bool picked = (lit >= 0) && (band > 0.0f) && (cover > 0.0f) && (sector_at(wheel, fx, fy) == lit);
            f32 light = RING_SHADE * band * (picked ? RING_PICKED_LIGHT : 1.0f) *
                        (1.0f + (RING_RELIEF * shade_relief(distance, fx / distance, fy / distance)));
            u16 colour = texel(tile, x, y);
            u8 *pixel = &pixels[((y * RING_SIZE) + x) * IMAGE_RGBA32_BYTES];

            pixel[0] = (u8)MIN(CHANNEL(colour, RED_SHIFT) * light, 255.0f);
            pixel[1] = (u8)MIN(CHANNEL(colour, GREEN_SHIFT) * light, 255.0f);
            pixel[2] = (u8)MIN(CHANNEL(colour, BLUE_SHIFT) * light, 255.0f);
            pixel[IMAGE_RGBA32_ALPHA] = (u8)(cover * (CENTRE_ALPHA + ((255 - CENTRE_ALPHA) * band)));
        }
    }
    wheel->ring.pixels = pixels;
    wheel->ring.width = RING_SIZE;
    wheel->ring.height = RING_SIZE;
    image_forget_texture(pixels);
    return &wheel->ring;
}

static const Picture *dot_picture(void)
{
    u8 *pixels;
    s32 x;
    s32 y;

    if (sDot.pixels != NULL)
        return &sDot;

    pixels = (u8 *)malloc(DOT_SIZE * DOT_SIZE * IMAGE_IA16_BYTES);
    if (pixels == NULL)
        return NULL;

    for (y = 0; y < DOT_SIZE; y++)
    {
        for (x = 0; x < DOT_SIZE; x++)
        {
            f32 fx = (x + 0.5f) - (DOT_SIZE / 2);
            f32 fy = (y + 0.5f) - (DOT_SIZE / 2);

            u8 *pixel = &pixels[((y * DOT_SIZE) + x) * IMAGE_IA16_BYTES];

            pixel[0] = 255;
            pixel[1] = (u8)(255 * CLAMP((DOT_SIZE / 2) - hypotf(fx, fy), 0.0f, 1.0f));
        }
    }
    sDot.pixels = pixels;
    sDot.width = DOT_SIZE;
    sDot.height = DOT_SIZE;
    return &sDot;
}

static bool beside_centre(void)
{
    return (ASPECT_RATIO > WIDE_ASPECT) && (VIEW_COUNT == 1);
}

static f32 wheel_x(void)
{
    return beside_centre() ? WHEEL_X : 0.0f;
}

static f32 wheel_y(void)
{
    return beside_centre() ? WHEEL_Y : 0.0f;
}

static f32 pixels_per_line(void)
{
    return gScreenHeight / (f32)SCREEN_HEIGHT;
}

static f32 screen_x(f32 x)
{
    return (gScreenWidth / 2) + ((wheel_x() + x) * pixels_per_line());
}

static f32 screen_y(f32 y)
{
    return (gScreenHeight / 2) + ((wheel_y() + y) * pixels_per_line());
}

static void draw_labels(const WheelEntry *entry)
{
    f32 x = (SCREEN_WIDTH / 2) + wheel_x();
    f32 y = (SCREEN_HEIGHT / 2) + wheel_y();
    char text[WHEEL_NAME_LENGTH_MAX];
    char count[COUNT_LENGTH_MAX];
    char *second;
    f32 top;

    snprintf(text, sizeof(text), "%s", entry->name);
    second = strchr(text, '\n');
    if (second != NULL)
        *second++ = 0;
    top = y - ((((second != NULL) ? 2 : 1) * NAME_LINE) / 2) - LABEL_RISE;

    setDrawMode2D();
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetTexturePersp(gpDisplayList++, G_TP_NONE);
    gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
    gDPSetPrimColor(gpDisplayList++, 0, 0, 255, 255, 255, 255);
    font_draw_text_scaled(x, top, FONT_LABEL_SIZE, text);
    if (second != NULL)
        font_draw_text_scaled(x, top + NAME_LINE, FONT_LABEL_SIZE, second);
    if (entry->count != WHEEL_NO_COUNT)
    {
        f32 countY = y + (COUNT_DROP * RING_INNER * WHEEL_RADIUS) - (COUNT_LINE / 2) - LABEL_RISE;

        snprintf(count, sizeof(count), "%d", entry->count);
        if (!font_draw_digits_scaled(x, countY, 1.0f, count))
            font_draw_scaled_game(x, countY, 1.0f, count, drawNumberString);
    }
}

static void draw_entry(const WheelEntry *entry)
{
    if ((entry->drawReplaced == NULL) || !entry->drawReplaced(entry->id))
        drawModel(entry->model);
}

static void draw_shadowed(const WheelEntry *entry, f32 scale, f32 x, f32 y, f32 heading, const IconTint *tint)
{
    if (tint == NULL)
    {
        gSPSetLights2(gpDisplayList++, sShadowLights);
        if (hud_place_model(HUD_MODEL_UPRIGHT, entry->pitch, heading, scale, x + SHADOW_OFFSET, y - SHADOW_OFFSET,
                            HUD_ICON_DEPTH))
            draw_entry(entry);
    }
    if (entry->dimmed)
    {
        gSPSetLights2(gpDisplayList++, sDimLights);
    }
    else
    {
        gSPSetLights2(gpDisplayList++, gHudModelLights);
    }
    if (hud_place_model(HUD_MODEL_UPRIGHT, entry->pitch, heading, scale, x, y, HUD_ICON_DEPTH))
        draw_entry(entry);
}

static s32 measure_extent(const ModelInfo *model)
{
    return MAX(MAX(model->xmax - model->xmin, model->ymax - model->ymin), model->zmax - model->zmin);
}

static void entry_model(const Wheel *wheel, s32 index)
{
    const WheelEntry *entry = &wheel->entries[index];
    f32 growth = CLAMP(sqrtf(CROWDED_COUNT / wheel->count), 1.0f, ICON_GROWTH);
    f32 scale = ((ICON_SCALE * growth) + ((index == wheel->picked) ? ICON_PICKED_EXTRA : 0.0f)) * entry->scale;
    f32 degrees = (FULL_TURN_DEGREES * index) / wheel->count;
    f32 side = (degrees <= HALF_TURN_DEGREES) ? QUARTER_TURN_DEGREES : -QUARTER_TURN_DEGREES;
    f32 heading = entry->heading + (entry->upright ? 0.0f : side - degrees);
    f32 angle = (FULL_TURN_RADIANS * index) / wheel->count;
    f32 x = wheel_x() + (sinf(angle) * WHEEL_RADIUS * ENTRY_RADIUS_SHARE);
    f32 y = wheel_y() - (cosf(angle) * WHEEL_RADIUS * ENTRY_RADIUS_SHARE);

    wheel_draw_icon(entry, scale, x * HUD_ICON_PER_PIXEL, -y * HUD_ICON_PER_PIXEL, heading, PAIR_OFFSET, PAIR_OFFSET,
                    NULL);
}

void wheel_load_map(void)
{
    s16 player;

    for (player = 0; player < MAXPLAYERS; player++)
    {
        sWheels[player].open = NULL;
        sWheels[player].holdsItem = false;
        sWheels[player].holdsFire = false;
    }
}

void wheel_frame(void)
{
    s16 player;

    for (player = 0; player < gPlayerCount; player++)
        player_frame(&sWheels[player], player);
}

bool wheel_is_open(s16 player)
{
    return (player >= 0) && (player < MAXPLAYERS) && (sWheels[player].open != NULL);
}

bool wheel_holds_fire(s16 player)
{
    return sWheels[player].holdsFire;
}

bool wheel_holds_item(s16 player)
{
    return sWheels[player].holdsItem;
}

f32 wheel_get_time_scale(void)
{
    return ((gPlayerCount == 1) && wheel_is_open(0)) ? TIME_SCALE : 1.0f;
}

void wheel_draw(void)
{
    Wheel *wheel = &sWheels[gPlayerNum];
    f32 length;
    s32 i;

    if (!wheel_is_open(gPlayerNum) || (ring_picture(wheel) == NULL) || (dot_picture() == NULL))
        return;

    draw2d_begin_shapes();
    gDPSetTexturePersp(gpDisplayList++, G_TP_NONE);
    gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);

    draw2d_side(SIDE_FILL);
    gDPSetPrimColor(gpDisplayList++, 0, 0, 0, 0, 0, DIM_ALPHA);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gSPTextureRectangle(gpDisplayList++, 0, 0, gScreenWidth * RDP_SUBPIXELS, gScreenHeight * RDP_SUBPIXELS,
                        G_TX_RENDERTILE, 0, 0, 1, 1);

    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    gDPSetPrimColor(gpDisplayList++, 0, 0, 255, 255, 255, 255);
    image_draw_colour(&wheel->ring, screen_x(-WHEEL_RADIUS), screen_y(-WHEEL_RADIUS), screen_x(WHEEL_RADIUS),
                      screen_y(WHEEL_RADIUS));
    length = pointer_length(wheel);
    if (wheel->count && length > POINTER_DEADZONE)
    {
        f32 half = (POINTER_SIZE / 2) * pixels_per_line();
        f32 x = screen_x((wheel->pointerX / length) * POINTER_RADIUS_SHARE * WHEEL_RADIUS);
        f32 y = screen_y((wheel->pointerY / length) * POINTER_RADIUS_SHARE * WHEEL_RADIUS);

        gDPSetPrimColor(gpDisplayList++, 0, 0, 255, 255, 255, 255);
        image_draw(&sDot, x - half, y - half, x + half, y + half);
    }
    gDPPipeSync(gpDisplayList++);

    hud_begin_icons();
    for (i = 0; i < wheel->count; i++)
        entry_model(wheel, i);
    if (!wheel->count)
    {
        static const WheelEntry empty = { .name = "EMPTY", .count = WHEEL_NO_COUNT };
        draw_labels(&empty);
        return;
    }
    if (wheel->picked >= 0)
        draw_labels(&wheel->entries[wheel->picked]);
    if (wheel->open == &gItemWheel)
    {
        bool automatic = (wheel->picked >= 0) && inventory_is_automatic(wheel->entries[wheel->picked].id);
        f32 y = beside_centre() ? (SCREEN_HEIGHT / 2) + wheel_y() - WHEEL_RADIUS - HINT_RISE : HINT_ABOVE_CLOCK;

        setDrawMode2D();
        prompts_draw_item_hint((SCREEN_WIDTH / 2) + wheel_x(), y, 2 * WHEEL_RADIUS, automatic);
    }
}

void wheel_draw_icon(const WheelEntry *entry, f32 scale, f32 x, f32 y, f32 heading, f32 pairX, f32 pairY,
                     const IconTint *tint)
{
    if (tint != NULL)
    {
        gDPSetTintColor(gpDisplayList++, tint->colour.r, tint->colour.g, tint->colour.b, tint->alpha);
        gSPTint(gpDisplayList++, true);
    }
    if (entry->lengthwise)
    {
        x -= sinf(heading * RADIANS_PER_DEGREE) * scale * measure_extent(entry->model) / 2;
        y += cosf(heading * RADIANS_PER_DEGREE) * scale * measure_extent(entry->model) / 2;
    }
    if (entry->pair)
    {
        draw_shadowed(entry, scale, x + pairX, y + pairY, heading, tint);
        x -= pairX;
        y -= pairY;
    }
    draw_shadowed(entry, scale, x, y, heading, tint);
    if (tint != NULL)
        gSPTint(gpDisplayList++, false);
}
