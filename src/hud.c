#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/graphics.h"
#include "code0/audio.h"
#include "code0/viewport.h"
#include "code0/9410.h"
#include "code0/FDE0.h"
#include "code0/1A7C0.h"
#include "code0/24610.h"
#include "code0/41940.h"
#include "code0/95500.h"
#include "code0/A06F0.h"
#include "code0/8E670.h"
#include "code0/debug.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"
#include "code1/EB300.h"
#include "static/mapinfo.h"

#include "altfire_scope.h"
#include "automap.h"
#include "campaign.h"
#include "computer.h"
#include "computer_panel.h"
#include "coop.h"
#include "difficulty.h"
#include "draw2d.h"
#include "font.h"
#include "framing.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "image.h"
#include "input.h"
#include "inventory.h"
#include "mathutil.h"
#include "model.h"
#include "objectives.h"
#include "options.h"
#include "photo.h"
#include "player_state.h"
#include "prompts.h"
#include "replacements.h"
#include "savegame.h"
#include "subtitles.h"
#include "throw.h"
#include "weapon.h"
#include "weapon_dropdown.h"
#include "weaponmodel.h"
#include "wheel.h"
#include "hud.h"

#define NOISE_MIX 2654435761u /* Knuth's multiplicative hash */

#define TOP_CLOCK_Y            30
#define BEST_CLOCK_Y           45
#define MIDDLE_CLOCK_Y         112
#define RADAR_RADIUS           100.0f
#define RADAR_DOT_SCALE        1.5f
#define SHOT_DROP              0x300 /* eye to gun height, in z units */
#define AIM_REACH              16384.0f
#define AIM_PROJECTED_LIMIT    2.0f
#define AIM_DOT_SCALE          3.0f
#define FRAGS_SHOWN_MIN        (-99)
#define FRAGS_SHOWN_MAX        999
#define HEALTH_GREEN_MIN       31
#define FADE_PER_TICK          8
#define FADE_TICKS             32
#define AIR_PER_PIXEL          12
#define SCANLINE_GAP           (SCREEN_HEIGHT / 2)
#define SCANLINE_SPEED         4
#define SCANLINE_HEIGHT        0x10
#define SCOPE_HEADING_X        152
#define SCOPE_HEADING_Y        176
#define SCOPE_ZOOM_X           190
#define SCOPE_ZOOM_VALUE_X     200
#define SCOPE_ZOOM_Y           160
#define SCOPE_PITCH_X          220
#define SCOPE_PITCH_Y          107
#define SCOPE_TILE_LINES       128
#define SCOPE_SVG_PATH         "data/crosshairs/sniper_scope.svg"
#define SCOPE_GLYPH_LINES      16
#define SCOPE_TIMES_SVG_PATH   "data/crosshairs/sniper_scope_x.svg"
#define LEVEL_NAME_Y           140
#define LEVEL_NAME_LINE_HEIGHT 12
#define MESSAGE_LINE_HEIGHT    12
#define MESSAGE_TOP            72
#define MESSAGE_LOWERED        28

#define NUMBER_AFTER        16
#define AIR_LABEL           14
#define AIR_FADE            8
#define AIR_HEIGHT          7
#define ORIGINAL_AIR_HEIGHT 5
#define AIR_LABEL_RISE      2
#define CLASSIC_LABEL_RISE  1
#define AIR_LABEL_GAP       1
#define ARMOR_ROOM_PIXELS   60
#define ICON_SIZE           15.0f
#define CAPTION_SIZE        1.1f
#define CAPTION_DROP        3.1f
#define CAPTION_REACH       1.0f
#define MARK_EDGE           0.88f
#define MARK_ROW_HEIGHT     32.0f
#define MARK_TOP_MARGIN     20.0f
#define MARK_BOTTOM_MARGIN  56.0f
#define MARK_SIZE           5.0f
#define MARK_SIZE_ON_WAY    3.5f
#define MARK_RIM            1.2f
#define MARK_TEXT_RISE      11.0f
#define MARK_TEXT_DROP      3.0f
#define MARK_SHADOW         0.7f
#define MARK_UNITS_TO_METRE 512
#define DIAMONDS_MAX        (OBJECTIVE_SLOTS * 2)
#define METER_PARTS         32
#define METER_SWEEP         (PI * 0.8f)
#define METER_RADIUS        11.0f
#define METER_THICKNESS     1.2f
#define METER_ALPHA         0xFF
#define METER_EMPTY_ALPHA   0x50
#define DIGIT_WIDTH         11.0f
#define NUMBER_WIDTH        (3 * DIGIT_WIDTH)
#define CLASSIC_ITEM_HEIGHT 24.0f
#define CLASSIC_WEAPON      0.45f
#define CLIP_BEFORE         35
#define COMPUTER_RISE       24
#define COMPUTER_KEY        9.0f
#define ITEM_KEY            8.0f
#define STATS_Y             233.0f
#define STATS_VALUE_GAP     3.5f
#define STATS_GROUP_GAP     8.0f
#define STATS_HINT_SIZE     0.95f
#define STATS_GAME_SIZE     0.5f
#define AMMO_PER_CHARGE     10 /* the volt cannon and freezethrower show their ammo in charges */
#define NO_BEST_TIME        UINT32_MAX
#define CHARACTER_NAME_Y    200
#define NUMBER_LENGTH_MAX   8
#define TEXT_LENGTH_MAX     32
#define LINE_LENGTH_MAX     64

#define FRAME_LEFT_X         50
#define FRAME_RIGHT_X        270
#define LINK_FRAME_TOP       60
#define LINK_FRAME_BOTTOM    160
#define WHITECHAPEL_TOP      50
#define WHITECHAPEL_BOTTOM   170
#define MONITOR_FRAME_TOP    50
#define MONITOR_FRAME_BOTTOM 190
#define CAMERA_FRAME_TOP     40
#define CAMERA_FRAME_BOTTOM  200
#define LINK_TEXT_X          90
#define LINK_TEXT_Y          150
#define LINK_LINE_HEIGHT     10
#define LINK_NOISE_X         240
#define LINK_NOISE_Y         30
#define LINK_NOISE_LINES     4
#define LINK_ICON_X          20
#define LINK_ICON_Y          130
#define LINK_FLICKER_LOW     0xC0
#define LINK_FLICKER_RANGE   0x40
#define CAMERA_REC_X         230
#define CAMERA_REC_Y         185
#define CAMERA_LIGHT_X       260
#define CAMERA_LIGHTS_X      14
#define CAMERA_LIGHTS_TOP    50
#define CAMERA_LIGHT_PITCH   15
#define CAMERA_LIGHT_COUNT   8
#define CAMERA_LIGHT_SHIFT   3
#define CAMERA_BLINK_MASK    0x1F
#define CAMERA_BLINK_ON      16
#define WHITECHAPEL_ALPHA    0xC0
#define BOSS_BAR_MIDDLE_X    160
#define BOSS_BAR_Y           40
#define BOSS_BAR_HALF_WIDTH  50
#define BOSS_BAR_THINNEST    2
#define BOSS_BAR_LOW         12
#define BOSS_BAR_BACK_ALPHA  0x80
#define BOSS_BAR_ALPHA       0xC0
#define BOSS_LINE_Y          194
#define BOSS_LINE_HALF       70
#define BOSS_NAME_RISE       11
#define BOSS_LINE_BACK_ALPHA 0xA0


typedef struct {
    s16 x, y;
    Side side;
    Rise rise;
} Spot;

typedef struct {
    Spot health, armor, item, charge, ammo, ammoName, weapon, breath, frags;
    f32 itemWidth, itemHeight;
} Layout;

typedef struct {
    f32 scale, x, y;
} Icon;

typedef struct {
    f32 x, y;
    f32 labelX, halfWidth;
} MarkPlace;

typedef enum { MARK_UP, MARK_RIGHT, MARK_DOWN, MARK_LEFT, MARK_INSIDE } MarkDirection;

typedef struct {
    s16 picnum;
    s16 hpMax;
    s16 halfHeight;
} BossBar;

static const char *const sAmmoNames[WEAPON_COUNT][2] = {
    [WEAPON_BLASTER] = { "CELLS" },
    [WEAPON_PEACEKEEPER] = { ".45 SLUGS", ".45 MAGNUM" },
    [WEAPON_CLAW_12] = { "SHELLS", "AUTOLOADER" },
    [WEAPON_SAWED_OFF] = { "BUCKSHOT" },
    [WEAPON_MP_10] = { "SMG ROUNDS" },
    [WEAPON_RIFLE] = { "RIFLE ROUNDS" },
    [WEAPON_GRENADE_LAUNCHER] = { "GRENADES" },
    [WEAPON_GAS_LAUNCHER] = { "GAS GRENADES" },
    [WEAPON_PIPEBOMB] = { "PIPE BOMBS" },
    [WEAPON_DYNAMITE] = { "DYNAMITE" },
    [WEAPON_BOMB] = { "BOMBS" },
    [WEAPON_TRIPBOMB] = { "TRIPBOMBS", "MAGNAVOLT" },
    [WEAPON_FREEZETHROWER] = { "CRYO CRYSTALS" },
    [WEAPON_GATLING_GUN] = { "GATLING ROUNDS" },
    [WEAPON_GAMMA_CANNON] = { "GAMMA CRYSTALS" },
    [WEAPON_HAVOC] = { "ROCKETS", "HEATSEEKERS" },
    [WEAPON_VOLT_CANNON] = { "VOLTS" },
    [WEAPON_THUNDERSTRIKE] = { "COILS" },
    [WEAPON_SNIPER_RIFLE] = { ".50 CAL ROUNDS", "AP ROUNDS" },
};

static const Layout sClassic = {
    .health = { 20, 200, SIDE_LEFT, RISE_BOTTOM },
    .armor = { 78, 200, SIDE_LEFT, RISE_BOTTOM },
    .item = { 20, 32, SIDE_LEFT, RISE_TOP },
    .charge = { 20, 60, SIDE_LEFT, RISE_TOP },
    .ammo = { 257, 60, SIDE_RIGHT, RISE_TOP },
    .weapon = { 256, 40, SIDE_RIGHT, RISE_TOP },
    .breath = { 20, 189, SIDE_LEFT, RISE_BOTTOM },
    .frags = { 257, 200, SIDE_RIGHT, RISE_BOTTOM },
    .itemWidth = NUMBER_WIDTH,
    .itemHeight = CLASSIC_ITEM_HEIGHT,
};

static const Layout sModern = {
    .health = { 16, 206, SIDE_LEFT, RISE_BOTTOM },
    .armor = { 76, 206, SIDE_LEFT, RISE_BOTTOM },
    .item = { 76, 206, SIDE_LEFT, RISE_BOTTOM },
    .charge = { 92, 206, SIDE_LEFT, RISE_BOTTOM },
    .ammo = { 271, 206, SIDE_RIGHT, RISE_BOTTOM },
    .ammoName = { 304, 222, SIDE_RIGHT, RISE_BOTTOM },
    .breath = { 16, 224, SIDE_LEFT, RISE_BOTTOM },
    .frags = { 257, 30, SIDE_RIGHT, RISE_TOP },
    .itemWidth = ICON_SIZE,
    .itemHeight = ICON_SIZE,
};

/* the bosses, full health and bar half heights that the game's drawHud uses */
static const BossBar sBossBars[] = {
    { BOSSGIANTHOG, 5000, 5 },
    { BOSSCYBORGSCORPION, 5000, 6 },
    { BOSSBRAINSTORM, 100, 7 },
    { BOSSZERO, 10000, 8 },
};

static const struct {
    s16 map;
    const char *name;
} sBossNames[] = {
    { MAP_BOSS_HOG, "BOSS HOG" },
    { MAP_FORT_ROSWELL, "GENERAL CUSTER" },
    { MAP_CYBORG_SCORPION, "CYBORG SCORPION" },
    { MAP_THE_WHITECHAPEL_KILLINGS, "JACK THE RIPPER" },
    { MAP_BRAINSTORM, "BRAINSTORM" },
    { MAP_ZERO_HOUR, "ZERO" },
};

static const Color sRedTeamColour = { 0xFF, 0x40, 0x40 };
static const Color sBlueTeamColour = { 0x40, 0xC8, 0xFF };
static const char *const sTeamNames[] = { "BLUE TEAM", "RED TEAM" };
static const Color sWhite = { 0xFF, 0xFF, 0xFF };
static const Color sBlack = { 0, 0, 0 };
static const Color sRed = { 0xFF, 0, 0 };
static const Color sGreen = { 0, 0xFF, 0 };
static const Color sCyan = { 0, 0xFF, 0xFF };
static const Color sYellow = { 0xFF, 0xFF, 0 };
static const Color sObjectiveColour = { 0xFF, 0xD0, 0x20 };
static const Color sOrange = { 0xFF, 0x80, 0 };
static const Color sArmorColour = { 0xA0, 0xC8, 0xFF };
static const Color sScreenColour = { 0x20, 0xFF, 0x20 };
static const Color sLinkColour = { 0x20, 0xFF, 0xC0 };
static const Color sBestTimeColour = { 0, 0xFF, 0x80 };
static const Color sBossLineColour = { 0xFF, 0x30, 0 };
static const Color sBossLineBackColour = { 0x50, 0x08, 0 };
static const MenuButton sNextViewHints[] = {
    { { ACT_USE, MENUKIT_NO_ACTION }, "NEXT VIEW" },
    { { ACT_MOVE_FORWARD, MENUKIT_NO_ACTION }, "LEAVE" },
};
static const MenuButton sLastViewHint = { { ACT_USE, ACT_MOVE_FORWARD }, "LEAVE" };

static QuadCorners sDiamondShapes[MAXPLAYERS][DIAMONDS_MAX];
static QuadCorners sMeterShapes[MAXPLAYERS][METER_PARTS * 2];
static SvgCache sScopeSvg;
static SvgCache sScopeTimesSvg;

static s32 sDiamondCount;
static bool sHidden;

static const Layout *current_layout(void)
{
    return configHudModernLayout ? &sModern : &sClassic;
}

static bool stats_shown(void)
{
    return configLevelStats && player_is_in_campaign_play(gPlayerNum) && (gMapNameTimer <= 0) &&
           !computer_is_open(gPlayerNum);
}

static void set_tint(Color prim, Color env)
{
    setTint(prim.r, prim.g, prim.b, env.r, env.g, env.b);
}

static void set_tint_alpha(Color prim, Color env, u8 alpha)
{
    setTintAlpha(prim.r, prim.g, prim.b, env.r, env.g, env.b, alpha);
}

static void set_fog_tint(Color prim, Color env)
{
    setFogTint(prim.r, prim.g, prim.b, env.r, env.g, env.b);
}

static void anchor_at(const Spot *spot)
{
    draw2d_anchor(configHudExpanded ? spot->side : SIDE_CENTRE, spot->rise);
}

static bool armor_shown(void)
{
    return configArmorOnHud && (ACTOR_ARMOR(player_actor(gPlayerNum)) > 0);
}

static Spot after_armor(const Spot *spot)
{
    Spot moved = *spot;

    if (configHudModernLayout && armor_shown())
        moved.x += ARMOR_ROOM_PIXELS;
    return moved;
}

static s16 chosen_item(void)
{
    s16 item = INVENTORY_SELECTED(&gInventory[gPlayerNum]);

    return inventory_is_item_listed(item) ? item : -1;
}

/* Undo the centred HUD fit for a projected position. Glyph size stays in HUD units. */
static void unfit_position(f32 *x, f32 *y)
{
    f32 ratio = ASPECT_RATIO / ORIGINAL_ASPECT;

    if (ratio >= 1.0f)
        *x *= ratio;
    else
        *y /= ratio;
}

static void draw_numbers(s16 x, s16 y, const char *text)
{
    if (!font_draw_digits(x, y, text))
        drawNumberString(x, y, (char *)text);
}

static void number_at(const Spot *spot, s16 offset, s16 value)
{
    char buffer[NUMBER_LENGTH_MAX];

    snprintf(buffer, sizeof(buffer), "%3d", value);
    draw_numbers(spot->x + offset + gHudShakeX, spot->y + gHudShakeY, buffer);
}

static void draw_text(s16 x, s16 y, const char *string)
{
    if (!font_draw_text(x, y, string))
        drawString(x, y, (char *)string);
}

static void draw_caption(f32 right, f32 y, const char *string)
{
    if (!font_draw_hint(right + CAPTION_REACH, y + CAPTION_DROP, CAPTION_SIZE, string, FONT_RIGHT))
        font_draw_scaled_game(right - (hud_get_game_string_width(string) * FONT_LABEL_SIZE / 2), y, FONT_LABEL_SIZE,
                              (char *)string, drawString);
}

static f32 caption_width(const char *string)
{
    f32 width = font_hint_width(CAPTION_SIZE, string);

    return (width >= 0.0f) ? width : hud_get_game_string_width(string) * FONT_LABEL_SIZE;
}

/* Try the closest free row when independent approaches project onto one another. Keep the
   horizontal bearing, even when the name has to sit further in from the edge. */
static f32 mark_row(const MarkPlace *places, s32 count, f32 top, f32 bottom)
{
    const MarkPlace *here = &places[count];
    f32 best = here->y;
    f32 shift = SCREEN_HEIGHT;
    s32 row, i;

    for (row = 0; row <= count * 2; row++)
    {
        f32 y = (row == 0) ? here->y : places[(row - 1) / 2].y + ((row & 1) ? -MARK_ROW_HEIGHT : MARK_ROW_HEIGHT);

        if ((y < top) || (y > bottom) || (fabsf(y - here->y) >= shift))
            continue;
        for (i = 0; i < count; i++)
            if ((fabsf(places[i].labelX - here->labelX) < places[i].halfWidth + here->halfWidth) &&
                (fabsf(places[i].y - y) < MARK_ROW_HEIGHT - 1.0f))
                break;
        if (i == count)
        {
            if (row == 0)
                return y;
            best = y;
            shift = fabsf(y - here->y);
        }
    }
    return best;
}

static MarkDirection mark_place(const Objective *objective, MarkPlace *places, s32 count)
{
    MarkPlace *here = &places[count];
    f32 halfWidth = SCREEN_WIDTH / 2;
    f32 halfHeight = SCREEN_HEIGHT / 2;
    f32 fx, fy, furthest, top, bottom, room;
    MarkDirection direction = MARK_INSIDE;

    if (automap_is_open(gPlayerNum))
        automap_project(objective->x, objective->y, &fx, &fy);
    else if (framing_project(gViewProjection, objective->x, objective->y, objective->z, &fx, &fy) <= 0.0f)
    {
        /* Looking up or down cannot bring a destination behind the player into view. */
        fx = (fx < 0.0f) ? -1.0f : 1.0f;
        fy = 0.0f;
    }

    furthest = MAX(fabsf(fx), fabsf(fy));
    if (furthest > MARK_EDGE)
    {
        if (fabsf(fx) > fabsf(fy))
            direction = (fx < 0.0f) ? MARK_LEFT : MARK_RIGHT;
        else
            direction = (fy < 0.0f) ? MARK_DOWN : MARK_UP;
        fx *= MARK_EDGE / furthest;
        fy *= MARK_EDGE / furthest;
    }

    unfit_position(&halfWidth, &halfHeight);
    unfit_position(&fx, &fy);
    top = (SCREEN_HEIGHT / 2) - halfHeight + MARK_TOP_MARGIN;
    bottom = (SCREEN_HEIGHT / 2) + halfHeight - MARK_BOTTOM_MARGIN;
    here->x = (SCREEN_WIDTH / 2) + (fx * (SCREEN_WIDTH / 2));
    here->y = (SCREEN_HEIGHT / 2) - (fy * (SCREEN_HEIGHT / 2));
    /* Allow for different advances in the two HUD fonts. */
    here->halfWidth = hud_get_game_string_width(objective->name) * FONT_LABEL_SIZE * 0.6f + 4.0f;
    room = halfWidth - here->halfWidth;
    here->labelX = CLAMP(here->x, (SCREEN_WIDTH / 2) - room, (SCREEN_WIDTH / 2) + room);
    if ((direction == MARK_INSIDE) && ((here->y < top) || (here->y > bottom)))
        direction = (here->y < top) ? MARK_UP : MARK_DOWN;
    here->y = CLAMP(here->y, top, bottom);
    here->y = mark_row(places, count, top, bottom);
    return direction;
}

static void mark_diamond(f32 x, f32 y, f32 size, MarkDirection direction, Color colour)
{
    f32 unitX = draw2d_hud_unit_x();
    f32 unitY = draw2d_hud_unit_y();
    f32 *shape;

    if (sDiamondCount >= DIAMONDS_MAX)
        return;
    shape = sDiamondShapes[gPlayerNum][sDiamondCount++];
    x = draw2d_hud_x(x);
    y = draw2d_hud_y(y);
    shape[0] = x;
    shape[1] = y - (size * unitY);
    shape[2] = x + (size * unitX);
    shape[3] = y;
    shape[4] = x;
    shape[5] = y + (size * unitY);
    shape[6] = x - (size * unitX);
    shape[7] = y;
    if (direction != MARK_INSIDE)
    {
        /* Stretch the leading point and flatten the trailing one into an edge arrow. */
        s32 tip = direction * 2;
        s32 back = (tip + 4) % 8;

        shape[tip] += (shape[tip] - x) * 0.6f;
        shape[tip + 1] += (shape[tip + 1] - y) * 0.6f;
        shape[back] = x;
        shape[back + 1] = y;
    }
    draw2d_begin_shapes();
    draw2d_colour(colour, 0xFF);
    draw2d_quads((const QuadCorners *)shape, 1);
    gDPPipeSync(gpDisplayList++);
}

static void mark_text(f32 x, f32 y, const char *text)
{
    set_tint(sBlack, sBlack);
    font_draw_text_scaled(x + MARK_SHADOW, y + MARK_SHADOW, FONT_LABEL_SIZE, text);
    set_tint(sObjectiveColour, sBlack);
    font_draw_text_scaled(x, y, FONT_LABEL_SIZE, text);
}

/* Keep the template in the message queue so a change of device also updates a visible tip. */
static const char *message_text(s32 slot)
{
    static char expanded[sizeof(gHudMessages[0])];
    const char *message = gHudMessages[slot];

    if (strchr(message, '{') == NULL)
        return message;
    input_prompt_text(expanded, sizeof(expanded), message);
    font_to_capitals(expanded);
    return expanded;
}

/* Reserve messages, the clock and captions in the marker's centre-anchored coordinates. */
static s32 reserved_rows(MarkPlace *places, bool lowered)
{
    SubtitleBounds caption;
    s32 first = (gPlayerCount > 1) ? gPlayerNum : 0;
    s32 last = (gPlayerCount > 1) ? first + 1 : ARRAY_COUNT(gMessageTimer);
    s32 count = 0;
    f32 halfWidth = SCREEN_WIDTH / 2, halfHeight = SCREEN_HEIGHT / 2;
    f32 y = MESSAGE_TOP + MESSAGE_LINE_HEIGHT / 2;
    s32 i;

    unfit_position(&halfWidth, &halfHeight);
    y += (SCREEN_HEIGHT / 2) - halfHeight;
    for (i = first; i < last; i++, y -= MESSAGE_LINE_HEIGHT)
    {
        if (gMessageTimer[i] <= 0)
            continue;
        if (!count && lowered)
            y += MESSAGE_LOWERED;
        places[count++] = (MarkPlace){ 0, y, SCREEN_WIDTH / 2, hud_get_game_string_width(message_text(i)) * 0.6f };
    }
    if (lowered)
    {
        y = (SCREEN_HEIGHT / 2) - halfHeight + TOP_CLOCK_Y + MESSAGE_LINE_HEIGHT / 2;
        places[count++] = (MarkPlace){ 0, y, SCREEN_WIDTH / 2, BOSS_BAR_HALF_WIDTH };
    }
    if (subtitles_bounds(&caption))
        places[count++] = (MarkPlace){ 0, (caption.top + caption.bottom) * 0.5f, SCREEN_WIDTH / 2, caption.halfWidth };
    return count;
}

static void draw_marks(bool lowered)
{
    MarkPlace places[OBJECTIVE_SLOTS + ARRAY_COUNT(gMessageTimer) + 1];
    s32 count;
    char buffer[TEXT_LENGTH_MAX];
    s32 slot;

    if (!objectives_are_shown(gPlayerNum))
        return;

    count = reserved_rows(places, lowered);
    sDiamondCount = 0;
    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    for (slot = 1; slot < OBJECTIVE_SLOTS; slot++)
    {
        const Objective *objective = objectives_mark(gPlayerNum, slot);
        MarkPlace *place = &places[count];
        MarkDirection direction;
        f32 size;
        s32 metres;

        if (objective == NULL)
            continue;

        direction = mark_place(objective, places, count++);
        size = (objective->isFinalWaypoint && (direction == MARK_INSIDE)) ? MARK_SIZE : MARK_SIZE_ON_WAY;
        mark_diamond(place->x, place->y, size + MARK_RIM, direction, sBlack);
        mark_diamond(place->x, place->y, size, direction, sObjectiveColour);
        setDrawMode2D();
        mark_text(place->labelX, place->y - size - MARK_TEXT_RISE, objective->name);
        metres = (objective->away + MARK_UNITS_TO_METRE / 2) / MARK_UNITS_TO_METRE;
        if (metres > 20)
            metres = ((metres + 2) / 5) * 5;
        if (metres > 0)
        {
            snprintf(buffer, sizeof(buffer), "%dM", metres);
            mark_text(place->x, place->y + size + MARK_TEXT_DROP, buffer);
        }
    }
}

static void typed_lines(s16 x, s16 y, const char *string, s32 shown)
{
    char line[LINE_LENGTH_MAX];
    s32 i, length = 0;

    for (i = 0; (i < shown) && (string[i] != 0); i++)
    {
        if (string[i] != '\n')
        {
            if (length < (s32)sizeof(line) - 1)
                line[length++] = string[i];
            continue;
        }
        line[length] = 0;
        draw_text(x, y, line);
        length = 0;
        y += LEVEL_NAME_LINE_HEIGHT;
    }
    line[length] = 0;
    draw_text(x, y, line);
}

static void draw_throw_meter(f32 x, f32 y)
{
    QuadCorners *shapes = sMeterShapes[gPlayerNum];
    f32 strength = throw_strength(gPlayerNum);
    s32 i, corner;

    if (strength <= 0.0f)
        return;

    for (i = 0; i < (METER_PARTS * 2); i++)
    {
        f32 filled = (i < METER_PARTS) ? 1.0f : strength;

        for (corner = 0; corner < 4; corner++)
        {
            f32 along = ((i % METER_PARTS) + ((corner == 1) || (corner == 2))) * filled / METER_PARTS;
            f32 angle = (PI / 2.0f) + ((0.5f - along) * METER_SWEEP);
            f32 radius = METER_RADIUS + ((corner < 2) ? METER_THICKNESS : 0.0f);

            shapes[i][corner * 2] = x + (cosf(angle) * radius * draw2d_hud_unit_x());
            shapes[i][(corner * 2) + 1] = y + (sinf(angle) * radius * draw2d_hud_unit_y());
        }
    }

    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    draw2d_begin_shapes();
    draw2d_colour(sRed, METER_EMPTY_ALPHA);
    draw2d_quads((const QuadCorners *)shapes, METER_PARTS);
    draw2d_colour(sRed, METER_ALPHA);
    draw2d_quads((const QuadCorners *)&shapes[METER_PARTS], METER_PARTS);
    setDrawMode2D();
}

/* image_draw_rect truncates both edges, which can pull a centred reticle up and left. */
static f32 round_subpixel(f32 value)
{
    return roundf(value * RDP_SUBPIXELS) / RDP_SUBPIXELS;
}

static bool smooth_crosshair(s16 tile, f32 x, f32 y)
{
    f32 lines = (tile > 0) ? gpTileInfo[getTileId(tile)].sizey : 0.0f;
    f32 height = lines * draw2d_hud_unit_y();
    const Picture *picture = image_get_crosshair(tile, height);
    f32 halfWidth, halfHeight;

    if (picture == NULL)
        return false;

    x = round_subpixel(x);
    y = round_subpixel(y);
    halfWidth = round_subpixel(lines * draw2d_hud_unit_x() / 2);
    halfHeight = round_subpixel(height / 2);
    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    draw2d_colour(sRed, 0xFF);
    image_draw(picture, x - halfWidth, y - halfHeight, x + halfWidth, y + halfHeight);
    gDPSetCombineMode(gpDisplayList++, G_CC_GAME_TWO_COLOUR, G_CC_PASS2);
    return true;
}

/* inset is in native pixels, taken off each side */
static void fill_rect_inset(s32 xl, s32 yl, s32 xh, s32 yh, s32 inset)
{
    hudToViewport(&xl, &yl);
    hudToViewport(&xh, &yh);
    gSPTextureRectangle(gpDisplayList++, (xl + inset) * RDP_SUBPIXELS, (yl + inset) * RDP_SUBPIXELS,
                        (xh - inset) * RDP_SUBPIXELS, (yh - inset) * RDP_SUBPIXELS, G_TX_RENDERTILE, 0, 0, 1, 1);
}

static void fill_rect(s32 xl, s32 yl, s32 xh, s32 yh)
{
    fill_rect_inset(xl, yl, xh, yh, 0);
}

static void fill_fading_bar(s32 start, s32 end, s32 top, Color colour, u8 alpha)
{
    s32 step;

    for (step = 0; (step < AIR_FADE) && (start + step < end); step++)
    {
        draw2d_colour(
            (Color){ (colour.r * step) / AIR_FADE, (colour.g * step) / AIR_FADE, (colour.b * step) / AIR_FADE }, alpha);
        fill_rect(start + step, top, start + step + 1, top + AIR_HEIGHT);
    }
    draw2d_colour(colour, alpha);
    if (start + AIR_FADE < end)
        fill_rect(start + AIR_FADE, top, end, top + AIR_HEIGHT);
}

static void draw_scanline(s16 y, s16 height)
{
    draw2d_side(SIDE_FILL);
    drawScanline(y, height);
}

static void draw_rolling_scanlines(void)
{
    draw_scanline((gGameTicks * SCANLINE_SPEED) % SCREEN_HEIGHT, SCANLINE_HEIGHT);
    draw_scanline(((gGameTicks * SCANLINE_SPEED) + SCANLINE_GAP) % SCREEN_HEIGHT, SCANLINE_HEIGHT);
}

static void frame_corners(s32 yTop, s32 yBottom, u16 tile, s16 topFlags, s16 bottomFlags)
{
    draw2d_anchor(SIDE_LEFT, RISE_MIDDLE);
    drawHudTile(FRAME_LEFT_X, yBottom, tile, bottomFlags);
    draw2d_anchor(SIDE_RIGHT, RISE_MIDDLE);
    drawHudTile(FRAME_RIGHT_X, yBottom, tile, bottomFlags | HUD_TILE_FLIP_X);
    draw2d_anchor(SIDE_LEFT, RISE_MIDDLE);
    drawHudTile(FRAME_LEFT_X, yTop, tile, topFlags);
    draw2d_anchor(SIDE_RIGHT, RISE_MIDDLE);
    drawHudTile(FRAME_RIGHT_X, yTop, tile, topFlags | HUD_TILE_FLIP_X);
}

static void draw_level_name(void)
{
    const Layout *layout = current_layout();
    s32 alpha;

    if (gMapNameTimer <= 0)
        return;

    alpha = (gMapNameTimer < FADE_TICKS) ? gMapNameTimer * FADE_PER_TICK : 0xFF;
    set_tint_alpha(sScreenColour, sScreenColour, alpha);
    anchor_at(&(Spot){ layout->health.x, LEVEL_NAME_Y, SIDE_LEFT, RISE_MIDDLE });
    typed_lines(layout->health.x, LEVEL_NAME_Y, gpMapStrInfo[gMapNum], gMapNameTypedChars);
}

static bool camera_on_sprite_tagged(s32 hitagA, s32 hitagB)
{
    Player *who = &gPlayer[gPlayerNum];
    s32 hitag;

    if (!player_is_in_cutscene(who))
        return false;

    hitag = gpSprite[player_camera_sprite(who)].hitag;
    return (hitag == hitagA) || (hitag == hitagB);
}

static void draw_time_link_screen(void)
{
    char buffer[TEXT_LENGTH_MAX];
    s32 i;

    if ((gMapNum != MAP_BASE) || !camera_on_sprite_tagged(CAMERA_HITAG_TIME_LINK_A, CAMERA_HITAG_TIME_LINK_B))
        return;

    set_tint_alpha(sLinkColour, sLinkColour, LINK_FLICKER_LOW + random(LINK_FLICKER_RANGE));
    frame_corners(LINK_FRAME_TOP, LINK_FRAME_BOTTOM, TILE_MONITOR_CORNER, HUD_TILE_FLIP_Y, 0);

    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    drawString2(LINK_TEXT_X, LINK_TEXT_Y, "TEMPORAL LINK ESTABLISHED");
    drawString2(LINK_TEXT_X, LINK_TEXT_Y + LINK_LINE_HEIGHT, "TRANSMISSION SOURCE:");
    drawString2(LINK_TEXT_X, LINK_TEXT_Y + (2 * LINK_LINE_HEIGHT), "LONDON, ENGLAND 1888 AD");

    draw2d_anchor(SIDE_RIGHT, RISE_MIDDLE);
    for (i = 0; i < LINK_NOISE_LINES; i++)
    {
        snprintf(buffer, sizeof(buffer), "%08X", (u32)((gGameTicks >> 1) + i) * NOISE_MIX);
        drawString2(LINK_NOISE_X, LINK_NOISE_Y + (i * LINK_LINE_HEIGHT), buffer);
    }

    draw2d_anchor(SIDE_LEFT, RISE_MIDDLE);
    drawHudIcon(LINK_ICON_X, LINK_ICON_Y, TILE_TIME_LINK_ICON);
    draw_rolling_scanlines();
}

static void draw_whitechapel_screen(void)
{
    if ((gMapNum != MAP_THE_WHITECHAPEL_KILLINGS) ||
        !camera_on_sprite_tagged(CAMERA_HITAG_WHITECHAPEL_A, CAMERA_HITAG_WHITECHAPEL_B))
        return;

    set_tint_alpha(sScreenColour, sScreenColour, WHITECHAPEL_ALPHA);
    frame_corners(WHITECHAPEL_TOP, WHITECHAPEL_BOTTOM, TILE_SCREEN_CORNER, 0, HUD_TILE_FLIP_Y);
    draw_rolling_scanlines();
}

static void draw_cinema_bars(void)
{
    draw2d_side(SIDE_FILL);
    gDPSetRenderMode(gpDisplayList++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PASS2);
    draw2d_colour(sBlack, 0xFF);
    fill_rect(0, 0, SCREEN_WIDTH, CINEMA_BAR_TOP);
    fill_rect(0, CINEMA_BAR_BOTTOM, SCREEN_WIDTH, SCREEN_HEIGHT);
}

static void draw_security_camera(void)
{
    s16 lights, i;

    if (gpSprite[player_camera_sprite(&gPlayer[gPlayerNum])].picnum == TILE_SECURITY_CAMERA)
    {
        set_fog_tint(sWhite, sWhite);
        frame_corners(MONITOR_FRAME_TOP, MONITOR_FRAME_BOTTOM, TILE_MONITOR_CORNER, HUD_TILE_FLIP_Y, 0);
        set_tint(sCyan, sCyan);
        draw2d_anchor(SIDE_RIGHT, RISE_MIDDLE);
        drawHudIcon(CAMERA_REC_X, CAMERA_REC_Y, TILE_CAMERA_REC);
        if ((gGameTicks & CAMERA_BLINK_MASK) > CAMERA_BLINK_ON)
        {
            set_fog_tint(sRed, sRed);
            drawHudIcon(CAMERA_LIGHT_X, CAMERA_REC_Y, TILE_CAMERA_LIGHT);
        }
        return;
    }

    set_fog_tint(sGreen, sGreen);
    frame_corners(CAMERA_FRAME_TOP, CAMERA_FRAME_BOTTOM, TILE_SCREEN_CORNER, 0, HUD_TILE_FLIP_Y);

    draw2d_anchor(SIDE_LEFT, RISE_MIDDLE);
    lights = (gGameTicks >> CAMERA_LIGHT_SHIFT) & 0xFF;
    for (i = 0; i < CAMERA_LIGHT_COUNT; i++)
    {
        if ((lights >> i) & 1)
            drawHudIcon(CAMERA_LIGHTS_X, (i * CAMERA_LIGHT_PITCH) + CAMERA_LIGHTS_TOP, TILE_CAMERA_LIGHT);
    }
}

static bool camera_has_next(s16 camera)
{
    s16 i;

    for (i = gNextSpriteStat[camera]; i >= 0; i = gNextSpriteStat[i])
        if (gpSprite[i].hitag == gpSprite[camera].hitag)
            return true;
    return false;
}

static void draw_camera_hints(void)
{
    const Player *who = &gPlayer[gPlayerNum];
    s16 camera = player_camera_sprite(who);

    if (player_is_in_cutscene(who) || (gpSprite[camera].statnum != STAT_VIEWSCREEN_CAMERA))
        return;
    if (camera_has_next(camera))
        prompts_draw_hints(gPlayerNum, sNextViewHints, ARRAY_COUNT(sNextViewHints));
    else
        prompts_draw_hints(gPlayerNum, &sLastViewHint, 1);
}

/* vector redrawings of the scope's tiles, rasterised at their size in output pixels, with the box in HUD units */
static bool draw_scope_svg(SvgCache *cache, const char *path, f32 left, f32 top, f32 lines)
{
    f32 width = lines * draw2d_hud_unit_x();
    f32 height = lines * draw2d_hud_unit_y();
    const Picture *picture;

    if (!configModernHud)
        return false;
    picture = image_get_svg_colour(cache, path, (s32)((height * gfx_current_dimensions.height) / SCREEN_HEIGHT));
    if (picture == NULL)
        return false;

    left = draw2d_hud_x(left);
    top = draw2d_hud_y(top);
    draw2d_begin_shapes();
    gDPSetTexturePersp(gpDisplayList++, G_TP_NONE);
    gDPSetTextureFilter(gpDisplayList++, G_TF_BILERP);
    draw2d_colour(sWhite, 0xFF);
    image_draw_colour(picture, round_subpixel(left), round_subpixel(top), round_subpixel(left + width),
                      round_subpixel(top + height));
    gDPPipeSync(gpDisplayList++);
    setDrawMode2D();
    return true;
}

static void draw_scope(void)
{
    Player *who = &gPlayer[gPlayerNum];
    char buffer[NUMBER_LENGTH_MAX];
    s16 pitch;

    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    if (!draw_scope_svg(&sScopeSvg, SCOPE_SVG_PATH, (SCREEN_WIDTH - SCOPE_TILE_LINES) / 2.0f,
                        (SCREEN_HEIGHT - SCOPE_TILE_LINES) / 2.0f, SCOPE_TILE_LINES))
    {
        set_fog_tint(sBlack, sGreen);
        drawHudTile((SCREEN_WIDTH / 2), (SCREEN_HEIGHT / 2), TILE_SCOPE, 0);
    }
    if (!draw_scope_svg(&sScopeTimesSvg, SCOPE_TIMES_SVG_PATH, SCOPE_ZOOM_X, SCOPE_ZOOM_Y, SCOPE_GLYPH_LINES))
    {
        set_tint(sGreen, sBlack);
        drawString(SCOPE_ZOOM_X, SCOPE_ZOOM_Y, "X");
    }
    set_tint(sGreen, sBlack);
    snprintf(buffer, sizeof(buffer), "%d", PLAYER_ZOOM(who) / (s32)FULL_VIEW_ZOOM);
    draw_numbers(SCOPE_ZOOM_VALUE_X, SCOPE_ZOOM_Y, buffer);

    snprintf(buffer, sizeof(buffer), "%03d", (s16)((who->ang & ANGLE_MASK) / ANGLE_PER_DEGREE));
    drawString2(SCOPE_HEADING_X, SCOPE_HEADING_Y, buffer);
    pitch = ((PLAYER_LOOK_PITCH(who) & ANGLE_MASK) / ANGLE_PER_DEGREE);
    if (pitch > HALF_TURN_DEGREES)
        pitch -= (s16)FULL_TURN_DEGREES;

    snprintf(buffer, sizeof(buffer), "%d", klabs(pitch));
    drawString2(SCOPE_PITCH_X, SCOPE_PITCH_Y, buffer);
}

static void draw_aim_point(s16 tile)
{
    Player *who = &gPlayer[gPlayerNum];
    SpriteType *body = &gpSprite[PLAYER_SPRITE(who)];
    s16 weapon = player_weapon(gPlayerNum);
    s16 hitsprite;
    s32 hitx, hity, hitz;
    f32 yaw, pitch, fx, fy, fz, sx, sy;

    hitsprite = options_aim_target(body, gWeaponAimCone[weapon], weapon);
    if (hitsprite < 0)
        yaw = who->ang * RADIANS_PER_ANGLE;
    else
        yaw = (s16)getAngle(gpSprite[hitsprite].x - who->xpos, gpSprite[hitsprite].y - who->ypos) * RADIANS_PER_ANGLE;

    pitch = PLAYER_LOOK_PITCH(who) * RADIANS_PER_ANGLE;
    fx = cosf(yaw);
    fy = sinf(yaw);
    fz = tanf(pitch);

    framing_hitscan_past(body, who->xpos, who->ypos, who->zpos + SHOT_DROP, who->cursectnum, (s32)(fx * AIM_REACH),
                         (s32)(fy * AIM_REACH), (s32)(fz * AIM_REACH * HEIGHT_PER_LENGTH), CLIPMASK_HITSCAN, &hitx,
                         &hity, &hitz);

    if (framing_project(gViewProjection, hitx, hity, hitz, &sx, &sy) <= 0.0f)
        return;
    if ((fabsf(sx) > AIM_PROJECTED_LIMIT) || (fabsf(sy) > AIM_PROJECTED_LIMIT))
        return;

    unfit_position(&sx, &sy);
    sx = (sx * gViewportScaleX) + gViewportTransX;
    sy = (-sy * gViewportScaleY) + gViewportTransY;
    draw_throw_meter(sx, sy);
    if (smooth_crosshair(tile, sx, sy))
        return;

    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    set_fog_tint(sRed, sRed);
    drawTileScaled(sx, sy, AIM_DOT_SCALE * draw2d_hud_unit_x(), AIM_DOT_SCALE * draw2d_hud_unit_y(), getTileId(tile),
                   0);
}

static void draw_crosshair(void)
{
    Player *who = &gPlayer[gPlayerNum];
    s16 tile;
    s32 x, y, crosshair;

    if (player_is_dead(who) || !gNotPlayback)
        return;

    crosshair = options_get_crosshair(gPlayerNum);
    tile = crosshair ? gCrosshairTiles[crosshair] : gWeaponCrosshairTiles[player_weapon(gPlayerNum)];

    setDrawMode2D();

    if (player_is_watching_camera(who) && !player_is_in_cutscene(who))
    {
        draw_security_camera();
        return;
    }
    if (((tile == -1) || altfire_scope_by_hand(gPlayerNum)) && !player_is_scoped(who))
        return;
    if (who->third_person && !options_has_static_crosshair(gPlayerNum))
    {
        draw_aim_point(tile);
        return;
    }
    if (player_is_scoped(who))
    {
        draw_scope();
        return;
    }

    x = SCREEN_WIDTH / 2;
    y = SCREEN_HEIGHT / 2;
    hudToViewport(&x, &y);
    draw_throw_meter(x, y);
    if (smooth_crosshair(tile, x, y))
        return;

    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    set_fog_tint(sRed, sRed);
    drawScreenTile((SCREEN_WIDTH / 2), (SCREEN_HEIGHT / 2), tile, 0);
}

static s16 find_boss(void)
{
    s16 boss = gHeadSpriteStat[STAT_BOSS];
    s16 i;

    if (gMapNum == MAP_BRAINSTORM)
    {
        for (i = gHeadSpriteStat[STAT_PROP]; i >= 0; i = gNextSpriteStat[i])
        {
            if (gpSprite[i].picnum == BOSSBRAINSTORM)
                boss = i;
        }
    }
    return boss;
}

static bool top_is_taken(void)
{
    bool timed = (gMapNum == MAP_PROBING_THE_DEPTHS) ||
                 (((gMapNum == MAP_BASE) || (gMapNum == MAP_UNDER_SIEGE)) && (gMissionTimerStart != -1));

    return timed || (!configHudModernLayout && (find_boss() >= 0));
}

static void draw_message(s32 slot, s32 y)
{
    if (gMessageTimer[slot] <= 0)
        return;

    set_tint_alpha(gPlayerColour[gPlayerNum], sBlack, CLAMP_MAX(gMessageTimer[slot] * FADE_PER_TICK, 0xFF));
    draw_text(GAME_CENTRED_X, y, message_text(slot));
}

static void draw_messages(bool lowered)
{
    s32 top = MESSAGE_TOP + (lowered ? MESSAGE_LOWERED : 0);
    s32 i;

    draw2d_anchor(SIDE_CENTRE, RISE_TOP);
    if (gPlayerCount > 1)
    {
        draw_message(gPlayerNum, top);
        return;
    }

    for (i = 0; i < ARRAY_COUNT(gMessageTimer); i++)
        draw_message(i, top - (i * MESSAGE_LINE_HEIGHT));
}

static void draw_health(void)
{
    const Spot *spot = &current_layout()->health;
    s16 value = MAX(ACTOR_HEALTH(player_actor(gPlayerNum)), 0);

    anchor_at(spot);
    gModelTintMode = 0;
    drawHudIcon(gHudShakeX + spot->x, gHudShakeY + spot->y, TILE_HEALTH_ICON);

    set_tint((value >= HEALTH_GREEN_MIN) ? sGreen : sRed, sBlack);
    number_at(spot, NUMBER_AFTER, value);
}

static void draw_armor(void)
{
    const Spot *spot = &current_layout()->armor;

    if (!armor_shown())
        return;

    anchor_at(spot);
    set_tint(sArmorColour, sBlack);
    number_at(spot, NUMBER_AFTER, ACTOR_ARMOR(player_actor(gPlayerNum)));
}

static void draw_item_charge(void)
{
    Spot spot = after_armor(&current_layout()->charge);
    char buffer[TEXT_LENGTH_MAX];
    s32 item = chosen_item();
    s32 percent;

    if (item == -1)
        return;
    set_tint(sYellow, sBlack);
    percent = inventory_get_item_percent(gPlayerNum, item);
    if (percent < 0)
        return;

    snprintf(buffer, sizeof(buffer), configHudModernLayout ? "%3d" : "%d", (s16)percent);
    if (!configHudModernLayout)
        spot.x += (s16)((NUMBER_WIDTH - (strlen(buffer) * DIGIT_WIDTH)) / 2);
    anchor_at(&spot);
    draw_numbers((gHudShakeX + spot.x), (gHudShakeY + spot.y), buffer);
}

static void draw_ammo(void)
{
    const Layout *placed = current_layout();
    const Spot *spot = &placed->ammo;
    s16 weapon, totalAmmo, clipSize, shown;
    s16 *slot;

    weapon = player_weapon(gPlayerNum);
    if (weapon == WEAPON_PIPEBOMB_REMOTE)
        weapon = WEAPON_PIPEBOMB;
    if (weapon == WEAPON_FISTS)
        return;

    slot = gWeaponState[gPlayerNum][weapon];
    if ((slot[WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO) && (weapon != WEAPON_CLAW_12))
        totalAmmo = slot[WEAPON_STATE_SPECIAL_AMMO_COUNT];
    else
        totalAmmo = slot[WEAPON_STATE_AMMO];

    clipSize = slot[WEAPON_STATE_CLIP_SIZE];
    if (slot[WEAPON_STATE_FLAGS] & WEAPON_FLAG_PAIRED)
        clipSize *= 2;

    if ((weapon == WEAPON_PEACEKEEPER) && (slot[WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO))
        shown = slot[WEAPON_STATE_AMMO];
    else if (clipSize > 0)
        shown = MAX((totalAmmo + slot[WEAPON_STATE_CLIP_SPENT]) - clipSize, 0);
    else
        shown = totalAmmo;

    if ((weapon == WEAPON_VOLT_CANNON) || (weapon == WEAPON_FREEZETHROWER))
        shown = (shown + AMMO_PER_CHARGE - 1) / AMMO_PER_CHARGE;

    set_tint((slot[WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO) ? sRed : sGreen, sBlack);
    anchor_at(spot);
    number_at(spot, 0, shown);

    if (clipSize > 0)
    {
        set_tint(sOrange, sBlack);
        shown = clipSize - slot[WEAPON_STATE_CLIP_SPENT];
        shown = MIN(shown, totalAmmo);
        shown = (gPlayerReloading[gPlayerNum] == 0) ? shown : 0;
        number_at(spot, -CLIP_BEFORE, shown);
    }

    if (configHudModernLayout && (sAmmoNames[weapon][0] != NULL))
    {
        const char *special = (slot[WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO) ? sAmmoNames[weapon][1] : NULL;
        /* The last pixel of a heavy hit's shake would put long ammo names against the tally. */
        s16 shake = stats_shown() ? MIN(gHudShakeY, 2) : gHudShakeY;

        anchor_at(&placed->ammoName);
        set_tint((special != NULL) ? sRed : sWhite, sBlack);
        draw_caption(placed->ammoName.x + gHudShakeX, placed->ammoName.y + shake,
                     (special != NULL) ? special : sAmmoNames[weapon][0]);
    }
}

static void clock_string(char *buffer, s32 seconds)
{
    snprintf(buffer, TEXT_LENGTH_MAX, "%02d:%02d", seconds / 60, seconds % 60);
}

static f32 stats_width(const char *text)
{
    f32 width = font_hint_width(STATS_HINT_SIZE, text);

    return (width >= 0.0f) ? width : hud_get_game_string_width(text) * STATS_GAME_SIZE;
}

static void stats_text(f32 x, const char *text, Color colour)
{
    set_tint(colour, sBlack);
    if (!font_draw_hint(x, STATS_Y, STATS_HINT_SIZE, text, FONT_LEFT))
    {
        f32 y = STATS_Y - 1.75f;

        x += hud_get_game_string_width(text) * STATS_GAME_SIZE / 2;
        set_tint(sBlack, sBlack);
        font_draw_scaled_game(x + MARK_SHADOW, y + MARK_SHADOW, STATS_GAME_SIZE, (char *)text, drawString);
        set_tint(colour, sBlack);
        font_draw_scaled_game(x, y, STATS_GAME_SIZE, (char *)text, drawString);
    }
}

static f32 draw_stat(f32 x, const char *label, s32 count, s32 total)
{
    char value[TEXT_LENGTH_MAX];

    stats_text(x, label, sWhite);
    x += stats_width(label) + STATS_VALUE_GAP;
    if (total < 0)
        strcpy(value, "N/A");
    else
        snprintf(value, sizeof(value), "%d/%d", count, total);
    stats_text(x, value, sObjectiveColour);

    /* Reserve the completed count so the next label stays put as the player makes progress. */
    if (total >= 0)
        snprintf(value, sizeof(value), "%d/%d", total, total);
    return x + stats_width(value) + STATS_GROUP_GAP;
}

static void draw_campaign_stats(void)
{
    const Spot *health = &current_layout()->health;
    char time[TEXT_LENGTH_MAX];
    f32 x;

    if (!stats_shown())
        return;

    anchor_at(health);
    x = draw_stat(health->x, "KILLS", gLevelStats.enemies_killed,
                  difficulty_enemies_respawn() ? -1 : gLevelStats.enemies_total);
    x = draw_stat(x, "BABES", gLevelStats.babes_saved, gLevelStats.babes_total);
    x = draw_stat(x, "SECRETS", gLevelStats.secrets_found, gLevelStats.secrets_total);
    clock_string(time, LEVEL_STATS_TIME(&gLevelStats) / TICKS_PER_SECOND);
    stats_text(x, "TIME", sWhite);
    stats_text(x + stats_width("TIME") + STATS_VALUE_GAP, time, sObjectiveColour);
}

static void draw_countdown(s32 ticksLeft)
{
    char buffer[TEXT_LENGTH_MAX];

    clock_string(buffer, MAX(ticksLeft, 0) / TICKS_PER_SECOND);
    set_tint(sRed, sBlack);
    draw_numbers(GAME_CENTRED_X, TOP_CLOCK_Y, buffer);
}

static void draw_timers(void)
{
    char buffer[TEXT_LENGTH_MAX];
    u32 seconds;

    draw2d_anchor(SIDE_CENTRE, RISE_TOP);

    if (gMapNum == MAP_PROBING_THE_DEPTHS)
        draw_countdown(campaign_time_limit_ticks() - LEVEL_STATS_TIME(&gLevelStats));

    if ((gMapNum == MAP_BASE) && (gMissionTimerStart != -1))
    {
        s32 end = (gCourseFinishTick != -1) ? gCourseFinishTick : LEVEL_STATS_TIME(&gLevelStats);

        seconds = (end - gMissionTimerStart) / (u32)TICKS_PER_SECOND;

        clock_string(buffer, seconds);
        set_tint(sCyan, sBlack);
        draw_numbers(GAME_CENTRED_X, TOP_CLOCK_Y, buffer);
        if (gCourseBestSeconds != NO_BEST_TIME)
        {
            clock_string(buffer, gCourseBestSeconds);
            set_tint(sBestTimeColour, sBlack);
            draw_numbers(GAME_CENTRED_X, BEST_CLOCK_Y, buffer);
        }
    }

    if ((gMapNum == MAP_UNDER_SIEGE) && (gMissionTimerStart != -1))
        draw_countdown(campaign_time_limit_ticks() - (LEVEL_STATS_TIME(&gLevelStats) - gMissionTimerStart));
}

static void draw_breath(void)
{
    const Spot *spot = &current_layout()->breath;
    u8 shown = gAirMeterAlpha[gPlayerNum];
    s32 start = spot->x + AIR_LABEL;
    s32 end = start + (gPlayerAir[gPlayerNum] / AIR_PER_PIXEL);

    if (shown == 0)
        return;

    anchor_at(spot);
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PASS2);
    if (!configO2Meter)
    {
        s32 top = spot->y + ((AIR_HEIGHT - ORIGINAL_AIR_HEIGHT) / 2);

        draw2d_colour(sCyan, shown);
        fill_rect(spot->x, top, spot->x + (gPlayerAir[gPlayerNum] / AIR_PER_PIXEL), top + ORIGINAL_AIR_HEIGHT);
        return;
    }
    draw2d_colour(sBlack, shown);
    fill_rect(spot->x, spot->y, start, spot->y + AIR_HEIGHT);
    fill_fading_bar(start, end, spot->y, sCyan, shown);

    setDrawMode2D();
    set_tint_alpha(sWhite, sBlack, shown);
    draw_caption(start - AIR_LABEL_GAP, spot->y - (configModernHud ? AIR_LABEL_RISE : CLASSIC_LABEL_RISE), "O2");
}

static const char *boss_name(void)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sBossNames); i++)
    {
        if (sBossNames[i].map == gMapNum)
            return sBossNames[i].name;
    }
    return "BOSS";
}

static void draw_boss_line(s16 hp, s16 hpMax)
{
    const char *name = boss_name();
    s32 start = (SCREEN_WIDTH / 2) - BOSS_LINE_HALF;
    s32 end = start + ((hp * 2 * BOSS_LINE_HALF) / hpMax);

    if (hp > 0)
        end = MAX(end, start + 1);

    draw2d_anchor(SIDE_CENTRE, RISE_BOTTOM);
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PASS2);
    draw2d_colour(sBossLineBackColour, BOSS_LINE_BACK_ALPHA);
    fill_rect(end, BOSS_LINE_Y, start + (2 * BOSS_LINE_HALF), BOSS_LINE_Y + AIR_HEIGHT);
    fill_fading_bar(start, end, BOSS_LINE_Y, sBossLineColour, BOSS_BAR_ALPHA);

    setDrawMode2D();
    set_tint_alpha(sWhite, sBlack, 0xFF);
    draw_caption(start + caption_width(name), BOSS_LINE_Y - BOSS_NAME_RISE, name);
}

static void draw_boss_bar(s16 hp, s16 hpMax, s16 halfHeight)
{
    s16 halfWidth;

    if (configHudModernLayout)
    {
        draw_boss_line(hp, hpMax);
        return;
    }

    draw2d_anchor(SIDE_CENTRE, RISE_TOP);
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PASS2);
    draw2d_colour(sBlack, BOSS_BAR_BACK_ALPHA);
    fill_rect(BOSS_BAR_MIDDLE_X - BOSS_BAR_HALF_WIDTH, BOSS_BAR_Y - halfHeight, BOSS_BAR_MIDDLE_X + BOSS_BAR_HALF_WIDTH,
              BOSS_BAR_Y + halfHeight);

    if (hp <= 0)
        return;

    halfWidth = (hp * BOSS_BAR_HALF_WIDTH) / hpMax;
    halfWidth = CLAMP_MIN(halfWidth, BOSS_BAR_THINNEST);
    draw2d_colour((halfWidth < BOSS_BAR_LOW) ? sRed : sYellow, BOSS_BAR_ALPHA);
    fill_rect_inset(BOSS_BAR_MIDDLE_X - halfWidth, BOSS_BAR_Y - halfHeight, BOSS_BAR_MIDDLE_X + halfWidth,
                    BOSS_BAR_Y + halfHeight, 1);
}

static const BossBar *boss_bar(s16 sprite)
{
    s32 i;

    for (i = 0; (sprite >= 0) && (i < ARRAY_COUNT(sBossBars)); i++)
    {
        if (sBossBars[i].picnum == gpSprite[sprite].picnum)
            return &sBossBars[i];
    }
    return NULL;
}

static void draw_boss(void)
{
    s16 sprite = find_boss();
    const BossBar *bar = boss_bar(sprite);
    s16 hp, i;

    if (bar == NULL)
        return;

    if (bar->picnum == BOSSBRAINSTORM)
    {
        hp = 0;
        for (i = gHeadSpriteStat[STAT_PROP]; i >= 0; i = gNextSpriteStat[i])
        {
            if (gpSprite[i].picnum == TILE_BRAIN_PIECE)
                hp += BRAIN_PIECE_HEALTH;
        }
    }
    else
        hp = ACTOR_HEALTH(sprite_actor(sprite));

    draw_boss_bar(CLAMP_MIN(hp, 0), bar->hpMax, bar->halfHeight);
}

static Icon fit_icon(const ModelInfo *model, const Spot *spot, f32 width, f32 height)
{
    f32 size = MIN(width / (model->xmax - model->xmin), height / (model->zmax - model->zmin));

    return (Icon){
        .scale = size * HUD_ICON_PER_PIXEL,
        .x = spot->x + (width / 2) - ((model->xmin + model->xmax) * size / 2),
        .y = spot->y + (height / 2) + ((model->zmin + model->zmax) * size / 2),
    };
}

static bool place_icon(Icon icon)
{
    return hud_place_model(HUD_MODEL_UPRIGHT, 0.0f, 0.0f, icon.scale, hud_to_icon_x(icon.x) + gHudShakeX,
                           hud_to_icon_y(icon.y) - gHudShakeY, HUD_ICON_DEPTH);
}

static void draw_weapon_icon(void)
{
    ModelInfo *model = gWeaponIconModels[player_weapon(gPlayerNum)];
    const Spot *spot = &current_layout()->weapon;

    if ((model == NULL) || configHudModernLayout)
        return;

    anchor_at(spot);
    if (place_icon((Icon){ CLASSIC_WEAPON, spot->x, spot->y }) && !weaponmodel_draw_icon(player_weapon(gPlayerNum)))
        drawModel(model);
}

static void draw_armor_icon(void)
{
    const Spot *spot = &current_layout()->armor;
    ModelInfo *model = inventory_get_item_model(ITEM_ARMOR);

    if (!armor_shown())
        return;

    anchor_at(spot);
    if (place_icon(fit_icon(model, spot, ICON_SIZE, ICON_SIZE)))
        drawModel(model);
}

static Spot computer_spot(void)
{
    const Layout *layout = current_layout();
    Spot spot = layout->health;

    if (gAirMeterAlpha[gPlayerNum])
        spot.y = MIN(spot.y, layout->breath.y);
    spot.y -= COMPUTER_RISE;
    return spot;
}

static void draw_key_prompts(void)
{
    const Layout *layout = current_layout();
    s16 item = chosen_item();
    Spot spot = computer_spot();
    f32 shown = computer_panel_get_strength();

    if ((shown > 0.0f) && !computer_is_open(gPlayerNum))
    {
        anchor_at(&spot);
        prompts_draw_key(ACT_COMPUTER, spot.x + ICON_SIZE, spot.y + ICON_SIZE, COMPUTER_KEY, shown);
    }
    if ((item != -1) && !inventory_is_automatic(item) && !wheel_is_open(gPlayerNum))
    {
        spot = after_armor(&layout->item);
        anchor_at(&spot);
        prompts_draw_key(ACT_USE_ITEM, spot.x + layout->itemWidth, spot.y + layout->itemHeight, ITEM_KEY, 1.0f);
    }
}

static void draw_computer_panel(void)
{
    Spot rest = computer_spot();
    Icon icon = fit_icon(inventory_get_item_model(ITEM_COMPUTER), &rest, ICON_SIZE, ICON_SIZE);

    computer_panel_draw(icon.scale, icon.x, icon.y, configHudExpanded ? rest.side : SIDE_CENTRE, rest.rise);
}

static void draw_item_icon(void)
{
    const Layout *layout = current_layout();
    Spot spot = after_armor(&layout->item);
    s16 item = chosen_item();
    ModelInfo *model;

    if (item == -1)
        return;

    model = inventory_get_item_model(item);
    anchor_at(&layout->item);
    if (place_icon(fit_icon(model, &spot, layout->itemWidth, layout->itemHeight)))
        drawModel(model);
}

static void draw_frags(void)
{
    const Spot *spot = &current_layout()->frags;
    char buffer[TEXT_LENGTH_MAX];
    s16 count = FRAGS_POINTS(&gPlayerFrags[gPlayerNum]) - FRAGS_PENALTIES(&gPlayerFrags[gPlayerNum]);

    snprintf(buffer, sizeof(buffer), "%3d", CLAMP(count, FRAGS_SHOWN_MIN, FRAGS_SHOWN_MAX));
    set_tint(gPlayerColour[gPlayerNum], sBlack);
    anchor_at(spot);
    draw_numbers(spot->x, spot->y, buffer);
}

static Color player_colour(s16 player)
{
    if (gGameType != GAME_TYPE_TEAM)
        return gPlayerDefaultColour[player];
    return (gPlayerTeam[player] != 0) ? sRedTeamColour : sBlueTeamColour;
}

static void draw_radar(void)
{
    Player *who = &gPlayer[gPlayerNum];
    s32 x = who->xpos - gPlayerWarpOffsetX[gPlayerNum];
    s32 y = who->ypos - gPlayerWarpOffsetY[gPlayerNum];
    s16 other;

    if (gConfig.multiplayer.radar == CONFIG_OFF)
        return;

    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    for (other = 0; other < gPlayerCount; other++)
    {
        Color colour = player_colour(other);
        s32 heading, dotX, dotY;
        f32 angle;

        if ((other == gPlayerNum) || player_is_dead(&gPlayer[other]) ||
            (gCharacterSelect[other] != CHARACTER_SELECT_DONE))
            continue;

        heading = getAngle((gPlayer[other].xpos - gPlayerWarpOffsetX[other]) - x,
                           (gPlayer[other].ypos - gPlayerWarpOffsetY[other]) - y);
        angle = (((heading - (u16)who->ang) - ANGLE_QUARTER_TURN) & ANGLE_MASK) * RADIANS_PER_ANGLE;
        dotX = (SCREEN_WIDTH / 2) + (s32)(cosf(angle) * RADAR_RADIUS);
        dotY = (SCREEN_HEIGHT / 2) + (s32)(sinf(angle) * RADAR_RADIUS);
        hudToViewport(&dotX, &dotY);
        set_tint(colour, sBlack);
        gModelTintMode = 1;
        drawTileScaled(dotX, dotY, (RADAR_DOT_SCALE * gScreenWidth) / SCREEN_WIDTH,
                       (RADAR_DOT_SCALE * gScreenHeight) / SCREEN_HEIGHT, getTileId(TILE_RADAR_DOT), 0);
    }
}

static void draw_status(void)
{
    setDrawMode2D();
    draw_health();
    draw_campaign_stats();
    draw_armor();
    draw_item_charge();
    draw_ammo();
    draw_timers();
    draw_breath();
    draw_boss();
    if (!CAMPAIGN)
    {
        draw_frags();
        draw_radar();
    }
    hud_begin_icons();
    draw_weapon_icon();
    draw_armor_icon();
    draw_item_icon();
    draw_computer_panel();
    setDrawMode2D();
    draw_key_prompts();
    weapon_dropdown_draw();
}

static void draw_character_select(void)
{
    draw2d_side(SIDE_FILL);
    drawSpinningPlayer();
    setDrawMode2D();
    draw2d_anchor(SIDE_CENTRE, RISE_BOTTOM);
    set_tint(gPlayerColour[gPlayerNum], sBlack);
    if (gCharacterSelect[gPlayerNum] == CHARACTER_SELECT_SKIN)
        draw_text(GAME_CENTRED_X, CHARACTER_NAME_Y, gCharacterSkins[gPlayer[gPlayerNum].skin].actor);
    else
        draw_text(GAME_CENTRED_X, CHARACTER_NAME_Y, sTeamNames[gPlayerTeam[gPlayerNum] != 0]);
}

static bool draw_player_hud(void)
{
    Player *who = &gPlayer[gPlayerNum];
    bool lowered;

    setDrawMode2D();
    setPlayerViewport(gPlayerNum, 1);
    gDPPipeSync(gpDisplayList++);
    framing_store_projection(gPlayerNum);

    if (!sHidden)
        draw_level_name();
    draw_time_link_screen();
    draw_whitechapel_screen();

    if (player_is_in_cutscene(who))
    {
        draw_cinema_bars();
        return false;
    }

    if (!gNotPlayback)
        return false;

    gPlayerColour[gPlayerNum] = player_colour(gPlayerNum);
    if (gCharacterSelect[gPlayerNum] != CHARACTER_SELECT_DONE)
    {
        draw_character_select();
        return false;
    }

    if (!sHidden && (!who->third_person || player_is_watching_camera(who) || options_has_static_crosshair(gPlayerNum)))
        draw_crosshair();

    if (player_is_watching_camera(who))
    {
        draw_scanline(gGameTicks % SCREEN_HEIGHT, 1);
        if (!sHidden)
            draw_camera_hints();
        return false;
    }

    if (INVENTORY_ACTIVE(&gInventory[gPlayerNum])[ITEM_NIGHT_VISION] != 0)
        draw_scanline(SCREEN_HEIGHT - (gGameTicks % SCREEN_HEIGHT), 1);

    if (automap_is_open(gPlayerNum))
    {
        automap_draw();
        setDrawMode2D();
    }
    if (sHidden)
        return !player_is_dead(who);
    lowered = top_is_taken();
    draw_marks(lowered);
    draw_messages(lowered);
    return !player_is_dead(who);
}

void hud_frame(void)
{
    if (input_action_pressed(ACT_TOGGLE_HUD) && (gGameState == GAME_STATE_PLAY))
        sHidden = !sHidden;
}

void hud_tick(void)
{
    u32 seconds;

    if ((gMapNum != MAP_BASE) || (gMissionTimerStart == -1) || (gCourseFinishTick == -1))
        return;
    seconds = (gCourseFinishTick - gMissionTimerStart) / (u32)TICKS_PER_SECOND;
    if (gCourseBestSeconds == NO_BEST_TIME)
        gCourseBestSeconds = seconds;
    else
        gCourseBestSeconds = MIN(gCourseBestSeconds, seconds);
}

void hud_draw(void)
{
    bool status;

    if (configUnderwaterWarp && (PLAYER_VIEW_UNDERWATER(&gPlayer[gPlayerNum]) != 0) && !photo_is_plain(gPlayerNum))
        draw2d_warp();

    if (photo_is_free_camera())
    {
        if (!sHidden)
            photo_draw();
        return;
    }

    if (savegame_is_capturing())
        return;

    status = draw_player_hud();
    if (status && !sHidden)
        draw_status();
    else if (status && computer_is_open(gPlayerNum))
    {
        hud_begin_icons();
        draw_computer_panel();
        setDrawMode2D();
    }
    draw2d_side(SIDE_FILL);
    if (!sHidden)
        subtitles_draw();
    if (status)
    {
        wheel_draw();
        draw2d_side(SIDE_FILL);
    }
}

void hud_draw_time_limit(void)
{
    char buffer[TEXT_LENGTH_MAX];
    bool spareQuarter = (VIEW_COUNT == 3) && !g3pSplitFull;

    if (sHidden || savegame_is_capturing() || photo_is_free_camera() || (gMultiplayerTimeLimit <= 0))
        return;

    if (spareQuarter)
        draw2d_frame(gScreenWidth / 2, gScreenHeight / 2, gScreenWidth, gScreenHeight);
    else if (VIEW_COUNT > 1)
        draw2d_frame(gScreenWidth / 4, gScreenHeight / 4, (gScreenWidth * 3) / 4, (gScreenHeight * 3) / 4);

    clock_string(buffer, MAX((gMultiplayerTimeLimit - gMultiplayerElapsedTime) / TICKS_PER_SECOND, 0));
    set_tint(sOrange, sBlack);
    draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    draw_numbers(GAME_CENTRED_X, (VIEW_COUNT > 1) ? MIDDLE_CLOCK_Y : TOP_CLOCK_Y, buffer);
    draw2d_side(SIDE_FILL);
    draw2d_frame(0, 0, gScreenWidth, gScreenHeight);
}

void hud_draw_aim_crosshair(void)
{
    if (sHidden || savegame_is_capturing() || photo_is_free_camera())
        return;

    draw_crosshair();
    draw2d_side(SIDE_FILL);
}

bool hud_place_model(f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z)
{
    Mtx *matrix = model_next_matrix();

    if (matrix == NULL)
        return false;
    grPosition(matrix, roll, pitch, heading, scale, x, y, z);
    gSPMatrix(gpDisplayList++, OS_K0_TO_PHYSICAL(matrix), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    return true;
}

void hud_begin_icons(void)
{
    guOrtho(&gHudOrthoProjection, -HUD_ICON_HALF_WIDTH, HUD_ICON_HALF_WIDTH, -HUD_ICON_HALF_HEIGHT,
            HUD_ICON_HALF_HEIGHT, HUD_ICON_NEAR, HUD_ICON_FAR, 1.0f);
    gSPMatrix(gpDisplayList++, OS_K0_TO_PHYSICAL(&gHudOrthoProjection), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    hud_begin_models();
}

f32 hud_get_game_string_width(const char *string)
{
    f32 width = 0.0f;

    for (; *string != 0; string++)
    {
        switch (*string)
        {
        case ' ':
            width += GAME_SPACE_WIDTH;
            break;
        case 'M':
        case 'W':
            width += GAME_WIDE_WIDTH;
            break;
        case 'I':
            width += GAME_NARROW_WIDTH;
            break;
        case '!':
        case '"':
        case '\'':
        case ',':
        case '.':
        case ':':
            width += GAME_PUNCTUATION_WIDTH;
            break;
        default:
            width += GAME_GLYPH_WIDTH;
            break;
        }
    }
    return width;
}

bool hud_shows_boss_line(void)
{
    return configHudModernLayout && (boss_bar(find_boss()) != NULL);
}

void hud_begin_models(void)
{
    setModelDrawMode();
    initVertexList();
    gDPSetRenderMode(gpDisplayList++, G_RM_FOG_SHADE_A, G_RM_AA_TEX_EDGE2);
    gSPSetLights2(gpDisplayList++, gHudModelLights);
}
