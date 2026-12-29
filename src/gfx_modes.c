#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"

#include "gamedefs.h"
#include "gfx_ext.h"
#include "gfx_modes.h"

#define SKY_RAMP_WIDTH  8
#define SKY_RAMP_HEIGHT 16
#define ROW(v)          v, v, v, v, v, v, v, v

/* Interpolate the sky ramp from 0 to 9 on the game's 4-bit scale, here 0 to 153 in 8-bit intensity. */
static const u8 sSkyRamp[SKY_RAMP_HEIGHT * SKY_RAMP_WIDTH] = {
    ROW(0),  ROW(10), ROW(20),  ROW(31),  ROW(41),  ROW(51),  ROW(61),  ROW(71),
    ROW(82), ROW(92), ROW(102), ROW(112), ROW(122), ROW(133), ROW(143), ROW(153),
};

static void set_mode(u32 flag, bool on)
{
    gSPExtraGeometryMode(gpDisplayList++, flag, on ? flag : 0);
}

void gfx_modes_set_near(bool on)
{
    set_mode(G_NEAR_EXT, on);
}

void gfx_modes_set_near_behind(bool on)
{
    set_mode(G_NEAR_BEHIND_EXT, on);
}

void gfx_modes_set_filtered(bool on)
{
    set_mode(G_FILTERED_EXT, on);
}

/* Limit edge filling to walls, floors and ceilings. Lines would thicken the outlines of models. */
void gfx_modes_set_edge_filled(bool on)
{
    set_mode(G_EDGE_FILL_EXT, on);
}

void gfx_modes_set_sprite_filtered(s16 sprite, bool on)
{
    if ((gpSprite[sprite].cstat & CSTAT_PALETTE) || (gpSprite[sprite].statnum == STAT_EFFECT))
        gfx_modes_set_filtered(on);
}

void gfx_modes_load_sky_ramp(void)
{
    gDPLoadTextureBlock(gpDisplayList++, sSkyRamp, G_IM_FMT_I, G_IM_SIZ_8b, SKY_RAMP_WIDTH, SKY_RAMP_HEIGHT, 0,
                        G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, 0, 0, 0, 0);
    gLastPicnum = TILE_SKY_RAMP;
}
