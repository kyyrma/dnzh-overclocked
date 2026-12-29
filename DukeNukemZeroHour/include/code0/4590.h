#ifndef _4590_H_
#define _4590_H_

#include "common.h"
#include "code0/engine.h"

#ifdef OVERCLOCKED
void func_80003990(u8 playernum);
#else
void func_80003990(s32);
#endif

extern volatile u16 gButton[MAXPLAYERS];
extern volatile s16 gStickX[MAXPLAYERS];
extern volatile s16 gStickY[MAXPLAYERS];

#endif
