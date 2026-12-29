#ifndef MOVERS_H
#define MOVERS_H

#include "common.h"

void movers_before_tick(void);
void movers_after_tick(void);
void movers_apply(f32 blend);
void movers_restore(void);

#endif
