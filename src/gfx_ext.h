#ifndef GFX_EXT_H
#define GFX_EXT_H

/* Display list extensions decoded by gfx_run_dl in fast3d/gfx_pc.cpp. The decoder also accepts upstream
   commands with no writer here. */

/* Switch to a legacy framebuffer, or back to the screen for 0. Viewport tracking
   is incomplete across these switches. The game manages its own render targets
   and MSAA separately in gfx_pc.cpp. */
#define G_SETFB_EXT             0x21
#define G_SETTIMG_FB_EXT        0x23
/* drops the renderer's copy of the texture at an address, or of every texture for a null one */
#define G_INVALTEXCACHE_EXT     0x34
#define G_TEXRECT_WIDE_EXT      0x37
#define G_FILLRECT_WIDE_EXT     0x38
#define G_SETGRAYSCALE_EXT      0x39
#define G_EXTRAGEOMETRYMODE_EXT 0x3a
#define G_SETINTENSITY_EXT      0x40
#define G_COPYFB_EXT            0x41
/* a rectangle of the loaded image drawn at any size, its texture corners given in texels */
#define G_IMAGERECT_EXT         0x42
#define G_RDPFLUSH_EXT          0x43
/* sets the part of the game's screen the picture is laid out in, the whole of it or one split-screen view */
#define G_SETFRAME_EXT          0x44
/* quads at any angle, their corners in screen units, coloured as a rectangle would be */
#define G_QUADS_EXT             0x45
/* ripples the picture inside the scissor, as a view from under water */
#define G_WARP_EXT              0x46
/* triangles in the loaded texture, each corner a place on the screen and a texture coordinate */
#define G_TRIANGLES_EXT         0x47
/* lays the flat shapes that follow on a plane seen in perspective, until a null plane ends it */
#define G_PLANE_EXT             0x48
#define G_READMTX_EXT           0x49

/* Render mode flags, set and cleared with gSPExtraGeometryMode and read by fast3d/gfx_pc.cpp as
   rsp.extra_geometry_mode. The game lays its 2D out for a 4:3 picture, and the ASPECT flags say where that layout
   sits in a picture of another aspect ratio. With none of them it is stretched to fill. */

#define G_ASPECT_LEFT_EXT   0x00000010
#define G_ASPECT_RIGHT_EXT  0x00000020
/* above 16:9, scales the LEFT or RIGHT offset by (16:9) / view aspect */
#define G_ASPECT_WIDE_EXT   0x00000040
#define G_ASPECT_CENTER_EXT (G_ASPECT_LEFT_EXT | G_ASPECT_RIGHT_EXT)
#define G_ASPECT_MODE_EXT   (G_ASPECT_CENTER_EXT | G_ASPECT_WIDE_EXT)
/* draws on top of a surface at the same depth, as the N64's decal depth mode does */
#define G_DECAL_EXT         0x00000080
/* keeps triangles the renderer would drop for lying wholly off the screen */
#define G_NO_CLIPPING_EXT   0x00000100
/* translucent drawing darkens what is behind it by its colour instead of covering it */
#define G_MODULATE_EXT      0x00000200
/* On narrower screens the layout shrinks to fit the width. */
#define G_ASPECT_TOP_EXT    0x00000400
#define G_ASPECT_BOTTOM_EXT 0x00000800
#define G_ASPECT_RISE_EXT   (G_ASPECT_TOP_EXT | G_ASPECT_BOTTOM_EXT)
/* Loading a projection matrix clears lighting and eye glow. */
#define G_LIT_EXT           0x00001000
/* permits bilinear filtering with the option off, unless the effective filter is point */
#define G_FILTERED_EXT      0x00002000
/* maps depths inside the frustum to the nearest sixteenth of the depth range.
   World geometry still uses the full range and can overlap this interval. */
#define G_NEAR_EXT          0x00004000
/* with NEAR, use the next sixteenth back for parts of the first-person model */
#define G_NEAR_BEHIND_EXT   0x00008000
/* draws the edges of each triangle again as thin lines */
#define G_EDGE_FILL_EXT     0x00010000
/* Eye glow covers the live head only. Damaged materials supply the intact face on tile 1. */
#define G_GLOW_EXT          0x00020000
#define G_EYE_MASK_EXT      0x00080000

/* A double-sided glTF material can be drawn inside a pass that already
   disabled culling, for example a limb or the replacement preview. */
#define G_DOUBLE_SIDED_EXT  0x00040000

#define G_CC_PRIM_TEXEL_ALPHA    0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0
#define G_CC_LIT_TEXEL_PRIM_FADE TEXEL0, 0, SHADE, 0, TEXEL0, 0, PRIMITIVE, 0
#define G_CC_LIT_TEXEL_ENV_FADE  TEXEL0, 0, SHADE, 0, TEXEL0, 0, ENVIRONMENT, 0
/* The game's own setting for its tinted models and its screen text, a lerp from the environment colour to the
   primitive colour by the texture's brightness. The port puts it back after drawing with another. */
#define G_CC_GAME_TWO_COLOUR     PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0

#define gSPExtraGeometryMode(pkt, clear, set)                                                                          \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = ((u32)G_EXTRAGEOMETRYMODE_EXT << 24) | (~(u32)(clear) & 0x00FFFFFF);                            \
        _g->words.w1 = (u32)(set);                                                                                     \
    }

#define gSPInvalTexCache(pkt, addr)                                                                                    \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = (u32)G_INVALTEXCACHE_EXT << 24;                                                                 \
        _g->words.w1 = (uintptr_t)(addr);                                                                              \
    }

/* Signed RDP coordinates keep glyphs in the widescreen margins until the viewport clips them. */
#define gSPWideTextureRectangle(pkt, xl, yl, xh, yh, tile, s, t, dsdx, dtdy)                                           \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = _SHIFTL(G_TEXRECT_WIDE_EXT, 24, 8) | _SHIFTL(xh, 0, 24);                                        \
        _g->words.w1 = _SHIFTL(tile, 24, 3) | _SHIFTL(yh, 0, 24);                                                      \
        _g = (Gfx *)(pkt);                                                                                             \
        _g->words.w0 = _SHIFTL(xl, 0, 24);                                                                             \
        _g->words.w1 = _SHIFTL(yl, 0, 24);                                                                             \
        _g = (Gfx *)(pkt);                                                                                             \
        _g->words.w0 = _SHIFTL(s, 16, 16) | _SHIFTL(t, 0, 16);                                                         \
        _g->words.w1 = _SHIFTL(dsdx, 16, 16) | _SHIFTL(dtdy, 0, 16);                                                   \
    }

/* xl, yl, xh, yh in RDP subpixels, width and height those of the loaded image */
#define gSPImageRect(pkt, tile, width, height, xl, yl, s0, t0, xh, yh, s1, t1)                                         \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = _SHIFTL(G_IMAGERECT_EXT, 24, 8) | _SHIFTL(tile, 0, 3);                                          \
        _g->words.w1 = _SHIFTL(width, 16, 16) | _SHIFTL(height, 0, 16);                                                \
        _g = (Gfx *)(pkt);                                                                                             \
        _g->words.w0 = _SHIFTL(xl, 16, 16) | _SHIFTL(yl, 0, 16);                                                       \
        _g->words.w1 = _SHIFTL(s0, 16, 16) | _SHIFTL(t0, 0, 16);                                                       \
        _g = (Gfx *)(pkt);                                                                                             \
        _g->words.w0 = _SHIFTL(xh, 16, 16) | _SHIFTL(yh, 0, 16);                                                       \
        _g->words.w1 = _SHIFTL(s1, 16, 16) | _SHIFTL(t1, 0, 16);                                                       \
    }

#define gSPQuads(pkt, corners, count)                                                                                  \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = ((u32)G_QUADS_EXT << 24) | ((count) & 0x00FFFFFF);                                              \
        _g->words.w1 = (uintptr_t)(corners);                                                                           \
    }

#define gSPTriangles(pkt, corners, count)                                                                              \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = ((u32)G_TRIANGLES_EXT << 24) | ((count) & 0x00FFFFFF);                                          \
        _g->words.w1 = (uintptr_t)(corners);                                                                           \
    }

#define gSPPlane(pkt, plane)                                                                                           \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = (u32)G_PLANE_EXT << 24;                                                                         \
        _g->words.w1 = (uintptr_t)(plane);                                                                             \
    }

#define gSPWarp(pkt, strength)                                                                                         \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = _SHIFTL(G_WARP_EXT, 24, 8) | _SHIFTL(strength, 0, 8);                                           \
        _g->words.w1 = 0;                                                                                              \
    }

/* The renderer copies the current modelview matrix to the caller's float[4][4] when it executes this command. */
#define gSPReadMatrix(pkt, to)                                                                                         \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = (u32)G_READMTX_EXT << 24;                                                                       \
        _g->words.w1 = (uintptr_t)(to);                                                                                \
    }

/* colour comes from the tint, half to full by brightness. On the alpha path, tint alpha scales output alpha. */
#define gSPTint(pkt, on)                                                                                               \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = (u32)G_SETGRAYSCALE_EXT << 24;                                                                  \
        _g->words.w1 = (u32)(on);                                                                                      \
    }

#define gDPSetTintColor(pkt, r, g, b, a)                                                                               \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = (u32)G_SETINTENSITY_EXT << 24;                                                                  \
        _g->words.w1 = _SHIFTL(r, 24, 8) | _SHIFTL(g, 16, 8) | _SHIFTL(b, 8, 8) | _SHIFTL(a, 0, 8);                    \
    }

/* xl, yl, xh, yh in RDP subpixels */
#define gDPSetFrame(pkt, xl, yl, xh, yh)                                                                               \
    {                                                                                                                  \
        Gfx *_g = (Gfx *)(pkt);                                                                                        \
        _g->words.w0 = _SHIFTL(G_SETFRAME_EXT, 24, 8) | _SHIFTL(xl, 12, 12) | _SHIFTL(yl, 0, 12);                      \
        _g->words.w1 = _SHIFTL(xh, 12, 12) | _SHIFTL(yh, 0, 12);                                                       \
    }

#endif
