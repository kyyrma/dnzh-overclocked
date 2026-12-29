#ifndef DRAW2D_H
#define DRAW2D_H

#include "common.h"

/* On wide screens, SIDE_FILL stretches the 4:3 layout. The other anchors preserve its proportions. */
typedef enum {
    SIDE_FILL,
    SIDE_CENTRE,
    SIDE_LEFT,
    SIDE_RIGHT,
} Side;

/* On screens narrower than 4:3, the layout shrinks to fit the width. */
typedef enum {
    RISE_MIDDLE,
    RISE_TOP,
    RISE_BOTTOM,
} Rise;

typedef struct {
    Side side;
    Rise rise;
} Anchor;

typedef f32 QuadCorners[8];
typedef f32 TriangleCorners[12];

f32 draw2d_aspect(void);
Anchor draw2d_anchor(Side side, Rise rise);
void draw2d_restore(Anchor before);
void draw2d_side(Side side);

/* Convert units and positions from the 320 by 240 HUD to native pixels. */
f32 draw2d_hud_unit_x(void);
f32 draw2d_hud_unit_y(void);
f32 draw2d_hud_x(f32 x);
f32 draw2d_hud_y(f32 y);

void draw2d_begin_shapes(void);
void draw2d_colour(Color colour, u8 alpha);
/* Keep corners and plane matrices valid until the renderer draws the frame.
   Quads store x, y per corner in native pixels. Triangles add s, t in 1/32 texel units. */
void draw2d_quads(const QuadCorners *corners, s32 count);
void draw2d_triangles(const TriangleCorners *corners, s32 count);
/* Maps screen coordinates (-1 to 1 on each axis) to clip space. Pass NULL to end the projection. */
void draw2d_plane(const f32 (*plane)[4]);
void draw2d_warp(void);
void draw2d_frame(s32 xl, s32 yl, s32 xh, s32 yh);

#endif
