#ifndef FIRSTPERSON_H
#define FIRSTPERSON_H

#include "common.h"
#include "code0/data/D8D20.h"
#include "weapon.h"
#include "gamenames.h"

bool firstperson_shows_arms(s16 player);
bool firstperson_holds_long(s16 player);

void firstperson_load_map(void);
void firstperson_tick(s16 player);
void firstperson_recoil(s16 sprite);
bool firstperson_hand_has_fired(s16 player, Hand hand);

/* where the player looks from, in the lengths the first-person arms are drawn in */
void firstperson_get_eye(f32 eye[3]);
void firstperson_get_view(Matrix4f viewing, Matrix4f seen);
bool firstperson_sees(const f32 viewed[3], f32 margin);

void firstperson_draw_arms(void);
bool firstperson_is_drawing(void);

void firstperson_build_root_matrix(Mtx *root, f32 roll, f32 pitch, f32 turn, f32 scale);
/* also applies an always-on two-handed hold to the body seen from outside */
void firstperson_pick_shown_anim(s16 sprite, Anim **anim, s16 *frame, bool hips);
/* turns the arm limbs to reach from shoulders set back out of the view
   tilt is what the game adds to an upper arm */
void firstperson_pose_limb(s16 limb, f32 tilt, f32 *pitch, f32 *roll, f32 *heading);
f32 firstperson_get_tilt(void);
f32 firstperson_get_arms_follow(void);
void firstperson_shift_limb(s16 limb, s16 parent, f32 *x, f32 *y, f32 *z);
void firstperson_store_limb_matrix(s16 limb, Matrix4f placed);
bool firstperson_hides_limb(s16 limb);
bool firstperson_limb_is_behind(s16 limb);
f32 firstperson_get_ambient(void);
void firstperson_push_item(s16 weapon, s16 limb);
void firstperson_pop_item(s16 weapon);
bool firstperson_hides_flash(s16 limb);
bool firstperson_hides_shadow(s16 sprite);

bool firstperson_get_muzzle_tilt(s16 player, f32 *pitch);
bool firstperson_place_muzzle(s16 sprite);
void firstperson_aim_shot(s16 sprite, s16 player, s32 *x, s32 *y, s32 *z, s16 *sector, s16 *heading, f32 *pitch,
                          s32 *slope);

#endif
