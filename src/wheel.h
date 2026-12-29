#ifndef WHEEL_H
#define WHEEL_H

#include "common.h"
#include "code0/data/modelinfo.h"

#define WHEEL_ENTRIES_MAX 24
#define WHEEL_NO_COUNT    -1

typedef struct {
    s32 id;
    ModelInfo *model;
    const char *name;
    s32 count;
    bool pair;
    bool dimmed;
    bool lengthwise;
    bool upright;
    f32 scale, heading, pitch;
    bool (*drawReplaced)(s32 id);
} WheelEntry;

typedef struct {
    Color colour;
    u8 alpha;
} IconTint;

typedef struct {
    s32 action;
    s32 (*list)(s16 player, WheelEntry *entries);
    void (*choose)(s16 player, s16 id);
    /* Activation also selects the item. */
    void (*use)(s16 player, s16 id);
} WheelKind;

void wheel_load_map(void);
void wheel_frame(void);
bool wheel_is_open(s16 player);
bool wheel_holds_fire(s16 player);
bool wheel_holds_item(s16 player);
f32 wheel_get_time_scale(void);
void wheel_draw(void);
void wheel_draw_icon(const WheelEntry *entry, f32 scale, f32 x, f32 y, f32 heading, f32 pairX, f32 pairY,
                     const IconTint *tint);

#endif
