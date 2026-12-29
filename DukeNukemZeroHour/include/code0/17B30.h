#ifndef _17B30_H_
#define _17B30_H_

#include "common.h"
#include "code0/code0.h"

void func_80016F30(void);
void func_80016F7C(_D8D20UnkStruct2 *);
void func_800171D0(code0unkStruct8 *, _D8D20UnkStruct2 *, s16);
#ifdef AVOID_UB
void func_80017268(s16 spritenum);
#else
void func_80017268(s32 spritenum);
#endif
void func_800195DC(s16);
#ifdef OVERCLOCKED
void func_80017090(code0unkStruct8 *arg0, _D8D20UnkStruct2 *arg1, s16 arg2);
#endif

#endif
