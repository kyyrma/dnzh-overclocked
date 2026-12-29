#ifndef CASINGS_H
#define CASINGS_H

#include "common.h"
#include "model.h"
#include "weapon.h"

struct CasingKind;
/* Pass NULL to probe a disabled pack without retaining its models or sounds. */
bool casings_scan_pack(const char *root, struct CasingKind **kinds);
void casings_clear_priority(void);
void casings_add_pack(const struct CasingKind *kinds);
void casings_load_map(void);
void casings_eject(s16 player, Hand hand, Model *gun, s32 clip, const ModelCue *cue);
void casings_tick(void);
void casings_draw_ejected(s16 player, Hand hand, Model *gun);
void casings_draw_flying(s16 player);

#endif
