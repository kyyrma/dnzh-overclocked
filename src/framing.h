#ifndef FRAMING_H
#define FRAMING_H

#include "common.h"
#include "code0/engine.h"

f32 framing_view_degrees(s16 player);
f32 framing_clamp_orbit(f32 pitch);
s32 framing_lowest_pitch(s16 player);
s32 framing_clamp_look_pitch(s16 player, s32 pitch);
void framing_store_projection(s16 player);
/* Heading uses 2048 units per turn. Pitch is in radians. */
bool framing_aim_at(s16 player, s32 x, s32 y, s32 z, s16 *heading, f32 *pitch);
void framing_offset_shoulder(s16 player);
f32 framing_camera_reach(f32 reach);
bool framing_is_over_shoulder(void);
void framing_apply(void);
void framing_restore(void);
void framing_project_clip(const f32 (*seen)[4], const f32 pos[3], f32 clip[4]);
f32 framing_project(const f32 (*seen)[4], s32 x, s32 y, s32 z, f32 *across, f32 *above);
void framing_hitscan_past(SpriteType *body, s32 x, s32 y, s32 z, s16 sector, s32 dx, s32 dy, s32 dz, s32 clipmask,
                          s32 *hitX, s32 *hitY, s32 *hitZ);

#endif
