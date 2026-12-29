#ifndef WOUNDS_H
#define WOUNDS_H

#include "common.h"

#define WOUNDED_CHARACTERS 11
#define WOUNDED_VERSIONS   4

typedef struct {
    s16 living, wounded[WOUNDED_VERSIONS];
} WoundedCharacter;
extern const WoundedCharacter gWoundedCharacters[WOUNDED_CHARACTERS];

void wounds_load_map(void);
void wounds_forget_sprite(s16 sprite);
void wounds_reset(s16 body);
s16 wounds_living_picnum(s16 body);
u32 wounds_damage_mask(s16 sprite);
void wounds_copy_limb(s16 body, s16 piece, u32 limbs);
u32 wounds_hit(s16 body, s16 hit, bool bullet);
void wounds_mark_damage(s16 body, u32 hitMask, s32 attack);
bool wounds_is_torso_broken(s16 body);
bool wounds_has_lost_leg(s16 body);
void wounds_sever(s16 body);
bool wounds_try_throw_burst_parts(s16 body, bool head);
void wounds_draw_stump(s16 body, s32 limb);

#endif
