#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool setup_prepare(int argc, char **argv);
bool setup_active(void);
/* 1 continues with game assets already loaded, 0 closes, -1 fails. */
int setup_run(bool (*load_game_files)(void));

#ifdef __cplusplus
}
#endif
