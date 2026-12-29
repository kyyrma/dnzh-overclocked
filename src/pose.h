#ifndef POSE_H
#define POSE_H

#include "common.h"
#include "code0/data/D8D20.h"
#include "gamenames.h"

void pose_frame_matrix(const Skeleton *skeleton, Anim *anim, s16 frame, s16 index, f32 placed[4][4]);

void pose_before_tick(void);
void pose_set_blend(f32 blend);
f32 pose_get_blend(void);
void pose_get_angles(s16 sprite, s16 limb, bool upper, f32 *pitch, f32 *roll, f32 *heading);
void pose_get_root(s16 sprite, f32 *x, f32 *y, f32 *z);
void pose_get_root_step(s16 sprite, bool fromOrigin, f32 *x, f32 *y);
bool pose_has_started(s16 sprite);
bool pose_get_root_ahead(s16 sprite, f32 *x, f32 *y);
bool pose_get_root_farthest(s16 sprite, f32 *x, f32 *y);
bool pose_is_playing(s16 sprite);
bool pose_has_ended(s16 sprite);
void pose_get_sprite_matrix(s16 sprite, f32 scale, f32 out[4][4]);
void pose_get_upright_matrix(s16 sprite, s16 heading, f32 scale, f32 out[4][4]);
void pose_set_sprite_rotation(s16 sprite, const f32 x[3], const f32 y[3], const f32 z[3]);
bool pose_is_root_limb(const Skeleton *skeleton, s32 limb);
void pose_build_limb_matrix(const Skeleton *skeleton, s32 limb, f32 pitch, f32 roll, f32 heading, const f32 *root,
                            Matrix4f out);

#endif
