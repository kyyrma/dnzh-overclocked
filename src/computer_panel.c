#include <math.h>

#include "common.h"
#include "code0/main.h"
#include "code0/graphics.h"
#include "code0/viewport.h"
#include "code0/9410.h"
#include "code0/1A7C0.h"
#include "code0/24610.h"
#include "code0/A06F0.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"
#include "static/mapinfo.h"

#include "computer.h"
#include "coop.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "hud.h"
#include "inventory.h"
#include "mathutil.h"
#include "smooth.h"
#include "tickclock.h"
#include "computer_panel.h"

#define OPEN_SCALE         2.025f
#define TERMINAL_TEXT_SIZE 0.9f
#define TERMINAL_TEXT_DROP 11.0f
#define PANEL_FOV_DEGREES  40.0f
#define PANEL_LAG_TICKS    3.0f
#define PANEL_DEPTH_RANGE  4.0f
#define MAX_LAG_DEGREES    7.0f
#define PANEL_LAG_SHARE    0.3f

static Mtx sProjections[MAXPLAYERS];
static Matrix4f sPlanes[MAXPLAYERS];
static Lights2 sLights[MAXPLAYERS];

static f32 sYaw[MAXPLAYERS];
static f32 sPitch[MAXPLAYERS];
static f32 sLastDrawTick[MAXPLAYERS];
static bool sDrawingTerminal;

static f32 lag_degrees(f32 now, f32 *trailing, f32 decayFactor)
{
    f32 maxDelta = MAX_LAG_DEGREES / PANEL_LAG_SHARE * ANGLE_PER_DEGREE;
    f32 behind = CLAMP(angle_delta_f(*trailing, now) * decayFactor, -maxDelta, maxDelta);

    *trailing = now - behind;
    return behind * PANEL_LAG_SHARE / ANGLE_PER_DEGREE;
}

static void panel_lag(f32 *swing, f32 *tilt)
{
    const PlayerView *view = &gPlayerCamera[gPlayerNum];
    s16 player = gPlayerNum;
    f32 drawTick = gGameTicks + tickclock_get_blend();
    f32 viewYaw, viewPitch, decayFactor;

    smooth_view_fine(&viewYaw, &viewPitch);
    decayFactor = expf(-CLAMP_MIN(drawTick - sLastDrawTick[player], 0.0f) / PANEL_LAG_TICKS);
    sLastDrawTick[player] = drawTick;
    *swing = -lag_degrees(VIEW_ANG(view) + VIEW_ANG_OFFSET(view) + viewYaw, &sYaw[player], decayFactor);
    *tilt = -lag_degrees(VIEW_PITCH(view) + viewPitch, &sPitch[player], decayFactor);
}

static bool place_open(f32 swing, f32 tilt, Matrix4f plane)
{
    Mtx *projection = &sProjections[gPlayerNum];
    Matrix4f seen, step;
    f32 halfWidth = HUD_ICON_PER_PIXEL * (SCREEN_WIDTH / 2);
    f32 halfHeight = HUD_ICON_PER_PIXEL * (SCREEN_HEIGHT / 2);
    f32 away = halfHeight / tanf(PANEL_FOV_DEGREES * (f32)(PI / 360.0));
    f32 x = hud_to_icon_x(SCREEN_WIDTH / 2) + gHudShakeX;
    f32 y = hud_to_icon_y(SCREEN_HEIGHT / 2) - gHudShakeY;
    f32 middleX = gScreenWidth / 2.0f;
    f32 middleY = gScreenHeight / 2.0f;
    u16 norm;

    grPerspectiveF(seen, &norm, PANEL_FOV_DEGREES, halfWidth / halfHeight, away / PANEL_DEPTH_RANGE,
                   away * PANEL_DEPTH_RANGE, 1.0f);
    grMtxF2L(seen, projection);
    gSPMatrix(gpDisplayList++, OS_K0_TO_PHYSICAL(projection), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    if (!hud_place_model(HUD_MODEL_UPRIGHT + tilt, swing, 0.0f, OPEN_SCALE, x, y, -away))
        return false;

    /* maps the HUD's -1 to 1 screen onto the lid, so terminal text drawn through draw2d_plane follows its tilt */
    grMtxIdentF(plane);
    plane[0][0] = halfWidth * middleX / gViewportScaleX;
    plane[1][1] = halfHeight * middleY / gViewportScaleY;
    plane[3][0] = (halfWidth * (middleX - gViewportTransX) / gViewportScaleX) - x;
    plane[3][1] = (halfHeight * (gViewportTransY - middleY) / gViewportScaleY) - y;
    grPositionF(step, tilt, swing, 0.0f, 1.0f, x, y, -away);
    grMtxCatF(plane, step, plane);
    grMtxCatF(plane, seen, plane);
    grMtxIdentF(step);
    step[0][0] = gViewportScaleX / middleX;
    step[1][1] = gViewportScaleY / middleY;
    step[3][0] = (gViewportTransX - middleX) / middleX;
    step[3][1] = (middleY - gViewportTransY) / middleY;
    grMtxCatF(plane, step, plane);
    return true;
}

static void lights_at(f32 strength)
{
    Lights2 *lights = &sLights[gPlayerNum];
    s32 light, channel;

    *lights = gHudModelLights;
    for (channel = 0; channel < ARRAY_COUNT(lights->a.l.col); channel++)
    {
        lights->a.l.col[channel] = (u8)(gHudModelLights.a.l.col[channel] * strength);
        lights->a.l.colc[channel] = lights->a.l.col[channel];
        for (light = 0; light < ARRAY_COUNT(lights->l); light++)
        {
            lights->l[light].l.col[channel] = (u8)(gHudModelLights.l[light].l.col[channel] * strength);
            lights->l[light].l.colc[channel] = lights->l[light].l.col[channel];
        }
    }
    gSPSetLights2(gpDisplayList++, (*lights));
}

f32 computer_panel_get_strength(void)
{
    if (!CAMPAIGN)
        return 0.0f;
    return computer_is_open(gPlayerNum) ? 1.0f : computer_news_strength(gPlayerNum);
}

void computer_panel_draw(f32 scale, f32 x, f32 y, Side side, Rise rise)
{
    bool open = computer_is_open(gPlayerNum);
    Matrix4f *plane = &sPlanes[gPlayerNum];
    f32 shown = computer_panel_get_strength();
    f32 swing, tilt;
    bool placed;

    if (shown <= 0.0f)
        return;

    panel_lag(&swing, &tilt);
    if (open)
    {
        draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
        placed = place_open(swing, tilt, *plane);
    }
    else
    {
        draw2d_anchor(side, rise);
        placed = hud_place_model(HUD_MODEL_UPRIGHT, 0.0f, 0.0f, scale, hud_to_icon_x(x) + gHudShakeX,
                                 hud_to_icon_y(y) - gHudShakeY, HUD_ICON_DEPTH);
    }
    if (!placed)
        return;

    lights_at(shown);
    gDPSetRenderMode(gpDisplayList++, G_RM_FOG_SHADE_A, G_RM_TEX_EDGE2);
    drawModel(&gComputerScreenModel);

    if (open && (gMapNum < NON_DUKEMATCH_MAP_COUNT))
    {
        sDrawingTerminal = true;
        draw2d_plane(*plane);
        _drawTerminal();
        draw2d_plane(NULL);
        sDrawingTerminal = false;
        hud_begin_models();
    }
    drawModel(inventory_get_item_model(ITEM_COMPUTER));
    gSPSetLights2(gpDisplayList++, gHudModelLights);
}

bool computer_panel_draw_terminal_text(s16 x, s16 y, char *string)
{
    return sDrawingTerminal && font_draw_hint(x, y + TERMINAL_TEXT_DROP, TERMINAL_TEXT_SIZE, string, FONT_LEFT);
}
