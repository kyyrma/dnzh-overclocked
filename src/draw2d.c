#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"

#include "gamedefs.h"
#include "gfx_ext.h"
#include "draw2d.h"

#define WARP_FULL 0xFF

static const u32 sSides[] = {
    [SIDE_FILL] = 0,
    [SIDE_CENTRE] = G_ASPECT_LEFT_EXT | G_ASPECT_RIGHT_EXT,
    [SIDE_LEFT] = G_ASPECT_LEFT_EXT | G_ASPECT_WIDE_EXT,
    [SIDE_RIGHT] = G_ASPECT_RIGHT_EXT | G_ASPECT_WIDE_EXT,
};

static const u32 sRises[] = {
    [RISE_MIDDLE] = 0,
    [RISE_TOP] = G_ASPECT_TOP_EXT,
    [RISE_BOTTOM] = G_ASPECT_BOTTOM_EXT,
};

static Side sSide;
static Rise sRise;
static f32 sFrameWidth = 1.0f;
static f32 sFrameHeight = 1.0f;

f32 draw2d_aspect(void)
{
    return gfx_current_dimensions.aspect_ratio * sFrameWidth / sFrameHeight;
}

Anchor draw2d_anchor(Side side, Rise rise)
{
    Anchor before = { sSide, sRise };

    if ((side == sSide) && (rise == sRise))
        return before;

    gSPExtraGeometryMode(gpDisplayList++, G_ASPECT_MODE_EXT | G_ASPECT_RISE_EXT, sSides[side] | sRises[rise]);
    sSide = side;
    sRise = rise;
    return before;
}

void draw2d_restore(Anchor before)
{
    draw2d_anchor(before.side, before.rise);
}

void draw2d_side(Side side)
{
    draw2d_anchor(side, sRise);
}

f32 draw2d_hud_unit_x(void)
{
    return gViewportScaleX / (SCREEN_WIDTH / 2);
}

f32 draw2d_hud_unit_y(void)
{
    return gViewportScaleY / (SCREEN_HEIGHT / 2);
}

f32 draw2d_hud_x(f32 x)
{
    return ((x - (SCREEN_WIDTH / 2)) * draw2d_hud_unit_x()) + gViewportTransX;
}

f32 draw2d_hud_y(f32 y)
{
    return ((y - (SCREEN_HEIGHT / 2)) * draw2d_hud_unit_y()) + gViewportTransY;
}

void draw2d_begin_shapes(void)
{
    gDPPipeSync(gpDisplayList++);
    gDPSetCycleType(gpDisplayList++, G_CYC_1CYCLE);
    gDPSetRenderMode(gpDisplayList++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(gpDisplayList++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
}

void draw2d_colour(Color colour, u8 alpha)
{
    gDPSetPrimColor(gpDisplayList++, 0, 0, colour.r, colour.g, colour.b, alpha);
}

void draw2d_quads(const QuadCorners *corners, s32 count)
{
    if (count > 0)
        gSPQuads(gpDisplayList++, corners, count);
}

void draw2d_triangles(const TriangleCorners *corners, s32 count)
{
    if (count > 0)
        gSPTriangles(gpDisplayList++, corners, count);
}

void draw2d_plane(const f32 (*plane)[4])
{
    gSPPlane(gpDisplayList++, plane);
}

void draw2d_warp(void)
{
    gDPPipeSync(gpDisplayList++);
    gSPWarp(gpDisplayList++, WARP_FULL);
}

void draw2d_frame(s32 xl, s32 yl, s32 xh, s32 yh)
{
    gDPSetFrame(gpDisplayList++, xl * RDP_SUBPIXELS, yl * RDP_SUBPIXELS, xh * RDP_SUBPIXELS, yh * RDP_SUBPIXELS);
    gDPSetScissor(gpDisplayList++, G_SC_NON_INTERLACE, 0, 0, gScreenWidth, gScreenHeight);
    sFrameWidth = (f32)(xh - xl) / gScreenWidth;
    sFrameHeight = (f32)(yh - yl) / gScreenHeight;
}
