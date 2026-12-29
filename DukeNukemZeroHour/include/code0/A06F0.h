#ifndef _A06F0_H_
#define _A06F0_H_

#include "common.h"

void func_8009FAF0(void);
void func_800A0E74(void);
void drawHud(void);
void func_800A3688(void);
#ifdef OVERCLOCKED
void func_800A419C(s16 playernum, const char *);
#else
void func_800A419C(s16 playernum, char *);
#endif
#ifdef OVERCLOCKED
#define EVERYONE (-1)
#define TERMINAL_FADE D_80106D40[gPlayerNum]
#else
#define EVERYONE 0
#define TERMINAL_FADE D_80106D40
#endif
void func_800A4478(void);

extern s32 D_800E192C;
#ifdef OVERCLOCKED
void func_800A34CC(s32 x, s32 y, u16 tilenum, s16 arg3);
void func_800A359C(s32 x, s32 y, s16 tilenum, s16 arg3);
void func_800A0D08(s16 arg0, s16 arg1);
void _drawTerminal(void);
void func_800A0698(void);

extern Lights2 D_800E18D0;
extern Color D_800E1920[4];
extern u32 D_800E1930;
extern s16 D_800E1934[24];
extern s16 D_800E1964[14];
extern u8 D_80106D40[MAXPLAYERS];
extern s16 D_80119A94;
extern Mtx D_8012BC28;
extern u8 D_8012FD70[MAXPLAYERS];
extern s16 D_8016A140;
extern s16 D_80199944;
extern s16 D_8019994C;
#endif

#endif
