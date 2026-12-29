#include <stdio.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/graphics.h"
#include "code0/1A7C0.h"
#include "code0/24610.h"
#include "code0/41940.h"
#include "code0/7A430.h"
#include "code0/9410.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"

#include "configfile.h"
#include "draw2d.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "hud.h"
#include "image.h"
#include "input.h"
#include "mathutil.h"
#include "port.h"
#include "prompts.h"
#include "weapon.h"
#include "weapon_select.h"
#include "weapon_wheel.h"
#include "weaponmodel.h"
#include "wheel.h"
#include "weapon_dropdown.h"

#define SHOWN_TICKS    ((3 * TICKS_PER_SECOND) / 2)
#define FADE_IN_TICKS  4
#define FADE_OUT_TICKS 9

#define TOP            4.0f
#define OPEN_WIDTH     64.0f
#define NAME_PAD       2.5f
#define NAME_SIZE      1.0f
#define GAME_NAME_DROP 7.5f
#define KEY_SIZE       6.0f
#define ICON_INSET     1.5f
#define BAR_WIDTH      12.0f
#define BAR_HEIGHT     1.5f
#define BAR_ROOM       (BAR_HEIGHT + 1.0f)
#define OUTLINE        1.0f
#define LEFT_EDGE      8.0f
#define STACK_RIGHT    304.0f
#define STACK_BOTTOM   202.0f
#define SCREEN_BOTTOM  232.0f
#define GROUPS         (WEAPON_SELECT_GROUPS + 1)
#define FISTS_GROUP    0
#define WHEEL_GROUP_1  1
#define NO_WEAPON      -1
#define SHORTEST_MODEL 64.0f
#define DYNAMITE_FUSE  0.23f
#define FIST_RISE      0.5f
#define PAIR_GAP       1.0f
#define DIM_NAME       0.55f
#define BADGE_SIZE     7.0f

#define BOX_ALPHA     0x90
#define EMPTY_ALPHA   0x40
#define PICKED_ALPHA  0xC0
#define ICON_ALPHA    0xF0
#define DIMMED_ALPHA  0x60
#define AMMO_ALPHA    0xE0
#define SPENT_ALPHA   0x50
#define OUTLINE_SIDES 4
#define BAR_PARTS     2
#define SHAPES_MAX ((GROUPS * (WEAPON_SELECT_GROUP_SIZE + 1)) + OUTLINE_SIDES + (WEAPON_SELECT_GROUP_SIZE * BAR_PARTS))

typedef struct {
    f32 left, top, right, bottom;
} Box;

/* a group's heading square, the gap between parts, a closed group's box and an open group's tile */
typedef struct {
    f32 square, gap, box, tile;
} Sizes;

static const Sizes sAcross = { 10.0f, 2.0f, 7.0f, 18.0f };
static const Sizes sStacked = { 8.0f, 1.0f, 6.0f, 15.0f };

static const Color sBoxColour = { 0x20, 0x90, 0x40 };
static const Color sIconColour = { 0xB0, 0xFF, 0xB8 };
static const Color sPickedColour = { 0x60, 0xF0, 0x70 };
static const Color sAmmoColour = { 0xD8, 0xFF, 0x40 };
static const Color sSpentColour = { 0xC0, 0x20, 0x20 };
static const Color sSpentIconColour = { 0xFF, 0x70, 0x70 };

static QuadCorners sShapes[MAXPLAYERS][SHAPES_MAX];

static bool sOpen[MAXPLAYERS];
static s32 sShownAt[MAXPLAYERS];
static s16 sPicked[MAXPLAYERS];
static s32 sPressed[MAXPLAYERS];
static s32 sShapeCount;
static f32 sFade;

static f32 fade_of(s16 player)
{
    s32 since = gGameTicks - sShownAt[player];

    if ((since < 0) || wheel_is_open(player))
        sOpen[player] = false;
    if (!configWeaponDropdown || !sOpen[player] || (since >= SHOWN_TICKS))
        return 0.0f;
    return MIN(MIN((f32)(since + 1) / FADE_IN_TICKS, (f32)(SHOWN_TICKS - since) / FADE_OUT_TICKS), 1.0f);
}

static u8 fade_alpha(u8 alpha)
{
    return (u8)(alpha * sFade);
}

static bool is_spent(s16 weapon)
{
    return !canUseWeapon(gPlayerNum, weapon);
}

static s16 group_weapon(s32 group, s32 index)
{
    const u8 *weapons;
    s32 i;
    s16 weapon;

    if (group == FISTS_GROUP)
        return (index == 0) ? WEAPON_FISTS : NO_WEAPON;
    weapons = weapon_select_get_group(group - WHEEL_GROUP_1);
    for (i = 0; i < WEAPON_SELECT_GROUP_SIZE; i++)
    {
        weapon = weapons[i];
        if (weapon == 0)
            break;
        if ((gWeaponState[gPlayerNum][weapon][WEAPON_STATE_FLAGS] & WEAPON_FLAG_OWNED) && (index-- == 0))
            return weapon;
    }
    return NO_WEAPON;
}

static bool group_is_empty(s32 group)
{
    return group_weapon(group, 0) == NO_WEAPON;
}

static bool group_is_spent(s32 group)
{
    s32 i;
    s16 weapon;

    for (i = 0; (weapon = group_weapon(group, i)) != NO_WEAPON; i++)
        if (!is_spent(weapon))
            return false;
    return i > 0;
}

static s32 group_action(s32 group)
{
    return (group == FISTS_GROUP) ? ACT_WEAPON_FISTS : (ACT_WEAPON_GROUP_1 + group - WHEEL_GROUP_1);
}

static const char *group_name(s32 group)
{
    return (group == FISTS_GROUP) ? weapon_select_get_name(WEAPON_FISTS)
                                  : weapon_select_get_group_name(group - WHEEL_GROUP_1);
}

static s32 open_group(void)
{
    s32 group, i;
    s16 weapon;

    if (sPressed[gPlayerNum] != WEAPON_DROPDOWN_NO_GROUP)
        return sPressed[gPlayerNum] + WHEEL_GROUP_1;
    for (group = 0; group < GROUPS; group++)
        for (i = 0; (weapon = group_weapon(group, i)) != NO_WEAPON; i++)
            if (weapon == sPicked[gPlayerNum])
                return group;
    return FISTS_GROUP;
}

/* the classic layout has its item and boss bar in the top left, so the dropdown goes bottom right there */
static bool is_stacked(void)
{
    return !configHudModernLayout || (configWeaponDropdown == WEAPON_DROPDOWN_BOTTOM_RIGHT);
}

static const Sizes *get_sizes(void)
{
    return is_stacked() ? &sStacked : &sAcross;
}

static s32 group_count(s32 group)
{
    s32 count = 0;

    while (group_weapon(group, count) != NO_WEAPON)
        count++;
    return count;
}

static f32 group_left(s32 group, s32 open)
{
    const Sizes *size = get_sizes();
    f32 left = LEFT_EDGE + (group * (size->square + size->gap));

    return (group > open) ? left + (OPEN_WIDTH - size->square) : left;
}

/* Leave room below the stack for the modern HUD's ammo line. */
static f32 group_top(s32 group, s32 open)
{
    const Sizes *size = get_sizes();
    f32 tiles = group_count(open) * (size->tile + size->gap);
    f32 bottom = configHudModernLayout ? STACK_BOTTOM : SCREEN_BOTTOM;
    f32 top = bottom + size->gap - (GROUPS * (size->square + size->gap)) - tiles;

    top += group * (size->square + size->gap);
    return (group > open) ? top + tiles : top;
}

static Box header_box(s32 group, s32 open)
{
    const Sizes *size = get_sizes();
    f32 left, top;

    if (is_stacked())
    {
        top = group_top(group, open);
        return (Box){ STACK_RIGHT - size->square, top, STACK_RIGHT, top + size->square };
    }
    left = group_left(group, open);
    return (Box){ left, TOP, left + size->square, TOP + size->square };
}

static Box weapon_box(s32 group, s32 index, s32 open)
{
    const Sizes *size = get_sizes();
    Box header = header_box(group, open);
    f32 at;

    if (group == open)
    {
        at = header.bottom + size->gap + (index * (size->tile + size->gap));
        if (is_stacked())
            return (Box){ STACK_RIGHT - OPEN_WIDTH, at, STACK_RIGHT, at + size->tile };
        return (Box){ header.left, at, header.left + OPEN_WIDTH, at + size->tile };
    }
    if (is_stacked())
    {
        at = header.left - size->gap - (index * (size->box + size->gap));
        return (Box){ at - size->box, header.top, at, header.bottom };
    }
    at = header.bottom + size->gap + (index * (size->box + size->gap));
    return (Box){ header.left, at, header.right, at + size->box };
}

static void fill(Box box, Color colour, u8 alpha)
{
    f32 *shape;

    if (sShapeCount >= SHAPES_MAX)
        return;
    shape = sShapes[gPlayerNum][sShapeCount++];
    shape[0] = shape[6] = draw2d_hud_x(box.left);
    shape[2] = shape[4] = draw2d_hud_x(box.right);
    shape[1] = shape[3] = draw2d_hud_y(box.top);
    shape[5] = shape[7] = draw2d_hud_y(box.bottom);
    gDPSetPrimColor(gpDisplayList++, 0, 0, colour.r, colour.g, colour.b, fade_alpha(alpha));
    draw2d_quads((const QuadCorners *)shape, 1);
}

static void outline(Box box)
{
    fill((Box){ box.left, box.top, box.right, box.top + OUTLINE }, sPickedColour, 0xFF);
    fill((Box){ box.left, box.bottom - OUTLINE, box.right, box.bottom }, sPickedColour, 0xFF);
    fill((Box){ box.left, box.top + OUTLINE, box.left + OUTLINE, box.bottom - OUTLINE }, sPickedColour, 0xFF);
    fill((Box){ box.right - OUTLINE, box.top + OUTLINE, box.right, box.bottom - OUTLINE }, sPickedColour, 0xFF);
}

static void ammo_bar(s16 weapon, Box box)
{
    s32 most = gWeaponAmmo[weapon][AMMO_MAX];
    s32 left = gWeaponState[gPlayerNum][weapon][WEAPON_STATE_AMMO];
    f32 x = box.left + ICON_INSET;
    f32 y = box.top + ICON_INSET;
    f32 full;

    if ((weapon == WEAPON_FISTS) || (most <= 0))
        return;

    full = (left > 0) ? CLAMP(BAR_WIDTH * left / most, OUTLINE, BAR_WIDTH) : 0.0f;
    if (full > 0.0f)
        fill((Box){ x, y, x + full, y + BAR_HEIGHT }, sAmmoColour, AMMO_ALPHA);
    if (full < BAR_WIDTH)
        fill((Box){ x + full, y, x + BAR_WIDTH, y + BAR_HEIGHT }, sIconColour, SPENT_ALPHA);
}

static void draw_boxes(s32 open)
{
    s32 group, i;
    s16 weapon;

    draw2d_begin_shapes();
    for (group = 0; group < GROUPS; group++)
    {
        bool spent = group_is_spent(group);
        bool dim = spent || group_is_empty(group);

        fill(header_box(group, open), spent ? sSpentColour : sBoxColour,
             dim               ? EMPTY_ALPHA
             : (group == open) ? PICKED_ALPHA
                               : BOX_ALPHA);
        for (i = 0; (weapon = group_weapon(group, i)) != NO_WEAPON; i++)
        {
            Box box = weapon_box(group, i, open);
            bool picked = weapon == sPicked[gPlayerNum];
            bool weaponSpent = is_spent(weapon);

            fill(box, weaponSpent ? sSpentColour : sBoxColour,
                 picked        ? PICKED_ALPHA
                 : weaponSpent ? EMPTY_ALPHA
                               : BOX_ALPHA);
            if (picked)
                outline(box);
            if (group == open)
                ammo_bar(weapon, box);
        }
    }
    gDPPipeSync(gpDisplayList++);
}

static f32 name_width(s32 group)
{
    if (font_prepare_hint())
        return font_hint_width(NAME_SIZE, group_name(group));
    return hud_get_game_string_width(group_name(group)) * FONT_LABEL_SIZE;
}

/* Fit the widest name so the text stays the same size as you switch groups. */
static void draw_name(s32 open)
{
    Box header = header_box(open, open);
    const char *name = group_name(open);
    f32 room = OPEN_WIDTH - get_sizes()->square - NAME_PAD;
    Color colour;
    f32 dim;
    f32 width;
    f32 middle = (header.top + header.bottom) / 2;
    f32 shrink = 1.0f;
    f32 hint, game;
    bool spent = group_is_spent(open);
    s32 group;

    for (group = 0; group < GROUPS; group++)
        shrink = MIN(shrink, room / name_width(group));
    hint = NAME_SIZE * shrink;
    game = FONT_LABEL_SIZE * shrink;

    setDrawMode2D();
    colour = spent ? sSpentIconColour : sPickedColour;
    dim = (spent || group_is_empty(open)) ? DIM_NAME : 1.0f;
    setTintAlpha(colour.r * dim, colour.g * dim, colour.b * dim, 0, 0, 0, fade_alpha(0xFF));
    if (font_prepare_hint())
    {
        if (is_stacked())
            font_draw_hint(header.left - NAME_PAD, middle - (FONT_HINT_CAP * hint / 2), hint, name, FONT_RIGHT);
        else
            font_draw_hint(header.right + NAME_PAD, middle - (FONT_HINT_CAP * hint / 2), hint, name, FONT_LEFT);
        return;
    }
    width = hud_get_game_string_width(name) * game;
    font_draw_scaled_game(is_stacked() ? (header.left - NAME_PAD - (width / 2))
                                       : (header.right + NAME_PAD + (width / 2)),
                          middle - (GAME_NAME_DROP * game), game, (char *)name, drawString);
}

static void draw_keys(s32 open)
{
    s32 group;

    for (group = 0; group < GROUPS; group++)
    {
        Box box = header_box(group, open);
        bool spent = group_is_spent(group);
        bool dim = spent || group_is_empty(group);

        prompts_draw_key_tinted(group_action(group), (box.left + box.right) / 2, (box.top + box.bottom) / 2, KEY_SIZE,
                                spent ? sSpentIconColour : sIconColour,
                                fade_alpha(dim ? DIMMED_ALPHA : ICON_ALPHA));
    }
}

static f32 fit_icon(const WheelEntry *entry, Box box)
{
    IconTint tint = { entry->dimmed ? sSpentIconColour : sIconColour,
                      fade_alpha(entry->dimmed ? DIMMED_ALPHA : ICON_ALPHA) };
    const ModelInfo *model = entry->model;
    f32 left = box.left + ICON_INSET;
    f32 top = box.top + ICON_INSET + ((entry->id == WEAPON_FISTS) ? 0.0f : BAR_ROOM);
    f32 width = box.right - ICON_INSET - left;
    f32 height = box.bottom - ICON_INSET - top;
    f32 each = entry->pair ? ((width - PAIR_GAP) / 2) : width;
    f32 pairX = entry->pair ? ((each + PAIR_GAP) / 2) : 0.0f;
    f32 turn[4][4];
    f32 from[3] = { model->xmin, model->ymin, model->zmin };
    f32 to[3] = { model->xmax, model->ymax, model->zmax };
    f32 low[2], high[2];
    f32 scale;
    s32 corner, axis;

    weaponmodel_get_icon_bounds(entry->id, from, to);

    grPositionF(turn, HUD_MODEL_UPRIGHT, entry->pitch, entry->heading, 1.0f, 0.0f, 0.0f, 0.0f);
    for (corner = 0; corner < 8; corner++)
    {
        f32 x = (corner & 1) ? to[0] : from[0];
        f32 y = (corner & 2) ? to[1] : from[1];
        f32 z = (corner & 4) ? to[2] : from[2];

        for (axis = 0; axis < 2; axis++)
        {
            f32 at = (x * turn[0][axis]) + (y * turn[1][axis]) + (z * turn[2][axis]);

            low[axis] = (corner == 0) ? at : MIN(low[axis], at);
            high[axis] = (corner == 0) ? at : MAX(high[axis], at);
        }
    }

    if (entry->id == WEAPON_DYNAMITE)
        low[0] -= DYNAMITE_FUSE * (high[0] - low[0]);
    scale = HUD_ICON_PER_PIXEL *
            MIN(each / MAX(high[0] - low[0], SHORTEST_MODEL * each / width), height / (high[1] - low[1]));
    wheel_draw_icon(entry, scale, hud_to_icon_x(left + (width / 2)) - (scale * (low[0] + high[0]) / 2),
                    hud_to_icon_y(top + (height / 2) - ((entry->id == WEAPON_FISTS) ? FIST_RISE : 0.0f)) -
                        (scale * (low[1] + high[1]) / 2),
                    entry->heading, pairX * HUD_ICON_PER_PIXEL, 0.0f, &tint);
    return left + (width / 2) + pairX + (scale * (high[0] - low[0]) / (2 * HUD_ICON_PER_PIXEL));
}

/* The Gas Launcher shares the Grenade Launcher's shape. The nuclear crosshair distinguishes them. */
static void draw_gas_badge(Box box, f32 iconRight)
{
    bool spent = is_spent(WEAPON_GAS_LAUNCHER);
    f32 size = MIN(BADGE_SIZE, box.bottom - box.top - (2 * ICON_INSET));
    f32 middle = (box.top + box.bottom) / 2;
    f32 left = ((iconRight + box.right - ICON_INSET) / 2) - (size / 2);
    Color colour = spent ? sSpentIconColour : sIconColour;
    const Picture *picture;

    picture = image_get_crosshair(TILE_CROSSHAIR_TRIANGLES, size * draw2d_hud_unit_y());
    if (picture == NULL)
        picture = image_get_tile(TILE_CROSSHAIR_TRIANGLES);
    if (picture == NULL)
        return;

    draw2d_begin_shapes();
    gDPSetTexturePersp(gpDisplayList++, G_TP_NONE);
    gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
    gDPSetPrimColor(gpDisplayList++, 0, 0, colour.r, colour.g, colour.b, fade_alpha(spent ? DIMMED_ALPHA : ICON_ALPHA));
    image_draw(picture, draw2d_hud_x(left), draw2d_hud_y(middle - (size / 2)), draw2d_hud_x(left + size),
               draw2d_hud_y(middle + (size / 2)));
    gDPPipeSync(gpDisplayList++);
}

static void draw_icons(s32 open)
{
    WheelEntry entry;
    s32 i, gas = -1;
    f32 gasRight = 0.0f;
    s16 weapon;

    hud_begin_icons();
    for (i = 0; (weapon = group_weapon(open, i)) != NO_WEAPON; i++)
    {
        Box box = weapon_box(open, i, open);
        f32 right = box.left;

        weapon_wheel_fill_entry(gPlayerNum, weapon, &entry);
        entry.lengthwise = false;
        if (entry.model != NULL)
            right = fit_icon(&entry, box);
        if (weapon == WEAPON_GAS_LAUNCHER)
        {
            gas = i;
            gasRight = right;
        }
    }
    if (gas >= 0)
        draw_gas_badge(weapon_box(open, gas, open), gasRight);
}

void weapon_dropdown_show(s16 player, s16 weapon, s32 group)
{
    s32 since = (s32)(fade_of(player) * FADE_IN_TICKS);

    sOpen[player] = true;
    sShownAt[player] = gGameTicks - MAX(since - 1, 0);
    sPicked[player] = weapon;
    sPressed[player] = group;
}

void weapon_dropdown_close(void)
{
    memset(sOpen, 0, sizeof(sOpen));
}

void weapon_dropdown_draw(void)
{
    s32 open;

    sFade = fade_of(gPlayerNum);
    if (sFade <= 0.0f)
        return;

    open = open_group();
    sShapeCount = 0;
    if (is_stacked())
        draw2d_anchor(configHudExpanded ? SIDE_RIGHT : SIDE_CENTRE, RISE_BOTTOM);
    else
        draw2d_anchor(configHudExpanded ? SIDE_LEFT : SIDE_CENTRE, RISE_TOP);
    draw_boxes(open);
    draw_name(open);
    draw_icons(open);
    draw_keys(open);
}
