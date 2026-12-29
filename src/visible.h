#ifndef VISIBLE_H
#define VISIBLE_H

#include "common.h"

void visible_load_map(void);
void visible_store_view(void);
void visible_merge_views(void);
bool visible_is_sector_seen(s16 sectnum);

#endif
