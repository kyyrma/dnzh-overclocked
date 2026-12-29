#ifndef REPLACEMENTS_H
#define REPLACEMENTS_H

#include "common.h"
#include "model.h"
#include "gamenames.h"

/* the views a weapon is held in come first */
typedef enum {
    MODEL_VIEW_FIRST_PERSON,
    MODEL_VIEW_THIRD_PERSON,
    MODEL_VIEW_WORLD,
    MODEL_VIEW_REMOTE,
    MODEL_VIEW_COUNT,
} ModelView;

#define MODEL_VIEW_HELD_COUNT MODEL_VIEW_WORLD

enum { SPECIAL_EXPANSION_PAK, SPECIAL_BLAST, SPECIAL_COUNT };

/* The original target is independent of pack priority and lazy model loading. */
typedef struct {
    s16 picnum;
    ModelInfo *model;
    bool weapon, expansionPak;
} ReplacementTarget;

const char *replacements_part_name(const Skeleton *body, s32 limb, char joint[16]);
void replacements_scan_pack(const char *pack, const char *root, bool enabled);
void replacements_distinguish_label(s32 pack, s32 index);
void replacements_refresh(void);
void replacements_draw_limb(s16 picnum, s16 limb, ModelInfo *original, s32 preview, s16 sprite);
const Model *replacements_preview_part(s32 index, s16 limb);
ReplacementTarget replacements_target(s32 index);
Model *replacements_get_weapon(s32 weapon, ModelView view);
/* NULL for a pickup that shows its weapon model instead */
Model *replacements_get_prop(s32 picnum);
Model *replacements_get_special(s32 special);
const char *replacements_model_pack(s32 picnum, bool character);
s32 replacements_count(void);
const char *replacements_get_label(s32 index);
void replacements_describe_target(s32 index, char *text, size_t size);
/* Stable pack ID, REPLACEMENT_MULTIPLE_PACKS for split coverage, or -1 if this model still contributes. */
#define REPLACEMENT_MULTIPLE_PACKS (-2)
s32 replacements_overridden_by(s32 index);
bool replacements_is_on(s32 index);
bool replacements_is_listed(s32 index);
/* applies the change immediately and returns whether it was saved */
bool replacements_toggle(s32 index);
Model *replacements_get_shown_model(s32 index);

#endif
