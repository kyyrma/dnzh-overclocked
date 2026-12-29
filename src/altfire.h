#ifndef ALTFIRE_H
#define ALTFIRE_H

#include "common.h"

typedef struct {
    void (*press)(s16 player, s16 weapon);
    void (*tick)(s16 player, s16 weapon, bool held);
    bool (*trigger)(s16 player, bool pulled);
    void (*fired)(s16 player);
    void (*load_map)(void);
} AltFire;

void altfire_tick(s16 player, bool controlled);
void altfire_load_map(void);
bool altfire_trigger(s16 player, bool pulled);
void altfire_fired(s16 sprite, s16 weapon);

#endif
