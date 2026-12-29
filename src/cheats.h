#ifndef CHEATS_H
#define CHEATS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

int cheats_get_count(void);
const char *cheats_get_name(int index);
bool cheats_is_on(int index);
void cheats_set_on(int index, bool on);
bool cheats_can_give(void);
int cheats_get_give_count(void);
const char *cheats_get_give_name(int index);
void cheats_give(int index);
void cheats_apply_flag(const char *flag);

void cheats_tick(void);
bool cheats_is_flying(int player);
void cheats_fly(int player);
void cheats_widen_vertical_limits(int player, int *ceiling, int *floor);
bool cheats_move_noclip(int player);
bool cheats_is_noclip(void);

#ifdef __cplusplus
}
#endif

#endif
