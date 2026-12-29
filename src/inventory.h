#ifndef INVENTORY_H
#define INVENTORY_H

#include "common.h"
#include "code0/data/modelinfo.h"

void inventory_frame(void);
ModelInfo *inventory_get_item_model(s16 item);
const char *inventory_get_item_name(s16 item);
s32 inventory_get_item_percent(s16 player, s16 item);
bool inventory_is_item_listed(s16 item);
bool inventory_is_automatic(s16 item);
bool inventory_is_item_selectable(s16 player, s16 item);
void inventory_choose_item(s16 player, s16 item);
void inventory_use_item(s16 player, s16 item);

#endif
