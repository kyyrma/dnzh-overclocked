#ifndef CUTSCENE_SKIP_H
#define CUTSCENE_SKIP_H

#include <stdbool.h>

void cutscene_skip_load_map(void);
void cutscene_skip_tick(void);
void cutscene_skip_after_tick(void);
bool cutscene_skip_is_fast_forwarding(void);
bool cutscene_skip_is_reloading(void);
bool cutscene_skip_is_level_settled(void);

#endif
