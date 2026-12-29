#ifndef LEVELS_H
#define LEVELS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int players, bots, mode;
    bool coop;
} MapRoster;

int levels_get_count(void);
const char *levels_get_name(int level);
int levels_get_playing(void);
bool levels_can_load(void);
void levels_request_load(int level);

void levels_tick(void);

#ifdef __cplusplus
}
#endif

#endif
