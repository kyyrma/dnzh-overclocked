#ifndef _7A430_H_
#define _7A430_H_

#include "common.h"

void func_80079830(void);
void func_80079C20(s16 spritenum);
#ifdef OVERCLOCKED
s16 func_80079D38(s16 playernum, s16 arg1);
#endif
u8 func_80079DE8(s16, s16);
#ifndef OVERCLOCKED
void func_8007AD30(void);
#else
void func_8007AD30(s16 playernum);
extern u16 D_800DF680[24][4];
extern u16 D_800DF740[34][4];
#endif

#endif
