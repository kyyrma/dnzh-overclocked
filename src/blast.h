#ifndef BLAST_H
#define BLAST_H

#include "common.h"

/* effect numbers past the game's last */
enum {
    EFFECT_MODEL_BLAST = 84,
    EFFECT_CAR_BLAST = 85,
};

/* turns an effect the model has a clip for into EFFECT_MODEL_BLAST. False when the effect should not spawn at all */
bool blast_swap_effect(s32 *effect, s32 *arg, s32 x, s32 y, s32 z);
void blast_thunderstrike(s32 x, s32 y, s32 z, s16 sectnum);
void blast_start(s16 sprite, s32 arg);
void blast_tick(s16 sprite);
/* fraction of a model blast's fire dome light still showing, zero for other kinds */
f32 blast_dome_light(s16 sprite);
bool blast_draw(s16 sprite);

#endif
